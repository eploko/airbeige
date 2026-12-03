#include "measure.h"

#include <string.h>
#include <Events.h>
#include <Memory.h>
#include <Sound.h>
#include <SoundInput.h>
#include <Timer.h>
#include "log.h"
#include "playback.h"

#define BUFFER_FRAMES AB_PLAYBACK_BUFFER_FRAMES
#define BUFFER_COUNT AB_PLAYBACK_BUFFER_COUNT
#define RATE 44100
#define CLICK_EVERY 18             /* buffers: 418 ms apart */
#define RECORD_BYTES (1600L * 1024)
#define MAX_JUMPS 20000
#define ANCHOR_WINDOW_US 300000    /* progress bounds used for each click */
#define SEARCH_BEFORE_US 20000
#define SEARCH_AFTER_US 200000
#define PROGRESS_TICKS 6           /* how often the progress function is called */

typedef struct {
    ExtSoundHeader header;
    int16_t samples[BUFFER_FRAMES * 2];
} Buffer;

static Buffer gBuffers[BUFFER_COUNT];
static SndCallBackUPP gCallback;

/* Interrupt-time state. */
static volatile int gStopping;
static volatile int gClicking;
static volatile int gClickLimit;
static volatile uint32_t gFilled;
static volatile int gClicks;
static volatile int64_t gBelieved[AB_MEASURE_MAX_CLICKS];

/* Task-time record of the recording's progress. */
static int64_t gJumpTime[MAX_JUMPS];
static unsigned long gJumpCount[MAX_JUMPS];
static int gJumps;

static int64_t NowUs(void)
{
    UnsignedWide w;
    Microseconds(&w);
    return (int64_t)(((uint64_t)w.hi << 32) | w.lo);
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

/* Interrupt time, as in playback.c: the buffer is filled when the one queued
   before it has been taken, and starts once the buffers ahead of it have
   played, AB_PLAYBACK_QUEUED_US later. What comes after that is the delay. */
static pascal void BufferDone(SndChannelPtr chan, SndCommand *cmd)
{
    short index = cmd->param1;
    Buffer *b = &gBuffers[index];
    int64_t queued_end;
    if (gStopping) return;
    queued_end = NowUs() + AB_PLAYBACK_QUEUED_US;
    memset(b->samples, 0, sizeof(b->samples));
    gFilled++;
    if (gClicking && gFilled % CLICK_EVERY == 0 && gClicks < gClickLimit) {
        b->samples[0] = b->samples[1] = 32767;
        gBelieved[gClicks] = queued_end;
        gClicks++;
    }
    Queue(chan, index);
}

static int ContainsLine(const unsigned char *pstr)
{
    int i;
    for (i = 1; i + 3 <= pstr[0]; i++) {
        if ((pstr[i] | 0x20) == 'l' && (pstr[i + 1] | 0x20) == 'i' && (pstr[i + 2] | 0x20) == 'n'
            && (pstr[i + 3] | 0x20) == 'e')
            return 1;
    }
    return 0;
}

static void ListSources(long ref, ab_measure_sources *sources)
{
    Handle names = NULL;
    short count, i;
    const unsigned char *p;
    OSErr err;
    memset(sources, 0, sizeof(*sources));
    SPBGetDeviceInfo(ref, siInputSource, &sources->selected);
    err = SPBGetDeviceInfo(ref, siInputSourceNames, &names);
    if (err || !names) {
        ab_log("Input: no source names (%d)", err);
        return;
    }
    HLock(names);
    p = (const unsigned char *)*names;
    count = (short)((p[0] << 8) | p[1]);
    p += 2;
    for (i = 1; i <= count && i <= AB_MEASURE_MAX_SOURCES; i++) {
        size_t len = p[0] < sizeof(sources->names[0]) ? p[0] : sizeof(sources->names[0]) - 1;
        memcpy(sources->names[i - 1], p + 1, len);
        sources->names[i - 1][len] = 0;
        ab_log("Input: source %d is \"%s\"", i, sources->names[i - 1]);
        if (!sources->line && ContainsLine(p)) sources->line = i;
        sources->count = i;
        p += 1 + p[0];
    }
    HUnlock(names);
    DisposeHandle(names);
}

int ab_measure_list_sources(ab_measure_sources *sources)
{
    long ref = 0;
    memset(sources, 0, sizeof(*sources));
    if (SPBOpenDevice(NULL, siReadPermission, &ref) != noErr) return 0;
    ListSources(ref, sources);
    SPBCloseDevice(ref);
    return sources->count;
}

static void Poll(long ref)
{
    short status, meter;
    unsigned long total, recorded, total_ms, recorded_ms;
    if (SPBGetRecordingStatus(ref, &status, &meter, &total, &recorded, &total_ms, &recorded_ms)) return;
    if (gJumps < MAX_JUMPS && (gJumps == 0 || recorded != gJumpCount[gJumps - 1])) {
        gJumpTime[gJumps] = NowUs();
        gJumpCount[gJumps] = recorded;
        gJumps++;
    }
}

static void Sort(int32_t *v, int n)
{
    int i, j;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && v[j - 1] > v[j]; j--) {
            int32_t t = v[j]; v[j] = v[j - 1]; v[j - 1] = t;
        }
}

