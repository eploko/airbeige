#include "playback.h"

#include <string.h>
#include <Events.h>
#include <Sound.h>
#include <Timer.h>
#include "drift.h"
#include "log.h"
#include "queue.h" /* AB_COMPILER_BARRIER */
#include "rtp.h"

#define BUFFER_FRAMES AB_PLAYBACK_BUFFER_FRAMES
#define BUFFER_COUNT AB_PLAYBACK_BUFFER_COUNT

typedef struct {
    ExtSoundHeader header;
    int16_t samples[BUFFER_FRAMES * 2];
} Buffer;

static Buffer gBuffers[BUFFER_COUNT];
static SndChannelPtr gChannel;
static SndCallBackUPP gCallback;

/* Interrupt-time state. */
static volatile int gStopping;
static volatile int gRestart; /* set at task time: re-anchor on the next buffer */
static volatile int32_t gOutputDelayUs = AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS * 1000; /* task time's */
static int32_t gActiveDelayUs = AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS * 1000; /* taken up at a restart */
static int gStarted;
static uint32_t gNextRtp;
static ab_drift gDrift;
static volatile ab_playback_stats gStats;

static int64_t NowUs(void)
{
    UnsignedWide w;
    Microseconds(&w);
    return (int64_t)(((uint64_t)w.hi << 32) | w.lo);
}

static void Silence(Buffer *b)
{
    memset(b->samples, 0, sizeof(b->samples));
}

/* Interrupt time: integer-only, no allocation. */
static void Fill(Buffer *b)
{
    ab_schedule s;
    int64_t heard;
    int32_t step = BUFFER_FRAMES;
    uint32_t real, continuing = gNextRtp;
    int restarted = 0;

    /* The delay changes only here, so one buffer never mixes the old anchor
       with the new delay. */
    if (gRestart) {
        gRestart = 0;
        gActiveDelayUs = gOutputDelayUs;
        restarted = gStarted;
        gStarted = 0;
    }
    if (!ab_rtp_schedule(&s)) {
        gStarted = 0;
        Silence(b);
        gStats.waiting_buffers++;
        return;
    }
    heard = NowUs() + AB_PLAYBACK_QUEUED_US + gActiveDelayUs;
    if (!gStarted) {
        gNextRtp = ab_timeline_rtp_at_local(&s.timeline, &s.clock, heard);
        if (restarted) gStats.restart_jump_frames = (int32_t)(gNextRtp - continuing);
        ab_drift_init(&gDrift);
        gStarted = 1;
    } else {
        int32_t late = ab_timeline_lateness_us(&s.timeline, &s.clock, gNextRtp, heard);
        ab_drift_action action;
        gStats.last_lateness_us = late;
        if (late < gStats.lateness_min_us) gStats.lateness_min_us = late;
        if (late > gStats.lateness_max_us) gStats.lateness_max_us = late;
        if (late > 3000 || late < -3000) gStats.spikes++;
        action = ab_drift_update(&gDrift, late, BUFFER_FRAMES);
        if (gDrift.centred_us < gStats.centred_min_us) gStats.centred_min_us = gDrift.centred_us;
        if (gDrift.centred_us > gStats.centred_max_us) gStats.centred_max_us = gDrift.centred_us;
        switch (action) {
        case AB_DRIFT_DROP_FRAME: step = BUFFER_FRAMES + 1; gStats.dropped_frames++; break;
        case AB_DRIFT_INSERT_FRAME: step = BUFFER_FRAMES - 1; gStats.repeated_frames++; break;
        case AB_DRIFT_SKIP_AHEAD:
        case AB_DRIFT_WAIT:
            gNextRtp = ab_timeline_rtp_at_local(&s.timeline, &s.clock, heard);
            ab_drift_init(&gDrift);
            gStats.resyncs++;
            break;
        default: break;
        }
    }
    real = ab_rtp_read(gNextRtp, BUFFER_FRAMES, b->samples);
    gStats.audio_frames += real;
    gStats.silent_frames += BUFFER_FRAMES - real;
    gNextRtp += (uint32_t)step;
}

