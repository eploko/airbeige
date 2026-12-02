/* Measures how late AirBeige's sound is heard compared with when playback
   believes it is heard, with the G4's line out cabled to its own line in.

   Output: a Sound Manager channel shaped like playback.c's (the same buffer
   size and count, refilled from the callback); every CLICK_EVERY buffers the
   buffer starts with a one-sample click, and the callback notes the moment
   playback's formula says that frame is heard (AB_PLAYBACK_HEARD_AFTER_US).

   Input: the line in is recorded asynchronously; the recording's progress is
   polled continuously, and each time the recorded count grows, the frames
   counted so far were captured no later than that moment. The earliest such
   bound near each click places the recording on the Microseconds clock.

   The result is the formula's error. Delays on the input side (the codec's
   input filter, the driver's interrupt) can only make it look larger, so it is
   an upper bound on what AB_PLAYBACK_OUTPUT_LATENCY_US should add.

   It plays short clicks through the G4's speaker and line out at a fixed
   system volume (TEST_VOLUME), so the result does not depend on the slider.
   It turns playthrough off (the cable would feed back) and selects the line
   input, and puts the volume and both settings back afterwards. */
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
#define MAX_CLICKS 40
#define RECORD_BYTES (1600L * 1024)
#define MAX_JUMPS 20000
#define ANCHOR_WINDOW_US 300000    /* progress bounds used for each click */
#define SEARCH_BEFORE_US 20000
#define SEARCH_AFTER_US 200000
#define TEST_VOLUME 0x0060          /* of 0x0100 */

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
static volatile int64_t gBelieved[MAX_CLICKS];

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
   before it has been taken, and is heard AB_PLAYBACK_HEARD_AFTER_US later. */