/* Finds each click in the recording and how long after the queued buffers it
   was heard. */
static void Analyse(const int16_t *rec, long frames, short channels, long bytes_per_unit, int clicks,
    ab_measure_result *result)
{
    int32_t delays[AB_MEASURE_MAX_CLICKS];
    int found = 0, i, j;
    for (i = 0; i < clicks; i++) {
        int64_t believed = gBelieved[i], anchor = INT64_MAX;
        long expected, from, to, quiet_from, quiet_to, f, peak_frame = -1;
        int32_t peak = 0;
        int64_t noise_sum = 0;
        long noise_n = 0;
        int32_t noise, delay;
        /* The recording's frame 0 was captured at "anchor" or earlier: each
           progress step bounds it from above, and the tightest wins. */
        for (j = 0; j < gJumps; j++) {
            int64_t t = gJumpTime[j], start;
            int64_t counted = (int64_t)gJumpCount[j] * bytes_per_unit / (2 * channels);
            if (t < believed - ANCHOR_WINDOW_US || t > believed + ANCHOR_WINDOW_US || counted == 0) continue;
            start = t - counted * 1000000 / RATE;
            if (start < anchor) anchor = start;
        }
        if (anchor == INT64_MAX) {
            ab_log("Click %2d: no recording progress near it", i + 1);
            continue;
        }
        expected = (long)((believed - anchor) * RATE / 1000000);
        from = expected - (long)((int64_t)SEARCH_BEFORE_US * RATE / 1000000);
        to = expected + (long)((int64_t)SEARCH_AFTER_US * RATE / 1000000);
        quiet_from = expected - (long)((int64_t)150000 * RATE / 1000000);
        quiet_to = from;
        if (quiet_from < 0 || to >= frames) {
            ab_log("Click %2d: outside the recording", i + 1);
            continue;
        }
        for (f = quiet_from; f < quiet_to; f++) {
            int32_t s = rec[f * channels];
            noise_sum += (int64_t)s * s;
            noise_n++;
        }
        for (f = from; f < to; f++) {
            int c;
            for (c = 0; c < channels; c++) {
                int32_t s = rec[f * channels + c];
                if (s < 0) s = -s;
                if (s > peak) { peak = s; peak_frame = f; }
            }
        }
        noise = 0;
        while ((int64_t)(noise + 1) * (noise + 1) * noise_n <= noise_sum) noise++;
        delay = (int32_t)(anchor + (int64_t)peak_frame * 1000000 / RATE - believed);
        if (peak < 200 || peak < 8 * (noise + 1)) {
            ab_log("Click %2d: not found (peak %ld, noise %ld)", i + 1, (long)peak, (long)noise);
            continue;
        }
        ab_log("Click %2d: heard %ld us after the queued buffers (peak %ld, noise %ld)",
            i + 1, (long)delay, (long)peak, (long)noise);
        delays[found++] = delay;
    }
    result->heard = found;
    if (found < clicks / 2 || found < 3) {
        result->status = AB_MEASURE_NOT_HEARD;
        return;
    }
    Sort(delays, found);
    result->delay_us = delays[found / 2];
    result->min_us = delays[0];
    result->max_us = delays[found - 1];
    result->status = AB_MEASURE_OK;
}

