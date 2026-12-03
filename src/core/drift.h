#ifndef AIRBEIGE_DRIFT_H
#define AIRBEIGE_DRIFT_H

#include <stdint.h>

/* Keeps playback on schedule by adding or dropping single frames, after
   shairport-sync 5.6.3 (player.c:4370-4755): the error is when a frame will be
   heard minus when it is due (positive = late); the last 40 errors are kept
   and the "centred" error is the mean of the second-highest and second-lowest.
   Integer-only, for the Sound Manager callback. */

#define AB_DRIFT_HISTORY 40
#define AB_DRIFT_SETTLE_FRAMES 10240   /* no corrections until this many frames played */
#define AB_DRIFT_TOLERANCE_US 2000
#define AB_DRIFT_RESYNC_US 50000

typedef enum {
    AB_DRIFT_NONE = 0,
    AB_DRIFT_DROP_FRAME,   /* late by more than the tolerance: play one frame fewer */
    AB_DRIFT_INSERT_FRAME, /* early by more than the tolerance: play one frame more */
    AB_DRIFT_SKIP_AHEAD,   /* consistently over 50 ms late: discard audio to catch up */
    AB_DRIFT_WAIT          /* consistently over 50 ms early: restart with silence */
} ab_drift_action;

typedef struct {
    int32_t errors_us[AB_DRIFT_HISTORY];
    int count;
    int next;
    uint32_t frames_played;
    int32_t centred_us; /* the smoothed error the last decision used */
} ab_drift;

void ab_drift_init(ab_drift *drift);

/* Records the timing error for the packet about to play and returns what to
   do with it. frames is the packet's length (352 for macOS). */
ab_drift_action ab_drift_update(ab_drift *drift, int32_t error_us, uint32_t frames);

#endif
