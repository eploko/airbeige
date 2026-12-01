#ifndef AIRBEIGE_PLAYBACK_H
#define AIRBEIGE_PLAYBACK_H

#include <stdint.h>

/* Plays the receiver's ring through the Sound Manager: three buffers of 1024
   frames refilled from the callback at interrupt time, each starting at the
   RTP frame due when it will be heard, with single-frame drift corrections
   (drift.h) and resyncs when far off. Silence until the receiver has a clock
   and a timeline. Start and stop at task time. */

typedef struct {
	uint32_t buffers;           /* buffers filled */
	uint32_t audio_frames;      /* frames taken from real packets */
	uint32_t silent_frames;     /* frames of silence while playing (missing packets) */
	uint32_t waiting_buffers;   /* silent buffers before a clock and timeline existed */
	uint32_t dropped_frames;    /* drift: frames skipped (we were late) */
	uint32_t repeated_frames;   /* drift: frames repeated (we were early) */
	uint32_t resyncs;           /* jumps after consistent errors over 50 ms */
	int32_t last_lateness_us;
	int32_t lateness_min_us, lateness_max_us; /* raw, since the last ab_playback_reset_range */
	int32_t centred_min_us, centred_max_us;   /* the drift module's smoothed error, same period */
	uint32_t spikes;                          /* buffers with raw lateness beyond 3 ms, same period */
	int32_t queue_error;        /* first error queueing a buffer at interrupt time, if any */
} ab_playback_stats;

int ab_playback_start(void);
void ab_playback_stop(void);
/* After FLUSH: the next buffer picks the frame due afresh. Task time. */
void ab_playback_restart(void);

void ab_playback_get_stats(ab_playback_stats *stats);
void ab_playback_reset_range(void);

/* The channel's own volume, 0..0x0100 per side (not the system volume).
   Tests mute it so they make no sound. */
void ab_playback_set_channel_volume(uint16_t level);

#endif
