#ifndef AIRBEIGE_RSA_CHECK_H
#define AIRBEIGE_RSA_CHECK_H

#include <string.h>
#include "airplay_crypto.h"
#include "test_key.h"

/* Undoes a PKCS#1 v1.5 type-1 signature with the AirPort Express public key
   and returns the signed data's length (0 if the signature is not valid).
   A different code path from signing, so tests can check signatures
   independently of the signer. */
static size_t recover_signed_data(const uint8_t sig[AB_RSA_BYTES], uint8_t *data)
{
    uint8_t em[AB_RSA_BYTES];
    size_t i;
    memcpy(em, sig, sizeof(em));
    if (!br_rsa_i31_public(em, sizeof(em), &ab_test_airport_key()->pk)) return 0;
    if (em[0] != 0x00 || em[1] != 0x01) return 0;
    for (i = 2; i < sizeof(em) && em[i] == 0xFF; i++) {}
    if (i == sizeof(em) || em[i] != 0x00) return 0;
    memcpy(data, em + i + 1, sizeof(em) - i - 1);
    return sizeof(em) - i - 1;
}

#endif
