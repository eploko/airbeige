#include "strings.h"

#include <string.h>
#include <TextUtils.h>

void ab_string(short index, const char *arg0, const char *arg1, char *out, size_t cap)
{
    Str255 p;
    size_t n = 0, i;
    GetIndString(p, 128, index);
    for (i = 1; i <= p[0] && n + 1 < cap; i++) {
        const char *arg = NULL;
        if (p[i] == '^' && i < p[0] && (p[i + 1] == '0' || p[i + 1] == '1')) arg = p[i + 1] == '0' ? arg0 : arg1;
        if (arg) {
            size_t len = strlen(arg);
            if (len > cap - 1 - n) len = cap - 1 - n;
            memcpy(out + n, arg, len);
            n += len;
            i++;
        } else {
            out[n++] = (char)p[i];
        }
    }
    out[n] = 0;
}

void ab_pstring(const char *s, unsigned char *out)
{
    size_t n = strlen(s);
    if (n > 255) n = 255;
    out[0] = (unsigned char)n;
    memcpy(out + 1, s, n);
}
