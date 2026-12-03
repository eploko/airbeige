#ifndef AIRBEIGE_MEASURE_H
#define AIRBEIGE_MEASURE_H

#include <stdint.h>

/* Measures the sound output delay: how long after playback's queued buffers
   (AB_PLAYBACK_QUEUED_US) a sound leaves the line out, with a cable from the
   sound output to the sound input.

   Output: a Sound Manager channel shaped like playback.c's (the same buffer
   size and count, refilled from the callback); every CLICK_EVERY buffers the
   buffer starts with a one-sample click, and the callback notes the moment
   the queued buffers ahead of it will have played.

   Input: recorded asynchronously; the recording's progress is polled
   continuously, and each time the recorded count grows, the frames counted
   so far were captured no later than that moment. The earliest such bound
   near each click places the recording on the Microseconds clock. Polling
   holds the Mac for the whole recording (about 10 seconds): any gap loosens
   the bound.

   Delays on the input side (the codec's input filter, the driver's interrupt)
   can only make the result larger, so it is an upper bound.

   It plays short clicks through the sound output at a fixed system volume
   (AB_MEASURE_VOLUME), so the result does not depend on the slider. It turns
   playthrough off (the cable would feed back) and selects the input asked
   for, and puts the volume and both settings back afterwards, also when
   stopped. Task time only. */

#define AB_MEASURE_VOLUME 0x0060 /* of 0x0100 */
#define AB_MEASURE_MAX_SOURCES 8
#define AB_MEASURE_MAX_CLICKS 40

typedef struct {
    int count;
    short selected;  /* the input selected now, 1-based; 0 if unknown */
    short line;      /* the first whose name contains "line", 1-based; 0 if none */
    char names[AB_MEASURE_MAX_SOURCES][64];
} ab_measure_sources;

typedef enum {
    AB_MEASURE_OK,
    AB_MEASURE_STOPPED,     /* the progress function asked to stop */
    AB_MEASURE_NO_INPUT,    /* no sound input device */
    AB_MEASURE_NO_FORMAT,   /* the input cannot record 44100 Hz 16-bit uncompressed */
    AB_MEASURE_NO_MEMORY,   /* no room for the recording */
    AB_MEASURE_NOT_HEARD,   /* fewer than half the clicks (or three) found */
    AB_MEASURE_FAILED       /* the Sound Manager refused; err says why */
} ab_measure_status;

typedef struct {
    ab_measure_status status;
    short err;                /* the Toolbox error behind AB_MEASURE_FAILED */
    int clicks;               /* clicks played */
    int heard;                /* clicks found in the recording */
    int32_t delay_us;         /* the median: the output delay */
    int32_t min_us, max_us;   /* the spread of the clicks found */
} ab_measure_result;

/* Called about ten times a second while recording, with the time recorded
   and the recording's whole length. Returns nonzero to stop. Keep it short:
   while it runs the recording's progress is not watched. */
typedef int (*ab_measure_progress)(long done_us, long total_us, void *context);

/* The sound input's sources. Returns 0 (count 0) if there is no input. */
int ab_measure_list_sources(ab_measure_sources *sources);

/* Measures, listening through source (1-based; 0: the one selected now).
   progress may be NULL. */
void ab_measure_run(short source, ab_measure_progress progress, void *context, ab_measure_result *result);

#endif