static pascal void BufferDone(SndChannelPtr chan, SndCommand *cmd)
{
	short index = cmd->param1;
	Buffer *b = &gBuffers[index];
	int64_t heard;
	if (gStopping) return;
	heard = NowUs() + AB_PLAYBACK_HEARD_AFTER_US;
	memset(b->samples, 0, sizeof(b->samples));
	gFilled++;
	if (gClicking && gFilled % CLICK_EVERY == 0 && gClicks < gClickLimit) {
		b->samples[0] = b->samples[1] = 32767;
		gBelieved[gClicks] = heard;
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

/* Logs the input sources and returns the index of the line input, or 0. */
static short FindLineInput(long ref)
{
	Handle names = NULL;
	short found = 0, count, i;
	const unsigned char *p;
	OSErr err = SPBGetDeviceInfo(ref, siInputSourceNames, &names);
	if (err || !names) {
		ab_log("Input: no source names (%d)", err);
		return 0;
	}
	HLock(names);
	p = (const unsigned char *)*names;
	count = (short)((p[0] << 8) | p[1]);
	p += 2;
	for (i = 1; i <= count; i++) {
		char name[256];
		memcpy(name, p + 1, p[0]);
		name[p[0]] = 0;
		ab_log("Input: source %d is \"%s\"", i, name);
		if (!found && ContainsLine(p)) found = i;
		p += 1 + p[0];
	}
	HUnlock(names);
	DisposeHandle(names);
	return found;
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

static int CompareInt32(const void *a, const void *b)
{
	int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
	return x < y ? -1 : x > y;
}

static void Sort(int32_t *v, int n)
{
	int i, j;
	for (i = 1; i < n; i++)
		for (j = i; j > 0 && CompareInt32(&v[j - 1], &v[j]) > 0; j--) {
			int32_t t = v[j]; v[j] = v[j - 1]; v[j - 1] = t;
		}
}

/* Finds each click in the recording and logs how late it was heard. */
static void Analyse(const int16_t *rec, long frames, short channels, long bytes_per_unit, int clicks)
{
	int32_t errors[MAX_CLICKS];
	int found = 0, i, j;
	int32_t loudest = 0;
	long loudest_frame = 0, f;
	for (f = 0; f < frames * channels; f++) {
		int32_t s = rec[f] < 0 ? -rec[f] : rec[f];
		if (s > loudest) { loudest = s; loudest_frame = f / channels; }
	}
	ab_log("Recording: loudest sample %ld at %ld ms", (long)loudest, (long)((int64_t)loudest_frame * 1000 / RATE));
	for (i = 0; i < clicks; i++) {
		int64_t believed = gBelieved[i], anchor = INT64_MAX;
		long expected, from, to, quiet_from, quiet_to, f, peak_frame = -1;
		int32_t peak = 0;
		int64_t noise_sum = 0;
		long noise_n = 0;
		int32_t noise, error;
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
		error = (int32_t)(anchor + (int64_t)peak_frame * 1000000 / RATE - believed);
		if (peak < 200 || peak < 8 * (noise + 1)) {
			ab_log("Click %2d: not found (peak %ld, noise %ld)", i + 1, (long)peak, (long)noise);
			continue;
		}
		ab_log("Click %2d: heard %ld us after the formula's time (peak %ld, noise %ld)",
			i + 1, (long)error, (long)peak, (long)noise);
		errors[found++] = error;
	}
	if (found < clicks / 2 || found < 3) {
		ab_log("FAIL found %d of %d clicks: is the cable in line out and line in, and the volume up?", found, clicks);
		return;
	}
	Sort(errors, found);
	ab_log("Result: %d of %d clicks; heard after the formula's time: median %ld us, range %ld..%ld us",
		found, clicks, (long)errors[found / 2], (long)errors[0], (long)errors[found - 1]);
	ab_log("Result: AB_PLAYBACK_OUTPUT_LATENCY_US is %ld; the median is (at most) what to add to it",
		(long)AB_PLAYBACK_OUTPUT_LATENCY_US);
}

int main(void)
{
	SndChannelPtr chan = NULL;
	long ref = 0;
	SPB spb;
	Ptr rec = NULL;
	short channels = 2, size = 16, playthru = 0, off = 0, source = 0, line, i;
	short saved_source = 0, saved_playthru = 0;
	int have_source = 0, have_playthru = 0, have_volume = 0;
	long saved_volume = 0;
	UnsignedFixed rate = rate44khz;
	OSType compression = 'NONE';
	unsigned long start;
	long bytes_per_unit, frames, record_us;
	int clicks;
	OSErr err;
	EventRecord e;

	ab_log_open("out");
	err = SPBOpenDevice(NULL, siWritePermission, &ref);
	if (err) { ab_log("FAIL no sound input device (%d)", err); ab_log_close(); return 1; }

	if (SPBGetDeviceInfo(ref, siInputSource, &saved_source) == noErr) have_source = 1;
	if (SPBGetDeviceInfo(ref, siPlayThruOnOff, &saved_playthru) == noErr) have_playthru = 1;
	ab_log("Input: source %d selected, playthrough %d", saved_source, saved_playthru);
	line = FindLineInput(ref);
	if (line) {
		err = SPBSetDeviceInfo(ref, siInputSource, &line);
		ab_log("Input: selecting source %d%s", line, err ? " failed" : "");
	} else {
		ab_log("Input: no source named \"line\"; recording from the selected one");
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
	SPBGetDeviceInfo(ref, siInputSource, &source);
	SPBGetDeviceInfo(ref, siPlayThruOnOff, &playthru);
	ab_log("Input: %lu Hz, %d-bit, %d channels, compression '%c%c%c%c', source %d, playthrough %d",
		(unsigned long)(rate >> 16), size, channels, (char)(compression >> 24), (char)(compression >> 16),
		(char)(compression >> 8), (char)compression, source, playthru);
	if ((rate >> 16) != RATE || size != 16 || (channels != 1 && channels != 2) || compression != 'NONE') {
		ab_log("FAIL the input cannot record 44100 Hz 16-bit uncompressed");
		goto done;
	}

	rec = NewPtr(RECORD_BYTES);
	if (!rec) { ab_log("FAIL no memory for the recording"); goto done; }
	frames = RECORD_BYTES / (2 * channels);
	record_us = (long)((int64_t)frames * 1000000 / RATE);
	clicks = (int)((record_us - 1500000L) / ((int64_t)CLICK_EVERY * BUFFER_FRAMES * 1000000 / RATE));
	if (clicks > MAX_CLICKS) clicks = MAX_CLICKS;
	gClickLimit = clicks;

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
	}
	if (GetDefaultOutputVolume(&saved_volume) == noErr) have_volume = 1;
	SetDefaultOutputVolume(((long)TEST_VOLUME << 16) | TEST_VOLUME);
	ab_log("Output: system volume 0x%08lx, set to 0x%04x for the test", saved_volume, TEST_VOLUME);
	gCallback = NewSndCallBackUPP(BufferDone);
	err = SndNewChannel(&chan, sampledSynth, initStereo, gCallback);
	if (err) { ab_log("FAIL SndNewChannel: %d", err); chan = NULL; goto done; }
	for (i = 0; i < BUFFER_COUNT; i++) Queue(chan, i);

	memset(&spb, 0, sizeof(spb));
	spb.inRefNum = ref;
	spb.count = RECORD_BYTES;
	spb.bufferLength = RECORD_BYTES;
	spb.bufferPtr = rec;
	err = SPBRecord(&spb, true);
	if (err) { ab_log("FAIL SPBRecord: %d", err); goto done; }
	ab_log("Recording %ld ms with %d clicks", record_us / 1000, clicks);

	start = TickCount();
	while (TickCount() - start < 30) Poll(ref); /* half a second of quiet first */
	gClicking = 1;
	while (spb.error > 0) Poll(ref);
	gClicking = 0;
	Poll(ref);
	if (spb.error < 0) { ab_log("FAIL recording ended with %d", spb.error); goto done; }
	if (gJumps < 2 || gJumpCount[gJumps - 1] == 0) { ab_log("FAIL no recording progress seen"); goto done; }

	/* The progress count's unit: the whole buffer is recorded by now. */
	bytes_per_unit = (RECORD_BYTES + (long)gJumpCount[gJumps - 1] / 2) / (long)gJumpCount[gJumps - 1];
	ab_log("Progress: %d steps, final count %lu, %ld bytes per unit, %d clicks played",
		gJumps, gJumpCount[gJumps - 1], bytes_per_unit, gClicks);
	Analyse((const int16_t *)rec, frames, channels, bytes_per_unit, gClicks);

done:
	if (chan) {
		gStopping = 1;
		start = TickCount();
		while (TickCount() - start < 10) WaitNextEvent(everyEvent, &e, 1, NULL);
		SndDisposeChannel(chan, true);
	}
	if (have_volume) SetDefaultOutputVolume(saved_volume);
	if (have_source) SPBSetDeviceInfo(ref, siInputSource, &saved_source);
	if (have_playthru) SPBSetDeviceInfo(ref, siPlayThruOnOff, &saved_playthru);
	SPBCloseDevice(ref);
	if (rec) DisposePtr(rec);
	ab_log("Done");
	ab_log_close();
	return 0;
}
