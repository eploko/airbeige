#ifndef AIRBEIGE_AIRPORT_KEY_H
#define AIRBEIGE_AIRPORT_KEY_H

#include "bearssl_rsa.h"

/* The AirPort Express RSA-2048 key. Defined in airport_key.c, which the build
   generates from AIRBEIGE_KEY_PEM (tools/gen_key_c.py); it is never committed. */
extern const br_rsa_private_key ab_airport_private_key;
extern const br_rsa_public_key ab_airport_public_key;

#endif
