#ifndef AIRBEIGE_TEST_KEY_H
#define AIRBEIGE_TEST_KEY_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "airport_key.h"

/* The AirPort Express key for tests: the PEM named by AIRBEIGE_KEY_PEM at
   configure time, compiled into the test programs only (never into a
   release). Loaded through the same path as the application's, so a test
   that passes also shows the loader accepts the real key. */
extern const char ab_dev_key_pem[];

static const ab_airport_key *ab_test_airport_key(void)
{
    static ab_airport_key key;
    static int loaded;
    if (!loaded) {
        ab_key_status status = ab_airport_key_from_pem(&key, ab_dev_key_pem, strlen(ab_dev_key_pem));
        if (status != AB_KEY_OK) {
            fprintf(stderr, "The key from AIRBEIGE_KEY_PEM was refused (status %d)\n", (int)status);
            exit(1);
        }
        loaded = 1;
    }
    return &key;
}

#endif
