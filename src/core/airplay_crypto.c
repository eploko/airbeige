#include "airplay_crypto.h"

#include <string.h>
#include "base64.h"
#include "bearssl_hash.h"
#include "bearssl_rsa.h"

size_t ab_challenge_block(const uint8_t *challenge, size_t challenge_len,
    const uint8_t ipv4[4], const uint8_t device_id[6], uint8_t out[AB_CHALLENGE_BLOCK_MAX])
{
    size_t len;

    if (challenge_len > AB_CHALLENGE_MAX) return 0;
    memset(out, 0, AB_CHALLENGE_BLOCK_MAX);
    memcpy(out, challenge, challenge_len);
    memcpy(out + challenge_len, ipv4, 4);
    memcpy(out + challenge_len + 4, device_id, 6);
    len = challenge_len + 4 + 6;
    return len < 32 ? 32 : len;
}

int ab_rsa_sign_raw(const ab_airport_key *airport, const uint8_t *data, size_t len, uint8_t sig[AB_RSA_BYTES])
{
    return br_rsa_i31_pkcs1_sign(NULL, data, len, &airport->sk, sig) ? 1 : 0;
}

size_t ab_apple_response(const ab_airport_key *airport, const char *challenge_b64, size_t challenge_len,
    const uint8_t ipv4[4], const uint8_t device_id[6], char *out, size_t out_cap)
{
    uint8_t challenge[AB_CHALLENGE_MAX];
    uint8_t block[AB_CHALLENGE_BLOCK_MAX];
    uint8_t sig[AB_RSA_BYTES];
    long n = ab_base64_decode(challenge_b64, challenge_len, challenge, sizeof(challenge));
    size_t block_len;

    if (n < 0) return 0;
    block_len = ab_challenge_block(challenge, (size_t)n, ipv4, device_id, block);
    if (block_len == 0) return 0;
    if (!ab_rsa_sign_raw(airport, block, block_len, sig)) return 0;
    return ab_base64_encode_unpadded(sig, sizeof(sig), out, out_cap);
}

int ab_decrypt_session_key(const ab_airport_key *airport, const char *rsaaeskey_b64, size_t len, uint8_t key[16])
{
    uint8_t block[AB_RSA_BYTES];
    size_t block_len;
    long n = ab_base64_decode(rsaaeskey_b64, len, block, sizeof(block));

    if (n != AB_RSA_BYTES) return 0;
    block_len = (size_t)n;
    if (!br_rsa_i31_oaep_decrypt(&br_sha1_vtable, NULL, 0, &airport->sk, block, &block_len)) return 0;
    if (block_len != 16) return 0;
    memcpy(key, block, 16);
    return 1;
}

void ab_audio_cipher_init(ab_audio_cipher *cipher, const uint8_t key[16], const uint8_t iv[16])
{
    br_aes_big_cbcdec_init(&cipher->keys, key, 16);
    memcpy(cipher->iv, iv, 16);
}

void ab_audio_cipher_decrypt(const ab_audio_cipher *cipher, uint8_t *payload, size_t len)
{
    uint8_t iv[16];
    size_t whole = len & ~(size_t)15;

    if (whole == 0) return;
    memcpy(iv, cipher->iv, 16); /* the run call advances its IV; each packet starts afresh */
    br_aes_big_cbcdec_run(&cipher->keys, iv, payload, whole);
}
