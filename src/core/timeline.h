#ifndef AIRBEIGE_TIMELINE_H
#define AIRBEIGE_TIMELINE_H

#include <stddef.h>
#include <stdint.h>
#include "clock.h"

/* When each RTP timestamp must be heard, from the sender's sync packets,
   after shairport-sync 5.6.3 (rtp.c:331-521, 1119-1146). Integer-only, so the
   Sound Manager callback can use it. Times are the sender's clock in
   microseconds (see clock.h). */

#define AB_SAMPLE_RATE 44100
#define AB_FIXED_LATENCY_OFFSET 11025       /* frames; added for most senders */
#define AB_TIMELINE_MAX_LATENCY (3 * AB_SAMPLE_RATE) /* must fit the playback ring */

typedef struct {
    int valid;
    uint32_t latency;           /* frames between a frame's sync time and its playback */
    uint32_t anchor_rtp;        /* RTP timestamp heard at anchor_remote_us */
    int64_t anchor_remote_us;
} ab_timeline;

/* Parses an "AirPlay/<version>" User-Agent; returns 0 if absent or unparsable. */
int ab_airplay_version(const char *user_agent, size_t len);

/* Applies a control-port sync packet (packet[1] == 0xD4, 20 bytes):
   latency = (rtp_now - rtp_now_less_latency), plus 11025 frames if the flags
   are 7 or the sender's AirPlay version is known and at most 353 or at least
   371, then
   clamped to the ANNOUNCE bounds (0 means no bound). Latencies the playback
   ring cannot hold are ignored, keeping the previous one.
   Returns 1 if the packet was a sync packet and the timeline was updated. */
int ab_timeline_apply_sync(ab_timeline *tl, const uint8_t *packet, size_t len,
    uint32_t min_latency, uint32_t max_latency, int airplay_version);

/* The sender time at which the frame with this RTP timestamp must be heard.
   RTP timestamps wrap; differences are taken as signed 32-bit. */
int64_t ab_timeline_deadline_remote_us(const ab_timeline *tl, uint32_t rtp);

/* Playback scheduling, combining the timeline with a clock estimate (both
   valid). Integer-only, for the Sound Manager callback. */

/* The RTP timestamp due to be heard at a local time. */
uint32_t ab_timeline_rtp_at_local(const ab_timeline *tl, const ab_clock_estimate *clock, int64_t local_us);

/* How late the frame stamped rtp will be if it is heard at a local time:
   positive is late, negative early. Clamped to the int32 range. */
int32_t ab_timeline_lateness_us(const ab_timeline *tl, const ab_clock_estimate *clock,
    uint32_t rtp, int64_t heard_local_us);

#endif
