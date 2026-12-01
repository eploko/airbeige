#include "airplay_crypto.h"
#include "airport_key.h"
#include "base64.h"
#include "check.h"
#include "vectors_macos27.h"

/* The made-up receiver address kAppleResponse is signed for: fe80::aaa:bbbb:cccc:dddd. */
static const uint8_t kReceiverIpv6[16] = {
	0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0x0A, 0xAA, 0xBB, 0xBB, 0xCC, 0xCC, 0xDD, 0xDD };

static void hex_to_bytes(const char *hex, uint8_t *out)
{
	size_t i;
	for (i = 0; hex[2 * i]; i++) {
		unsigned v;
		sscanf(hex + 2 * i, "%2x", &v);
		out[i] = (uint8_t)v;
	}
}

/* Undoes a PKCS#1 v1.5 type-1 signature with the public key, returning the
   signed data. A different code path from signing, so it checks it independently. */
static size_t recover_signed_data(const uint8_t sig[AB_RSA_BYTES], uint8_t *data)
{
	uint8_t em[AB_RSA_BYTES];
	size_t i;
	memcpy(em, sig, sizeof(em));
	if (!br_rsa_i31_public(em, sizeof(em), &ab_airport_public_key)) return 0;
	if (em[0] != 0x00 || em[1] != 0x01) return 0;
	for (i = 2; i < sizeof(em) && em[i] == 0xFF; i++) {}
	if (i == sizeof(em) || em[i] != 0x00) return 0;
	memcpy(data, em + i + 1, sizeof(em) - i - 1);
	return sizeof(em) - i - 1;
}

/* The block layout decides whether macOS accepts the receiver: challenge,
   IPv4 address, device ID, zero-padded to 32 bytes (shairport-sync rtsp.c:3752-3809). */
static void lays_out_the_challenge_block_for_ipv4(void)
{
	const uint8_t challenge[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	const uint8_t ip[4] = { 192, 0, 2, 149 };
	const uint8_t id[6] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6 };
	const uint8_t zeros[6] = { 0 };
	uint8_t block[AB_CHALLENGE_BLOCK_MAX];

	CHECK_EQ_INT(ab_challenge_block(challenge, 16, ip, id, block), 32);
	CHECK_EQ_MEM(block, challenge, 16);
	CHECK_EQ_MEM(block + 16, ip, 4);
	CHECK_EQ_MEM(block + 20, id, 6);
	CHECK_EQ_MEM(block + 26, zeros, 6);

	/* Shorter challenges are used as they are, not padded to 16. */
	CHECK_EQ_INT(ab_challenge_block(challenge, 8, ip, id, block), 32);
	CHECK_EQ_MEM(block + 8, ip, 4);
	CHECK_EQ_MEM(block + 12, id, 6);

	/* Longer ones get no response at all, as in shairport-sync. */
	CHECK_EQ_INT(ab_challenge_block(challenge, 17, ip, id, block), 0);
}

/* The strongest check available without a sender: an Apple-Response made by
   OpenSSL, independently of AirBeige, must decode under the public key to the
   captured challenge and its receiver address, and our signer must reproduce
   it byte for byte. This also proves the key and the challenge are exactly right. */
static void reproduces_an_openssl_apple_response(void)
{
	uint8_t challenge[16], sig[AB_RSA_BYTES], data[AB_RSA_BYTES], ours[AB_RSA_BYTES];
	size_t len;

	CHECK_EQ_INT(ab_base64_decode(kMacChallenge, strlen(kMacChallenge), challenge, sizeof(challenge)), 16);
	CHECK_EQ_INT(ab_base64_decode(kAppleResponse, strlen(kAppleResponse), sig, sizeof(sig)), 256);

	len = recover_signed_data(sig, data);
	CHECK_EQ_INT(len, 16 + 16 + 6); /* challenge, IPv6 address, device ID */
	CHECK_EQ_MEM(data, challenge, 16);
	CHECK_EQ_MEM(data + 16, kReceiverIpv6, 16);

	CHECK_EQ_INT(ab_rsa_sign_raw(data, len, ours), 1);
	CHECK_EQ_MEM(ours, sig, AB_RSA_BYTES);
}

/* End to end, as the RTSP layer will call it: the header value must be 342
   unpadded characters whose signature covers exactly our IPv4 block. */
