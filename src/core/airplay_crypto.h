#ifndef AIRBEIGE_AIRPLAY_CRYPTO_H
#define AIRBEIGE_AIRPLAY_CRYPTO_H

#include <stddef.h>
#include <stdint.h>
#include "airport_key.h"
#include "bearssl_block.h"

/* Classic AirPlay cryptography, following shairport-sync 5.6.3
   (rtsp.c:3752-3809, rtsp.c:3542-3587, player.c:1608-1641). None of these
   functions allocate. The RSA ones need a few kilobytes of stack (BearSSL's
   i31 private-key code alone keeps a 2.2 KB work area there): call them at
   task time on the G4. */

#define AB_RSA_BYTES 256
#define AB_CHALLENGE_MAX 16
#define AB_CHALLENGE_BLOCK_MAX 48

/* Lays out the block the receiver signs: the challenge bytes (at most 16),
   the receiver's IPv4 address in network order, and the 6-byte device ID
   from its Bonjour name, zero-padded to at least 32 bytes.
   Returns the block length, or 0 if the challenge is longer than 16 bytes. */
size_t ab_challenge_block(const uint8_t *challenge, size_t challenge_len,
    const uint8_t ipv4[4], const uint8_t device_id[6], uint8_t out[AB_CHALLENGE_BLOCK_MAX]);

/* Signs data with the AirPort Express key: PKCS#1 v1.5 type-1 padding over
   the raw bytes, with no hash identifier. Returns 1 on success, 0 on error. */
int ab_rsa_sign_raw(const ab_airport_key *airport, const uint8_t *data, size_t len, uint8_t sig[AB_RSA_BYTES]);

/* Computes the Apple-Response header value for an Apple-Challenge header
   value: decode, lay out, sign, encode without '=' padding.
   Returns the number of characters written, or 0 if the challenge is invalid
   or longer than 16 bytes (then no Apple-Response is sent), or out_cap is
   smaller than 343. */
size_t ab_apple_response(const ab_airport_key *airport, const char *challenge_b64, size_t challenge_len,
    const uint8_t ipv4[4], const uint8_t device_id[6], char *out, size_t out_cap);

/* Recovers the AES-128 session key from the ANNOUNCE rsaaeskey attribute:
   base64, then RSA-OAEP with SHA-1 and an empty label.
   Returns 1 on success, 0 if the attribute is malformed or does not decrypt
   to exactly 16 bytes. */
int ab_decrypt_session_key(const ab_airport_key *airport, const char *rsaaeskey_b64, size_t len, uint8_t key[16]);

/* Audio payload decryption: AES-128-CBC with the IV reset to the session IV
   for every packet. Only whole 16-byte blocks are encrypted; a trailing
   partial block is plaintext and is left as it is. */
typedef struct {
    br_aes_big_cbcdec_keys keys;
    uint8_t iv[16];
} ab_audio_cipher;

void ab_audio_cipher_init(ab_audio_cipher *cipher, const uint8_t key[16], const uint8_t iv[16]);
void ab_audio_cipher_decrypt(const ab_audio_cipher *cipher, uint8_t *payload, size_t len);

#endif
