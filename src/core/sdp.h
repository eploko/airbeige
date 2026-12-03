#ifndef AIRBEIGE_SDP_H
#define AIRBEIGE_SDP_H

#include <stdint.h>
#include "rtsp.h"

/* The parts of an ANNOUNCE SDP body a classic AirPlay receiver needs,
   following shairport-sync 5.6.3 (rtsp.c:3449-3712). Spans point into the body. */

typedef enum {
    AB_CODEC_UNKNOWN = 0,
    AB_CODEC_ALAC, /* a=rtpmap:96 AppleLossless */
    AB_CODEC_L16   /* a=rtpmap:96 L16/44100/2: 16-bit big-endian PCM */
} ab_codec;

#define AB_FMTP_COUNT 12

typedef struct {
    ab_codec codec;
    /* a=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100 -> payload type, frames per
       packet, compatible version, bit depth, pb, mb, kb, channels, max run,
       max frame bytes, average bit rate, sample rate. */
    uint32_t fmtp[AB_FMTP_COUNT];
    int fmtp_count;
    int encrypted;       /* both rsaaeskey and aesiv present */
    ab_span rsaaeskey;   /* base64 */
    ab_span aesiv;       /* base64 */
    uint32_t min_latency; /* frames; 0 if absent */
    uint32_t max_latency; /* frames; 0 if absent */
} ab_sdp;

/* Returns 1 if the body describes a stream this receiver can set up:
   ALAC with all 12 fmtp values, or L16; and either both rsaaeskey and aesiv
   or neither. Returns 0 otherwise, in which case ANNOUNCE is refused. */
int ab_sdp_parse(ab_span body, ab_sdp *out);

#endif
