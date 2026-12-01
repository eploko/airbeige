#ifndef AIRBEIGE_ALAC_ENCODE_H
#define AIRBEIGE_ALAC_ENCODE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TEST_ALAC_FRAMES 352

/* Encodes 352 interleaved stereo frames; returns the packet size or 0. */
size_t test_alac_encode(const int16_t *pcm, uint8_t *out, size_t cap);

/* The encoder's magic cookie (a big-endian ALACSpecificConfig, then channel
   layout); returns its size. */
size_t test_alac_cookie(uint8_t *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
