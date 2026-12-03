#include <stdlib.h>
#include "airport_key.h"
#include "check.h"
#include "test_key.h"
#include "vectors_other_key.h"

/* The key reaches AirBeige as a file the user drops and is kept in the
   preferences file, so the loader must take the real key in any form a Mac
   or another computer writes it, and refuse everything else with a reason
   the window can show, never a key that would sign wrongly. */

static ab_key_status load(const char *text)
{
    ab_airport_key key;
    return ab_airport_key_from_pem(&key, text, strlen(text));
}

/* Copies the developer's PEM with each LF replaced by eol. */
static char *with_line_endings(const char *eol)
{
    size_t n = strlen(ab_dev_key_pem), i, j = 0;
    char *out = malloc(n * 2 + 1);
    for (i = 0; i < n; i++) {
        if (ab_dev_key_pem[i] == '\n') { memcpy(out + j, eol, strlen(eol)); j += strlen(eol); }
        else out[j++] = ab_dev_key_pem[i];
    }
    out[j] = 0;
    return out;
}

/* A PEM saved on Mac OS 9 has CR line ends, one from Windows CRLF. */
static void accepts_the_key_with_any_line_endings(void)
{
    const char *eols[] = { "\n", "\r\n", "\r" };
    int i;
    for (i = 0; i < 3; i++) {
        char *text = with_line_endings(eols[i]);
        ab_airport_key key;
        CHECK_EQ_INT(ab_airport_key_from_pem(&key, text, strlen(text)), AB_KEY_OK);
        CHECK_EQ_MEM(key.n, ab_test_airport_key()->n, 256);
        free(text);
    }
}

/* Someone may paste the key into a note with other text around it. */
static void accepts_the_key_inside_other_text(void)
{
    size_t n = strlen(ab_dev_key_pem);
    char *text = malloc(n + 64);
    strcpy(text, "My AirPlay key, keep safe.\n\n");
    strcat(text, ab_dev_key_pem);
    strcat(text, "\nEnd of note.\n");
    CHECK_EQ_INT(load(text), AB_KEY_OK);
    free(text);
}

static void refuses_files_without_a_key(void)
{
    char *text;
    char *body;
    CHECK_EQ_INT(load("Dear diary, today I played music on my G4."), AB_KEY_NOT_PEM);
    CHECK_EQ_INT(load("-----BEGIN RSA PRIVATE KEY-----\nMIIEow\n"), AB_KEY_NOT_PEM); /* no end line */
    text = malloc(strlen(ab_dev_key_pem) + 1);
    strcpy(text, ab_dev_key_pem);
    body = strstr(text, "KEY-----\n") + 9;
    body[10] = '!'; /* not base64 */
    CHECK_EQ_INT(load(text), AB_KEY_NOT_PEM);
    free(text);
}

/* A valid RSA key that is not the AirPort Express one would make every
   sender refuse AirBeige with no clue why; say so at once instead. */
static void refuses_another_rsa_key(void)
{
    CHECK_EQ_INT(load(kOtherRsaKeyPem), AB_KEY_NOT_AIRPORT);
}

/* A damaged preferences file can keep the modulus but lose a private part;
   such a key would sign every challenge wrongly. */
static void refuses_a_damaged_key(void)
{
    uint8_t der[AB_KEY_DER_MAX];
    size_t len = ab_pem_to_der(ab_dev_key_pem, strlen(ab_dev_key_pem), der, sizeof(der));
    ab_airport_key key;
    CHECK(len > 1000);
    der[len - 1] ^= 0x01; /* the last byte of the CRT coefficient */
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, len), AB_KEY_DAMAGED);
    CHECK(key.sk.p == NULL); /* left unusable, not half loaded */
}

static void refuses_malformed_der(void)
{
    uint8_t der[AB_KEY_DER_MAX + 1];
    size_t len = ab_pem_to_der(ab_dev_key_pem, strlen(ab_dev_key_pem), der, sizeof(der));
    ab_airport_key key;
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, len - 1), AB_KEY_NOT_RSA);  /* cut short */
    der[len] = 0;
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, len + 1), AB_KEY_NOT_RSA);  /* trailing byte */
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, 0), AB_KEY_NOT_RSA);
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, len), AB_KEY_OK);           /* the same bytes, intact */
    der[6] = 1; /* version 1 (multi-prime), which AirPlay never uses */
    CHECK_EQ_INT(ab_airport_key_from_der(&key, der, len), AB_KEY_NOT_RSA);
}

int main(void)
{
    accepts_the_key_with_any_line_endings();
    accepts_the_key_inside_other_text();
    refuses_files_without_a_key();
    refuses_another_rsa_key();
    refuses_a_damaged_key();
    refuses_malformed_der();
    if (check_failures) fprintf(stderr, "%d failures\n", check_failures);
    return check_failures;
}
