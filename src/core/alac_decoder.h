#ifndef AIRBEIGE_ALAC_DECODER_H
#define AIRBEIGE_ALAC_DECODER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Apple Lossless decoding with Apple's decoder (third_party/alac), set up
   from ANNOUNCE's 12 fmtp values as shairport-sync does (apple_alac.cpp). */

#define AB_ALAC_MAX_FRAMES 4096 /* per packet; macOS sends 352 */

typedef struct ab_alac ab_alac;

/* Creates a decoder for 16-bit mono or stereo with at most AB_ALAC_MAX_FRAMES
   frames per packet. Allocates: call at task time. Returns NULL otherwise. */
ab_alac *ab_alac_create(const uint32_t fmtp[12]);

/* Decodes one packet into native-endian interleaved 16-bit samples. Does not
   allocate, so it may run at Open Transport notifier time.
   Returns 1 and sets *frames on success, 0 on a corrupt packet. */
int ab_alac_decode(ab_alac *decoder, const uint8_t *packet, size_t len,
    int16_t *pcm, uint32_t max_frames, uint32_t *frames);

void ab_alac_destroy(ab_alac *decoder);

#ifdef __cplusplus
}
#endif

#endif
