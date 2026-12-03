#include "airport_key.h"

#include <string.h>
#include "base64.h"
#include "bearssl_hash.h"

/* SHA-1 of the AirPort Express key's modulus (256 bytes, big-endian), from
   the public half of the key: identifies it without containing it. */
static const uint8_t kAirportModulusSha1[20] = {
    0x82, 0x80, 0x2A, 0x83, 0x40, 0xF7, 0xB2, 0x26, 0xB5, 0xB3,
    0x29, 0x3F, 0x7B, 0x48, 0xBF, 0x4A, 0x3D, 0x10, 0xAB, 0x45
};

static const char kBegin[] = "-----BEGIN RSA PRIVATE KEY-----";
static const char kEnd[] = "-----END RSA PRIVATE KEY-----";

static const char *Find(const char *text, size_t len, const char *what)
{
    size_t n = strlen(what), i;
    for (i = 0; i + n <= len; i++)
        if (memcmp(text + i, what, n) == 0) return text + i;
    return NULL;
}

size_t ab_pem_to_der(const char *text, size_t len, uint8_t *der, size_t cap)
{
    char b64[(AB_KEY_DER_MAX + 2) / 3 * 4];
    size_t n = 0;
    long decoded;
    const char *start = Find(text, len, kBegin), *end, *p;
    if (!start) return 0;
    start += sizeof(kBegin) - 1;
    end = Find(start, len - (size_t)(start - text), kEnd);
    if (!end) return 0;
    for (p = start; p < end; p++) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') continue;
        if (n == sizeof(b64)) return 0;
        b64[n++] = *p;
    }
    decoded = ab_base64_decode(b64, n, der, cap);
    return decoded > 0 ? (size_t)decoded : 0;
}

/* Reads one DER tag and length at *pos; returns the content's length and
   moves *pos to the content, or returns -1 if malformed or past end. */
static long Header(const uint8_t *der, size_t end, size_t *pos, uint8_t tag)
{
    size_t i = *pos, len;
    if (i + 2 > end || der[i] != tag) return -1;
    len = der[i + 1];
    i += 2;
    if (len & 0x80) {
        size_t bytes = len & 0x7F, k;
        if (bytes == 0 || bytes > 2 || i + bytes > end) return -1;
        for (len = 0, k = 0; k < bytes; k++) len = len << 8 | der[i++];
    }
    if (len > end - i) return -1;
    *pos = i;
    return (long)len;
}

/* Reads one INTEGER into out (at most cap bytes once leading zeros are
   dropped). Returns its length, or 0 if malformed, negative or too long. */
static size_t Integer(const uint8_t *der, size_t end, size_t *pos, uint8_t *out, size_t cap)
{
    long len = Header(der, end, pos, 0x02);
    const uint8_t *v;
    if (len <= 0) return 0;
    v = der + *pos;
    *pos += (size_t)len;
    if (v[0] & 0x80) return 0;
    while (len > 1 && v[0] == 0) { v++; len--; }
    if ((size_t)len > cap) return 0;
    memcpy(out, v, (size_t)len);
    return (size_t)len;
}

ab_key_status ab_airport_key_from_der(ab_airport_key *key, const uint8_t *der, size_t len)
{
    uint8_t version[1], d[256], digest[20], x[256], y[256];
    size_t pos = 0, i;
    long seq;
    br_sha1_context sha;

    memset(key, 0, sizeof(*key));
    seq = Header(der, len, &pos, 0x30);
    if (seq < 0 || pos + (size_t)seq != len) return AB_KEY_NOT_RSA;
    if (Integer(der, len, &pos, version, sizeof(version)) != 1 || version[0] != 0) return AB_KEY_NOT_RSA;
    key->pk.nlen = Integer(der, len, &pos, key->n, sizeof(key->n));
    key->pk.elen = Integer(der, len, &pos, key->e, sizeof(key->e));
    if (key->pk.nlen != 256 || !key->pk.elen
        || !Integer(der, len, &pos, d, sizeof(d))
        || !(key->sk.plen = Integer(der, len, &pos, key->p, sizeof(key->p)))
        || !(key->sk.qlen = Integer(der, len, &pos, key->q, sizeof(key->q)))
        || !(key->sk.dplen = Integer(der, len, &pos, key->dp, sizeof(key->dp)))
        || !(key->sk.dqlen = Integer(der, len, &pos, key->dq, sizeof(key->dq)))
        || !(key->sk.iqlen = Integer(der, len, &pos, key->iq, sizeof(key->iq)))
        || pos != len)
        return AB_KEY_NOT_RSA;

    br_sha1_init(&sha);
    br_sha1_update(&sha, key->n, key->pk.nlen);
    br_sha1_out(&sha, digest);
    if (memcmp(digest, kAirportModulusSha1, sizeof(digest)) != 0) return AB_KEY_NOT_AIRPORT;

    key->pk.n = key->n;
    key->pk.e = key->e;
    key->sk.n_bitlen = 2048;
    key->sk.p = key->p;
    key->sk.q = key->q;
    key->sk.dp = key->dp;
    key->sk.dq = key->dq;
    key->sk.iq = key->iq;

    /* A number below the modulus must survive the private operation and
       the public one; damaged private parts do not. */
    for (i = 0; i < sizeof(x); i++) x[i] = (uint8_t)(i * 7 + 1);
    x[0] = 0;
    memcpy(y, x, sizeof(y));
    if (!br_rsa_i31_private(y, &key->sk) || !br_rsa_i31_public(y, sizeof(y), &key->pk)
        || memcmp(x, y, sizeof(x)) != 0) {
        memset(key, 0, sizeof(*key));
        return AB_KEY_DAMAGED;
    }
    return AB_KEY_OK;
}

ab_key_status ab_airport_key_from_pem(ab_airport_key *key, const char *text, size_t len)
{
    uint8_t der[AB_KEY_DER_MAX];
    size_t der_len = ab_pem_to_der(text, len, der, sizeof(der));
    if (!der_len) {
        memset(key, 0, sizeof(*key));
        return AB_KEY_NOT_PEM;
    }
    return ab_airport_key_from_der(key, der, der_len);
}
