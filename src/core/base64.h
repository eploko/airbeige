#ifndef AIRBEIGE_BASE64_H
#define AIRBEIGE_BASE64_H

#include <stddef.h>
#include <stdint.h>

/* Base64 as classic AirPlay uses it: senders may omit the trailing '='
   padding, and the Apple-Response header must be sent without it. */

/* Encodes len bytes without '=' padding and NUL-terminates.
   Returns the number of characters written (excluding the NUL), or 0 if
   out_cap is too small. */
size_t ab_base64_encode_unpadded(const uint8_t *in, size_t len, char *out, size_t out_cap);

/* Decodes text of text_len characters, with or without '=' padding.
   Returns the number of bytes written, or -1 on an invalid character,
   an impossible length, or if out_cap is too small. */
long ab_base64_decode(const char *text, size_t text_len, uint8_t *out, size_t out_cap);

#endif
