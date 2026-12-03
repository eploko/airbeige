#ifndef AIRBEIGE_AIRPORT_KEY_H
#define AIRBEIGE_AIRPORT_KEY_H

#include <stddef.h>
#include <stdint.h>
#include "bearssl_rsa.h"

/* The AirPort Express RSA-2048 key, loaded at run time: AirBeige contains no
   key. It arrives as the PEM file the user drops (tools/extract_shairport_key.py
   writes one) and is kept in the preferences file in DER form. */

#define AB_KEY_DER_MAX 1400   /* a 2048-bit PKCS#1 key is about 1190 bytes */

typedef enum {
    AB_KEY_OK = 0,
    AB_KEY_NOT_PEM,       /* no "BEGIN RSA PRIVATE KEY" block that decodes */
    AB_KEY_NOT_RSA,       /* the block is not a PKCS#1 RSA-2048 private key */
    AB_KEY_NOT_AIRPORT,   /* an RSA key, but not the AirPort Express one */
    AB_KEY_DAMAGED        /* the AirPort Express modulus, but the private parts do not match it */
} ab_key_status;

/* The parsed key. BearSSL's structures point into the buffers inside, so
   load it where it will stay and do not copy it. */
typedef struct {
    br_rsa_private_key sk;
    br_rsa_public_key pk;
    uint8_t n[256], e[4], p[128], q[128], dp[128], dq[128], iq[128];
} ab_airport_key;

/* Extracts the DER bytes of the first "BEGIN RSA PRIVATE KEY" block in text,
   ignoring line endings (LF, CR or CRLF) and other white space.
   Returns the DER length, or 0 if there is no such block, it does not
   decode, or it is longer than cap. */
size_t ab_pem_to_der(const char *text, size_t len, uint8_t *der, size_t cap);

/* Parses a PKCS#1 RSAPrivateKey and accepts it only if its modulus is the
   AirPort Express key's and its private parts work with it (one private and
   one public RSA operation: about 55 ms on the G4, task time).
   On anything but AB_KEY_OK, key is left unusable. */
ab_key_status ab_airport_key_from_der(ab_airport_key *key, const uint8_t *der, size_t len);

/* Both steps, for a dropped file's contents. */
ab_key_status ab_airport_key_from_pem(ab_airport_key *key, const char *text, size_t len);

#endif
