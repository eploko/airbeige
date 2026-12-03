#include "sdp.h"

#include <string.h>

static int StartsWith(const char *p, size_t len, const char *prefix)
{
    size_t n = strlen(prefix);
    return len >= n && memcmp(p, prefix, n) == 0;
}

/* Parses space-separated unsigned decimals into out; returns how many. */
static int ParseNumbers(const char *p, size_t len, uint32_t *out, int max)
{
    int count = 0;
    size_t i = 0;
    while (i < len && count < max) {
        uint32_t v = 0;
        size_t digits = 0;
        while (i < len && p[i] == ' ') i++;
        while (i < len && p[i] >= '0' && p[i] <= '9') {
            v = v * 10 + (uint32_t)(p[i] - '0');
            i++;
            digits++;
        }
        if (digits == 0) break;
        out[count++] = v;
    }
    return count;
}

static uint32_t ParseNumber(const char *p, size_t len)
{
    uint32_t v = 0;
    if (ParseNumbers(p, len, &v, 1) != 1) return 0;
    return v;
}

static void ParseLine(const char *p, size_t len, ab_sdp *out, int *has_key, int *has_iv)
{
    if (StartsWith(p, len, "a=rtpmap:")) {
        const char *space = memchr(p, ' ', len);
        if (space) {
            size_t rest = len - (size_t)(space + 1 - p);
            if (StartsWith(space + 1, rest, "AppleLossless")) out->codec = AB_CODEC_ALAC;
            else if (StartsWith(space + 1, rest, "L16")) out->codec = AB_CODEC_L16;
        }
    } else if (StartsWith(p, len, "a=fmtp:")) {
        out->fmtp_count = ParseNumbers(p + 7, len - 7, out->fmtp, AB_FMTP_COUNT);
    } else if (StartsWith(p, len, "a=rsaaeskey:")) {
        out->rsaaeskey.ptr = p + 12;
        out->rsaaeskey.len = len - 12;
        *has_key = 1;
    } else if (StartsWith(p, len, "a=aesiv:")) {
        out->aesiv.ptr = p + 8;
        out->aesiv.len = len - 8;
        *has_iv = 1;
    } else if (StartsWith(p, len, "a=min-latency:")) {
        out->min_latency = ParseNumber(p + 14, len - 14);
    } else if (StartsWith(p, len, "a=max-latency:")) {
        out->max_latency = ParseNumber(p + 14, len - 14);
    }
}

int ab_sdp_parse(ab_span body, ab_sdp *out)
{
    size_t start = 0, i;
    int has_key = 0, has_iv = 0;

    memset(out, 0, sizeof(*out));
    for (i = 0; i <= body.len; i++) {
        if (i == body.len || body.ptr[i] == '\n' || body.ptr[i] == '\r') {
            if (i > start) ParseLine(body.ptr + start, i - start, out, &has_key, &has_iv);
            start = i + 1;
        }
    }
    if (has_key != has_iv) return 0;
    out->encrypted = has_key;
    if (out->codec == AB_CODEC_ALAC) return out->fmtp_count == AB_FMTP_COUNT;
    return out->codec == AB_CODEC_L16;
}