static void answers_a_challenge_for_an_ipv4_receiver(void)
{
	const uint8_t ip[4] = { 192, 0, 2, 149 };
	const uint8_t id[6] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6 };
	uint8_t challenge[16], block[AB_CHALLENGE_BLOCK_MAX], sig[AB_RSA_BYTES], data[AB_RSA_BYTES];
	char response[400];
	size_t len;

	CHECK_EQ_INT(ab_apple_response(kMacChallenge, strlen(kMacChallenge), ip, id, response, sizeof(response)), 342);
	CHECK(strchr(response, '=') == NULL);

	ab_base64_decode(kMacChallenge, strlen(kMacChallenge), challenge, sizeof(challenge));
	ab_challenge_block(challenge, 16, ip, id, block);
	ab_base64_decode(response, strlen(response), sig, sizeof(sig));
	len = recover_signed_data(sig, data);
	CHECK_EQ_INT(len, 32);
	CHECK_EQ_MEM(data, block, 32);
}

/* No Apple-Response may be produced for input macOS could not have sent,
   and the fixed output buffer must never overflow. */
static void refuses_bad_challenges_and_short_buffers(void)
{
	const uint8_t ip[4] = { 192, 0, 2, 149 };
	const uint8_t id[6] = { 0 };
	char response[400];
	CHECK_EQ_INT(ab_apple_response("not base64!", 11, ip, id, response, sizeof(response)), 0);
	/* 18 bytes: longer than any challenge shairport-sync answers. */
	CHECK_EQ_INT(ab_apple_response("AAAAAAAAAAAAAAAAAAAAAAAA", 24, ip, id, response, sizeof(response)), 0);
	CHECK_EQ_INT(ab_apple_response(kMacChallenge, strlen(kMacChallenge), ip, id, response, 342), 0);
}

/* macOS's real session key must decrypt under OAEP-SHA1 to 16 bytes. Random
   or corrupted data essentially never passes OAEP's checks, so success means
   the key, the padding and the captured value are all right. */
static void decrypts_macos_real_session_key(void)
{
	uint8_t key[16];
	char tampered[sizeof(kMacRsaAesKey)];

	CHECK_EQ_INT(ab_decrypt_session_key(kMacRsaAesKey, strlen(kMacRsaAesKey), key), 1);

	memcpy(tampered, kMacRsaAesKey, sizeof(tampered));
	tampered[10] = tampered[10] == 'A' ? 'B' : 'A';
	CHECK_EQ_INT(ab_decrypt_session_key(tampered, strlen(tampered), key), 0);
	CHECK_EQ_INT(ab_decrypt_session_key(kMacAesIv, strlen(kMacAesIv), key), 0);
}

/* Audio packets: whole blocks decrypt with AES-128-CBC (NIST SP 800-38A F.2.2),
   the trailing partial block stays as sent, and every packet starts from the
   session IV, so decrypting the same packet twice gives the same plaintext. */
static void decrypts_audio_packets_block_by_block_with_a_fresh_iv(void)
{
	uint8_t key[16], iv[16], cipher_text[64], plain_text[64], packet[69];
	ab_audio_cipher cipher;
	const char tail[5] = { 't', 'a', 'i', 'l', '!' };

	hex_to_bytes("2b7e151628aed2a6abf7158809cf4f3c", key);
	hex_to_bytes("000102030405060708090a0b0c0d0e0f", iv);
	hex_to_bytes("7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2"
		"73bed6b8e3c1743b7116e69e222295163ff1caa1681fac09120eca307586e1a7", cipher_text);
	hex_to_bytes("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51"
		"30c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710", plain_text);
	ab_audio_cipher_init(&cipher, key, iv);

	memcpy(packet, cipher_text, 64);
	memcpy(packet + 64, tail, 5);
	ab_audio_cipher_decrypt(&cipher, packet, sizeof(packet));
	CHECK_EQ_MEM(packet, plain_text, 64);
	CHECK_EQ_MEM(packet + 64, tail, 5);

	memcpy(packet, cipher_text, 64);
	ab_audio_cipher_decrypt(&cipher, packet, 64);
	CHECK_EQ_MEM(packet, plain_text, 64);

	memcpy(packet, tail, 5);
	ab_audio_cipher_decrypt(&cipher, packet, 5);
	CHECK_EQ_MEM(packet, tail, 5);
}

int main(void)
{
	RUN(lays_out_the_challenge_block_for_ipv4);
	RUN(reproduces_an_openssl_apple_response);
	RUN(answers_a_challenge_for_an_ipv4_receiver);
	RUN(refuses_bad_challenges_and_short_buffers);
	RUN(decrypts_macos_real_session_key);
	RUN(decrypts_audio_packets_block_by_block_with_a_fresh_iv);
	return check_failures;
}
