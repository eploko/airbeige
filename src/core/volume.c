#include "volume.h"

#include <math.h>
#include <string.h>

static int ParseCentiDb(const char *p, size_t len, int32_t *out)
{
    size_t i = 0;
    int negative = 0, digits = 0, fraction_digits = 0;
    int32_t whole = 0, fraction = 0;

    if (i < len && (p[i] == '-' || p[i] == '+')) negative = p[i++] == '-';
    while (i < len && p[i] >= '0' && p[i] <= '9' && whole < 100000) {
        whole = whole * 10 + (p[i++] - '0');
        digits++;
    }
    if (i < len && p[i] == '.') {
        i++;
        while (i < len && p[i] >= '0' && p[i] <= '9') {
            if (fraction_digits < 2) {
                fraction = fraction * 10 + (p[i] - '0');
                fraction_digits++;
            }
            i++;
            digits++;
        }
    }
    if (digits == 0) return 0;
    while (fraction_digits < 2) { fraction *= 10; fraction_digits++; }
    *out = (whole * 100 + fraction) * (negative ? -1 : 1);
    return 1;
}

int ab_volume_parse(ab_span body, int32_t *centi_db)
{
    static const char kKey[] = "volume: ";
    size_t key_len = sizeof(kKey) - 1, start = 0, i;

    for (i = 0; i <= body.len; i++) {
        if (i == body.len || body.ptr[i] == '\r' || body.ptr[i] == '\n') {
            size_t line_len = i - start;
            if (line_len > key_len && memcmp(body.ptr + start, kKey, key_len) == 0)
                return ParseCentiDb(body.ptr + start + key_len, line_len - key_len, centi_db);
            start = i + 1;
        }
    }
    return 0;
}

uint16_t ab_volume_level(int32_t centi_db)
{
    double level;

    if (centi_db <= AB_VOLUME_MUTE_CDB) return 0;
    if (centi_db > 0) centi_db = 0;
    if (centi_db < AB_VOLUME_MIN_CDB) centi_db = AB_VOLUME_MIN_CDB;
    level = floor(AB_VOLUME_FULL_LEVEL * pow(10.0, (double)centi_db / 2000.0) + 0.5);
    return level < 1 ? 1 : (uint16_t)level;
}
