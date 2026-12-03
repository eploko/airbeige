#ifndef AIRBEIGE_RTP_H
#define AIRBEIGE_RTP_H

#include <stdint.h>
#include "clock.h"
#include "session.h"
#include "timeline.h"

/* The UDP side of a session: audio, control (sync) and timing endpoints with
   Open Transport notifiers, the timing exchange that feeds the clock model,
   and the timeline built from sync packets. Open Transport must be
   initialised. Functions here are for task time unless marked otherwise;
   the notifiers are internal. */

/* Binds the three endpoints. Returns 1 on success. */
int ab_rtp_open(const ab_ports *ports);

/* Starts a session with a sender (IPv4 address in network byte order). */
void ab_rtp_start(const uint8_t sender_ipv4[4], uint16_t sender_control_port,
    uint16_t sender_timing_port, const ab_stream *stream);

/* FLUSH (pause, seek): forgets buffered audio and resend state, keeping the
   clock, timeline and key, as shairport-sync does. Task time. */
void ab_rtp_flush(void);

/* Ends the session; the endpoints stay open for the next one. */
void ab_rtp_stop(void);

/* Call from the event loop: sends timing requests, applies timing replies
   and sync packets, publishes the schedule playback reads, asks for lost
   packets again, and logs a status line every 10 seconds. */
void ab_rtp_idle(void);

/* What the receiver has seen in the current session. */
typedef struct {
    uint32_t audio_packets, audio_gaps, audio_other;
    uint32_t syncs, timing_replies;
    int clock_valid;
    int clock_samples;
    int32_t drift_ppb;
    uint32_t latency;
    uint32_t decoded, decode_errors, refused;
    uint32_t decode_us_max, decode_us_average;
    uint32_t retransmits, resend_requests, resend_given_up;
} ab_rtp_stats;

void ab_rtp_get_stats(ab_rtp_stats *stats);

/* What playback needs to know when a frame is due: copied to interrupt time
   as a whole. */
typedef struct {
    ab_clock_estimate clock;
    ab_timeline timeline;
} ab_schedule;

/* Any context: the latest schedule, published by the event loop as two copies
   and an index, so an interrupt never sees one half-updated. Returns 0 while
   there is no session, clock estimate or timeline yet. */
int ab_rtp_schedule(ab_schedule *out);

/* The Sound Manager callback: copies decoded audio from the playback ring
   (see ring.h), silence where packets are missing. Returns how many frames
   were real audio. */
uint32_t ab_rtp_read(uint32_t rtp, uint32_t frames, int16_t *out);

/* The sender's clock at a local time, from the clock model (microseconds). */
int64_t ab_rtp_local_to_remote(int64_t local_us);

void ab_rtp_close(void);

#endif
