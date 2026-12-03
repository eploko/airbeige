#include "base64.h"
#include "check.h"
#include "vectors_macos27.h"

/* RFC 4648 section 10 vectors, encoded without padding: AirPlay receivers
   send Apple-Response unpadded, so padding must never appear in our output. */
static void encodes_rfc4648_vectors_without_padding(void)
{
    char out[16];
    CHECK_EQ_INT(ab_base64_encode_unpadded((const uint8_t *)"", 0, out, sizeof(out)), 0);
    CHECK_EQ_STR(out, "");
    ab_base64_encode_unpadded((const uint8_t *)"f", 1, out, sizeof(out));
    CHECK_EQ_STR(out, "Zg");
    ab_base64_encode_unpadded((const uint8_t *)"fo", 2, out, sizeof(out));
    CHECK_EQ_STR(out, "Zm8");
    ab_base64_encode_unpadded((const uint8_t *)"foo", 3, out, sizeof(out));
    CHECK_EQ_STR(out, "Zm9v");
    ab_base64_encode_unpadded((const uint8_t *)"foob", 4, out, sizeof(out));
    CHECK_EQ_STR(out, "Zm9vYg");
    ab_base64_encode_unpadded((const uint8_t *)"fooba", 5, out, sizeof(out));
    CHECK_EQ_STR(out, "Zm9vYmE");
    CHECK_EQ_INT(ab_base64_encode_unpadded((const uint8_t *)"foobar", 6, out, sizeof(out)), 8);
    CHECK_EQ_STR(out, "Zm9vYmFy");
}

/* Senders may or may not pad; both spellings must decode to the same bytes,
   or a challenge from one sender would fail where another succeeds. */
static void decodes_with_and_without_padding(void)
{
    uint8_t a[16], b[16];
    CHECK_EQ_INT(ab_base64_decode("Zm9vYg==", 8, a, sizeof(a)), 4);
    CHECK_EQ_INT(ab_base64_decode("Zm9vYg", 6, b, sizeof(b)), 4);
    CHECK_EQ_MEM(a, "foob", 4);
    CHECK_EQ_MEM(b, "foob", 4);
    CHECK_EQ_INT(ab_base64_decode("Zm9vYmE", 7, a, sizeof(a)), 5);
    CHECK_EQ_MEM(a, "fooba", 5);
}

/* The signature must be computed over exactly the challenge bytes macOS sent:
   16 of them, as shairport-sync rejects anything longer. */
static void decodes_the_macos_challenge_to_16_bytes(void)
{
    uint8_t out[32];
    CHECK_EQ_INT(ab_base64_decode(kMacChallenge, strlen(kMacChallenge), out, sizeof(out)), 16);
}

/* A 2048-bit RSA signature is 256 bytes, which is 342 characters unpadded.
   Re-encoding an Apple-Response must reproduce it exactly. */
static void round_trips_an_apple_response(void)
{
    uint8_t sig[300];
    char text[400];
    long n = ab_base64_decode(kAppleResponse, strlen(kAppleResponse), sig, sizeof(sig));
    CHECK_EQ_INT(n, 256);
    CHECK_EQ_INT(ab_base64_encode_unpadded(sig, (size_t)n, text, sizeof(text)), 342);
    CHECK_EQ_STR(text, kAppleResponse);
}

/* The ANNOUNCE key must arrive as one 256-byte RSA block, and the IV as one
   16-byte AES block, or the session cannot be decrypted. */
static void decodes_announce_key_material_to_block_sizes(void)
{
    uint8_t out[300];
    CHECK_EQ_INT(ab_base64_decode(kMacRsaAesKey, strlen(kMacRsaAesKey), out, sizeof(out)), 256);
    CHECK_EQ_INT(ab_base64_decode(kMacAesIv, strlen(kMacAesIv), out, sizeof(out)), 16);
}

/* Malformed input must fail rather than yield a short key or challenge. */
static void rejects_invalid_input(void)
{
    uint8_t out[16];
    CHECK_EQ_INT(ab_base64_decode("Zm9v!g", 6, out, sizeof(out)), -1);
    CHECK_EQ_INT(ab_base64_decode("Zm9vY", 5, out, sizeof(out)), -1);
    CHECK_EQ_INT(ab_base64_decode("Zm9vYmFy", 8, out, 5), -1);
}

/* Output buffers are fixed-size on the G4; overflow must be refused, not written. */
static void refuses_to_encode_into_a_short_buffer(void)
{
    char out[9];
    /* "Zm9vYmFy" needs 8 characters plus the NUL. */
    CHECK_EQ_INT(ab_base64_encode_unpadded((const uint8_t *)"foobar", 6, out, 8), 0);
    CHECK_EQ_INT(ab_base64_encode_unpadded((const uint8_t *)"foobar", 6, out, 9), 8);
}

int main(void)
{
    RUN(encodes_rfc4648_vectors_without_padding);
    RUN(decodes_with_and_without_padding);
    RUN(decodes_the_macos_challenge_to_16_bytes);
    RUN(round_trips_an_apple_response);
    RUN(decodes_announce_key_material_to_block_sizes);
    RUN(rejects_invalid_input);
    RUN(refuses_to_encode_into_a_short_buffer);
    return check_failures;
}