static OSErr Queue(SndChannelPtr chan, short index)
{
    SndCommand cmd;
    OSErr err;
    cmd.cmd = bufferCmd;
    cmd.param1 = 0;
    cmd.param2 = (long)&gBuffers[index].header;
    err = SndDoCommand(chan, &cmd, true);
    if (err) return err;
    cmd.cmd = callBackCmd;
    cmd.param1 = index;
    cmd.param2 = 0;
    return SndDoCommand(chan, &cmd, true);
}

/* Called when the buffer queued before this callBackCmd has been taken. */
static pascal void BufferDone(SndChannelPtr chan, SndCommand *cmd)
{
    short index = cmd->param1;
    OSErr err;
    if (gStopping) return;
    Fill(&gBuffers[index]);
    gStats.buffers++;
    err = Queue(chan, index);
    if (err && !gStats.queue_error) gStats.queue_error = err;
}

int ab_playback_start(void)
{
    OSErr err;
    short i;

    if (gChannel) return 1;
    memset((void *)&gStats, 0, sizeof(gStats));
    ab_playback_reset_range();
    gStarted = 0;
    gStopping = 0;
    gActiveDelayUs = gOutputDelayUs;
    for (i = 0; i < BUFFER_COUNT; i++) {
        ExtSoundHeader *h = &gBuffers[i].header;
        memset(h, 0, sizeof(*h));
        h->samplePtr = (Ptr)gBuffers[i].samples;
        h->numChannels = 2;
        h->sampleRate = rate44khz;
        h->encode = extSH;
        h->baseFrequency = kMiddleC;
        h->numFrames = BUFFER_FRAMES;
        h->sampleSize = 16;
        Silence(&gBuffers[i]);
    }
    if (!gCallback) gCallback = NewSndCallBackUPP(BufferDone);
    err = SndNewChannel(&gChannel, sampledSynth, initStereo, gCallback);
    if (err) {
        ab_log("Playback: SndNewChannel failed: %d", err);
        gChannel = NULL;
        return 0;
    }
    AB_COMPILER_BARRIER();
    for (i = 0; i < BUFFER_COUNT; i++) {
        err = Queue(gChannel, i);
        if (err) {
            ab_log("Playback: queueing failed: %d", err);
            ab_playback_stop();
            return 0;
        }
    }
    ab_log("Playback: started (%d buffers of %d frames)", BUFFER_COUNT, BUFFER_FRAMES);
    return 1;
}

void ab_playback_stop(void)
{
    unsigned long start;
    EventRecord e;
    if (!gChannel) return;
    gStopping = 1;
    start = TickCount();
    while (TickCount() - start < 10) WaitNextEvent(everyEvent, &e, 1, NULL); /* let the queue drain */
    SndDisposeChannel(gChannel, true);
    gChannel = NULL;
    ab_log("Playback: stopped after %lu buffers: %lu audio frames, %lu silent, %lu waiting buffers; "
        "%lu dropped, %lu repeated, %lu resyncs",
        (unsigned long)gStats.buffers, (unsigned long)gStats.audio_frames, (unsigned long)gStats.silent_frames,
        (unsigned long)gStats.waiting_buffers, (unsigned long)gStats.dropped_frames,
        (unsigned long)gStats.repeated_frames, (unsigned long)gStats.resyncs);
}

void ab_playback_restart(void)
{
    gRestart = 1;
}

void ab_playback_set_output_delay(int32_t us)
{
    if (us == gOutputDelayUs) return;
    gOutputDelayUs = us;
    AB_COMPILER_BARRIER();
    gRestart = 1;
}

void ab_playback_get_stats(ab_playback_stats *stats)
{
    memcpy(stats, (const void *)&gStats, sizeof(*stats));
}

void ab_playback_reset_range(void)
{
    gStats.lateness_min_us = gStats.centred_min_us = INT32_MAX;
    gStats.lateness_max_us = gStats.centred_max_us = INT32_MIN;
    gStats.spikes = 0;
}

void ab_playback_set_channel_volume(uint16_t level)
{
    SndCommand cmd;
    if (!gChannel) return;
    cmd.cmd = volumeCmd;
    cmd.param1 = 0;
    cmd.param2 = ((long)level << 16) | level;
    SndDoImmediate(gChannel, &cmd);
}