void ab_measure_run(short source, ab_measure_progress progress, void *context, ab_measure_result *result)
{
    SndChannelPtr chan = NULL;
    long ref = 0;
    SPB spb;
    Handle rec = NULL;
    ab_measure_sources sources;
    short channels = 2, size = 16, playthru = 0, off = 0, selected = 0, i;
    short saved_source = 0, saved_playthru = 0;
    int have_source = 0, have_playthru = 0, have_volume = 0, recording = 0;
    long saved_volume = 0;
    UnsignedFixed rate = rate44khz;
    OSType compression = 'NONE';
    unsigned long start, last;
    long bytes_per_unit, frames, record_us;
    int64_t started_us;
    int clicks;
    OSErr err;

    memset(result, 0, sizeof(*result));
    err = SPBOpenDevice(NULL, siWritePermission, &ref);
    if (err) {
        ab_log("Measure: no sound input device (%d)", err);
        result->status = AB_MEASURE_NO_INPUT;
        return;
    }

    if (SPBGetDeviceInfo(ref, siInputSource, &saved_source) == noErr) have_source = 1;
    if (SPBGetDeviceInfo(ref, siPlayThruOnOff, &saved_playthru) == noErr) have_playthru = 1;
    ab_log("Input: source %d selected, playthrough %d", saved_source, saved_playthru);
    ListSources(ref, &sources);
    if (source > 0) {
        err = SPBSetDeviceInfo(ref, siInputSource, &source);
        ab_log("Input: selecting source %d%s", source, err ? " failed" : "");
    }
    err = SPBSetDeviceInfo(ref, siPlayThruOnOff, &off);
    if (err) ab_log("Input: turning playthrough off failed (%d)", err);
    SPBSetDeviceInfo(ref, siSampleRate, &rate);
    SPBSetDeviceInfo(ref, siSampleSize, &size);
    SPBSetDeviceInfo(ref, siNumberChannels, &channels);
    SPBSetDeviceInfo(ref, siCompressionType, &compression);
    SPBGetDeviceInfo(ref, siSampleRate, &rate);
    SPBGetDeviceInfo(ref, siSampleSize, &size);
    SPBGetDeviceInfo(ref, siNumberChannels, &channels);
    SPBGetDeviceInfo(ref, siCompressionType, &compression);
    SPBGetDeviceInfo(ref, siInputSource, &selected);
    SPBGetDeviceInfo(ref, siPlayThruOnOff, &playthru);
    ab_log("Input: %lu Hz, %d-bit, %d channels, compression '%c%c%c%c', source %d, playthrough %d",
        (unsigned long)(rate >> 16), size, channels, (char)(compression >> 24), (char)(compression >> 16),
        (char)(compression >> 8), (char)compression, selected, playthru);
    if ((rate >> 16) != RATE || size != 16 || (channels != 1 && channels != 2) || compression != 'NONE') {
        ab_log("Measure: the input cannot record 44100 Hz 16-bit uncompressed");
        result->status = AB_MEASURE_NO_FORMAT;
        goto done;
    }

    /* Temporary memory first: the recording is larger than what AirBeige
       keeps free in its own partition. */
    rec = TempNewHandle(RECORD_BYTES, &err);
    if (!rec) rec = NewHandle(RECORD_BYTES);
    if (!rec) {
        ab_log("Measure: no memory for the recording");
        result->status = AB_MEASURE_NO_MEMORY;
        goto done;
    }
    HLock(rec);
    frames = RECORD_BYTES / (2 * channels);
    record_us = (long)((int64_t)frames * 1000000 / RATE);
    clicks = (int)((record_us - 1500000L) / ((int64_t)CLICK_EVERY * BUFFER_FRAMES * 1000000 / RATE));
    if (clicks > AB_MEASURE_MAX_CLICKS) clicks = AB_MEASURE_MAX_CLICKS;

    gStopping = 0;
    gClicking = 0;
    gClickLimit = clicks;
    gFilled = 0;
    gClicks = 0;
    gJumps = 0;
    for (i = 0; i < BUFFER_COUNT; i++) {
        ExtSoundHeader *h = &gBuffers[i].header;
        memset(h, 0, sizeof(*h));
        memset(gBuffers[i].samples, 0, sizeof(gBuffers[i].samples));
        h->samplePtr = (Ptr)gBuffers[i].samples;
        h->numChannels = 2;
        h->sampleRate = rate44khz;
        h->encode = extSH;
        h->baseFrequency = kMiddleC;
        h->numFrames = BUFFER_FRAMES;
        h->sampleSize = 16;
    }
    if (GetDefaultOutputVolume(&saved_volume) == noErr) have_volume = 1;
    SetDefaultOutputVolume(((long)AB_MEASURE_VOLUME << 16) | AB_MEASURE_VOLUME);
    ab_log("Output: system volume 0x%08lx, set to 0x%04x for the measurement", saved_volume, AB_MEASURE_VOLUME);
    if (!gCallback) gCallback = NewSndCallBackUPP(BufferDone);
    err = SndNewChannel(&chan, sampledSynth, initStereo, gCallback);
    if (err) {
        ab_log("Measure: SndNewChannel: %d", err);
        chan = NULL;
        result->status = AB_MEASURE_FAILED;
        result->err = err;
        goto done;
    }
    for (i = 0; i < BUFFER_COUNT; i++) Queue(chan, i);

    memset(&spb, 0, sizeof(spb));
    spb.inRefNum = ref;
    spb.count = RECORD_BYTES;
    spb.bufferLength = RECORD_BYTES;
    spb.bufferPtr = *rec;
    err = SPBRecord(&spb, true);
    if (err) {
        ab_log("Measure: SPBRecord: %d", err);
        result->status = AB_MEASURE_FAILED;
        result->err = err;
        goto done;
    }
    recording = 1;
    ab_log("Recording %ld ms with %d clicks", record_us / 1000, clicks);

    started_us = NowUs();
    start = last = TickCount();
    while (spb.error > 0) {
        Poll(ref);
        if (!gClicking && TickCount() - start >= 30) gClicking = 1; /* half a second of quiet first */
        if (progress && TickCount() - last >= PROGRESS_TICKS) {
            last = TickCount();
            if (progress((long)(NowUs() - started_us), record_us, context)) {
                ab_log("Measure: stopped");
                gClicking = 0;
                SPBStopRecording(ref);
                result->status = AB_MEASURE_STOPPED;
                goto done;
            }
        }
    }
    gClicking = 0;
    recording = 0;
    Poll(ref);
    if (progress) progress(record_us, record_us, context);
    if (spb.error < 0) {
        ab_log("Measure: recording ended with %d", spb.error);
        result->status = AB_MEASURE_FAILED;
        result->err = spb.error;
        goto done;
    }
    if (gJumps < 2 || gJumpCount[gJumps - 1] == 0) {
        ab_log("Measure: no recording progress seen");
        result->status = AB_MEASURE_FAILED;
        goto done;
    }

    /* The progress count's unit: the whole buffer is recorded by now. */
    bytes_per_unit = (RECORD_BYTES + (long)gJumpCount[gJumps - 1] / 2) / (long)gJumpCount[gJumps - 1];
    ab_log("Progress: %d steps, final count %lu, %ld bytes per unit, %d clicks played",
        gJumps, gJumpCount[gJumps - 1], bytes_per_unit, gClicks);
    result->clicks = gClicks;
    Analyse((const int16_t *)*rec, frames, channels, bytes_per_unit, gClicks, result);
    if (result->status == AB_MEASURE_OK)
        ab_log("Result: %d of %d clicks; output delay: median %ld us, range %ld..%ld us",
            result->heard, result->clicks, (long)result->delay_us, (long)result->min_us, (long)result->max_us);
    else
        ab_log("Result: found %d of %d clicks", result->heard, result->clicks);

done:
    /* A stopped recording finishes asynchronously; its buffer stays until then. */
    if (recording) {
        start = TickCount();
        while (spb.error > 0 && TickCount() - start < 60) {}
    }
    if (chan) {
        gStopping = 1;
        start = TickCount();
        while (TickCount() - start < 10) {} /* the callback sees gStopping and queues nothing more */
        SndDisposeChannel(chan, true);
    }
    if (have_volume) SetDefaultOutputVolume(saved_volume);
    if (have_source) SPBSetDeviceInfo(ref, siInputSource, &saved_source);
    if (have_playthru) SPBSetDeviceInfo(ref, siPlayThruOnOff, &saved_playthru);
    SPBCloseDevice(ref);
    if (rec) DisposeHandle(rec);
}
