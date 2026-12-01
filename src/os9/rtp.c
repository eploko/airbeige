#include "rtp.h"

#include <string.h>
#include <Files.h> /* Universal Interfaces 3.4: before OpenTransportProviders.h */
#include <OpenTransport.h>
#include <OpenTransportProviders.h>
#include <Timer.h>
#include "alac_decoder.h"
#include "airplay_crypto.h"
#include "clock.h"
#include "log.h"
#include "queue.h"
#include "ring.h"
#include "timeline.h"

#define AUDIO_PACKET_BYTES 2048
#define STATUS_INTERVAL_US 10000000
#define RING_FRAMES 180224 /* about 4.1 s at 44.1 kHz: 512 packets of 352 frames */
#define RING_MAX_SLOTS 1024 /* packets of fewer than 176 frames get a shorter ring */

typedef struct {
	EndpointRef ep;
	uint16_t port;
} Endpoint;

static Endpoint gAudio = { kOTInvalidEndpointRef, 0 };
static Endpoint gControl = { kOTInvalidEndpointRef, 0 };
static Endpoint gTiming = { kOTInvalidEndpointRef, 0 };

/* Shared with the notifiers. */
static ab_packet_queue gTimingQueue, gControlQueue;
static volatile int gActive;
static volatile uint32_t gAudioPackets, gAudioGaps, gAudioOther;
static volatile uint16_t gLastSeq;
static volatile int gHaveSeq;
static volatile uint32_t gLastRtp;
static volatile uint32_t gDecodeErrors, gDecoded, gDecodeUsMax, gDecodeUsTotal;

/* Decoding state: set up at task time before the session goes active. */
static int16_t gRingPcm[RING_FRAMES * 2];
static volatile uint32_t gRingSlots[RING_MAX_SLOTS];
static ab_ring gRing;
static ab_alac *gDecoder;
static ab_audio_cipher gCipher;
static int gEncrypted, gCodecAlac;
static uint32_t gFramesPerPacket, gChannels;

/* Task time only. */
static InetHost gSender;
static uint16_t gSenderControlPort, gSenderTimingPort;
static ab_stream gStream;
static ab_clock gClock;
static ab_timeline gTimeline;
static int64_t gLastRequestUs, gNextRequestUs, gNextStatusUs;
static int gRequestsSent;
static uint32_t gSyncs, gTimingReplies, gLoggedLatency;
static int64_t gLoggedOffset;

/* The published schedule: written at task time into the copy not in use,
   then the index flips. Interrupts cannot run in the middle of the flip. */
static ab_schedule gSchedule[2];
static volatile int gScheduleIndex;
static volatile int gScheduleReady;

static int64_t NowUs(void)
{
	UnsignedWide w;
	Microseconds(&w);
	return (int64_t)(((uint64_t)w.hi << 32) | w.lo);
}

static uint16_t Be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t Be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* ---- Notifiers: deferred-task time. No allocation, no Toolbox, no floating point. ---- */

static void QueueAll(EndpointRef ep, ab_packet_queue *q)
{
	uint8_t buf[AB_QUEUE_BYTES];
	InetAddress from;
	TUnitData ud;
	OTFlags flags;

	for (;;) {
		memset(&ud, 0, sizeof(ud));
		ud.addr.maxlen = sizeof(from);
		ud.addr.buf = (UInt8 *)&from;
		ud.udata.maxlen = sizeof(buf);
		ud.udata.buf = buf;
		if (OTRcvUData(ep, &ud, &flags) != kOTNoError) break;
		if (gActive) ab_queue_push(q, buf, ud.udata.len, NowUs());
	}
}

static pascal void TimingNotifier(void *context, OTEventCode code, OTResult result, void *cookie)
{
	(void)context; (void)result; (void)cookie;
	if (code == T_DATA) QueueAll(gTiming.ep, &gTimingQueue);
}

static pascal void ControlNotifier(void *context, OTEventCode code, OTResult result, void *cookie)
{
	(void)context; (void)result; (void)cookie;
	if (code == T_DATA) QueueAll(gControl.ep, &gControlQueue);
}

/* Decrypts a payload in place and decodes it into its ring slot. */
static void Decode(uint32_t rtp, uint8_t *payload, size_t len)
{
	int64_t start = NowUs();
	int16_t *slot;
	uint32_t frames = 0, us;
	int ok;

	if (gEncrypted) ab_audio_cipher_decrypt(&gCipher, payload, len);
	slot = ab_ring_begin_write(&gRing, rtp);
	if (!slot) return; /* late, early or off the grid: counted by the ring */
	if (gCodecAlac) {
		ok = ab_alac_decode(gDecoder, payload, len, slot, gFramesPerPacket, &frames) && frames == gFramesPerPacket;
	} else {
		/* L16 is big-endian PCM: native on the G4. */
		ok = len == (size_t)gFramesPerPacket * gChannels * 2;
		if (ok) memcpy(slot, payload, len);
	}
	if (!ok) { gDecodeErrors++; return; }
	ab_ring_commit(&gRing, rtp);
	us = (uint32_t)(NowUs() - start);
	gDecoded++;
	gDecodeUsTotal += us;
	if (us > gDecodeUsMax) gDecodeUsMax = us;
}

static pascal void AudioNotifier(void *context, OTEventCode code, OTResult result, void *cookie)
{
	static uint8_t buf[AUDIO_PACKET_BYTES];
	InetAddress from;
	TUnitData ud;
	OTFlags flags;

	(void)context; (void)result; (void)cookie;
	if (code != T_DATA) return;
	for (;;) {
		memset(&ud, 0, sizeof(ud));
		ud.addr.maxlen = sizeof(from);
		ud.addr.buf = (UInt8 *)&from;
		ud.udata.maxlen = sizeof(buf);
		ud.udata.buf = buf;
		if (OTRcvUData(gAudio.ep, &ud, &flags) != kOTNoError) break;
		if (!gActive) continue;
		/* Audio is payload type 0x60 (marker bit masked off); count the rest. */
		if (ud.udata.len < 12 || (buf[1] & 0x7F) != 0x60) { gAudioOther++; continue; }
		{
			uint16_t seq = Be16(buf + 2);
			if (gHaveSeq && seq != (uint16_t)(gLastSeq + 1)) gAudioGaps++;
			gLastSeq = seq;
			gHaveSeq = 1;
			gLastRtp = Be32(buf + 4);
			gAudioPackets++;
			Decode(gLastRtp, buf + 12, ud.udata.len - 12);
		}
	}
}

/* ---- Task time ---- */

static int Open(Endpoint *e, uint16_t port, OTNotifyProcPtr notifier)
{
	InetAddress addr;
	TBind req;
	OSStatus err;

	e->ep = OTOpenEndpoint(OTCreateConfiguration(kUDPName), 0, NULL, &err);
	if (err) {
		ab_log("UDP: could not open an endpoint: %ld", (long)err);
		e->ep = kOTInvalidEndpointRef;
		return 0;
	}
	OTSetSynchronous(e->ep);
	OTInitInetAddress(&addr, port, 0);
	memset(&req, 0, sizeof(req));
	req.addr.len = sizeof(addr);
	req.addr.buf = (UInt8 *)&addr;
	err = OTBind(e->ep, &req, NULL);
	if (err) {
		ab_log("UDP: could not bind port %u: %ld", port, (long)err);
		OTCloseProvider(e->ep);
		e->ep = kOTInvalidEndpointRef;
		return 0;
	}
	e->port = port;
	OTInstallNotifier(e->ep, NewOTNotifyUPP(notifier), NULL);
	OTSetAsynchronous(e->ep);
	OTSetNonBlocking(e->ep);
	return 1;
}

int ab_rtp_open(const ab_ports *ports)
{
	if (!Open(&gAudio, ports->audio, AudioNotifier)
		|| !Open(&gControl, ports->control, ControlNotifier)
		|| !Open(&gTiming, ports->timing, TimingNotifier)) {
		ab_rtp_close();
		return 0;
	}
	ab_log("UDP: audio %u, control %u, timing %u", ports->audio, ports->control, ports->timing);
	return 1;
}

/* Task time: the decoder allocates. Returns 0 if the stream cannot be played. */
static int SetUpDecoding(const ab_stream *stream)
{
	if (gDecoder) { ab_alac_destroy(gDecoder); gDecoder = NULL; }
	gCodecAlac = stream->codec == AB_CODEC_ALAC;
	gFramesPerPacket = gCodecAlac ? stream->fmtp[1] : 352;
	gChannels = gCodecAlac ? stream->fmtp[7] : 2;
	if (gCodecAlac) {
		gDecoder = ab_alac_create(stream->fmtp);
		if (!gDecoder) {
			ab_log("Session: cannot decode this stream (fmtp %lu frames, %lu-bit, %lu channels)",
				(unsigned long)stream->fmtp[1], (unsigned long)stream->fmtp[3], (unsigned long)stream->fmtp[7]);
			return 0;
		}
	}
	if (gChannels != 2) {
		ab_log("Session: only stereo is supported");
		return 0;
	}
	gEncrypted = stream->encrypted;
	if (gEncrypted) ab_audio_cipher_init(&gCipher, stream->aes_key, stream->aes_iv);
	{
		uint32_t slots = RING_FRAMES / gFramesPerPacket;
		if (slots > RING_MAX_SLOTS) slots = RING_MAX_SLOTS;
		ab_ring_init(&gRing, gRingPcm, gRingSlots, slots, gFramesPerPacket, gChannels);
	}
	return 1;
}

void ab_rtp_start(const uint8_t sender_ipv4[4], uint16_t sender_control_port,
	uint16_t sender_timing_port, const ab_stream *stream)
{
	gActive = 0;
	gSender = ((InetHost)sender_ipv4[0] << 24) | ((InetHost)sender_ipv4[1] << 16)
		| ((InetHost)sender_ipv4[2] << 8) | sender_ipv4[3];
	gSenderControlPort = sender_control_port;
	gSenderTimingPort = sender_timing_port;
	gStream = *stream;
	if (!SetUpDecoding(stream)) return;
	ab_clock_init(&gClock);
	memset(&gTimeline, 0, sizeof(gTimeline));
	gScheduleReady = 0;
	ab_queue_init(&gTimingQueue);
	ab_queue_init(&gControlQueue);
	gAudioPackets = gAudioGaps = gAudioOther = 0;
	gDecodeErrors = gDecoded = gDecodeUsMax = gDecodeUsTotal = 0;
	gHaveSeq = 0;
	gRequestsSent = 0;
	gSyncs = gTimingReplies = gLoggedLatency = 0;
	gLoggedOffset = 0;
	gNextRequestUs = gNextStatusUs = NowUs();
	gNextStatusUs += STATUS_INTERVAL_US;
	AB_COMPILER_BARRIER();
	gActive = 1;
	ab_log("Session: sender %d.%d.%d.%d, control port %u, timing port %u",
		sender_ipv4[0], sender_ipv4[1], sender_ipv4[2], sender_ipv4[3], sender_control_port, sender_timing_port);
}

void ab_rtp_stop(void)
{
	if (!gActive) return;
	gActive = 0;
	ab_log("Session: ended after %lu audio packets (%lu gaps), %lu sync packets, %lu timing replies",
		(unsigned long)gAudioPackets, (unsigned long)gAudioGaps, (unsigned long)gSyncs, (unsigned long)gTimingReplies);
	ab_log("Session: decoded %lu packets (%lu errors, %lu refused), %lu us average, %lu us worst",
		(unsigned long)gDecoded, (unsigned long)gDecodeErrors, (unsigned long)gRing.refused,
		(unsigned long)(gDecoded ? gDecodeUsTotal / gDecoded : 0), (unsigned long)gDecodeUsMax);
}

static void SendTimingRequest(int64_t now)
{
	uint8_t pkt[AB_TIMING_PACKET_BYTES];
	InetAddress to;
	TUnitData ud;

	ab_timing_request(pkt);
	OTInitInetAddress(&to, gSenderTimingPort, gSender);
	memset(&ud, 0, sizeof(ud));
	ud.addr.len = sizeof(to);
	ud.addr.buf = (UInt8 *)&to;
	ud.udata.len = sizeof(pkt);
	ud.udata.buf = pkt;
	gLastRequestUs = now;
	if (OTSndUData(gTiming.ep, &ud) != kOTNoError) ab_log("Timing: send failed");
	gRequestsSent++;
	/* shairport-sync's schedule: four requests 0.3 s apart, then every 3 s. */
	gNextRequestUs = now + (gRequestsSent < 4 ? 300000 : 3000000);
}

static void DrainTiming(void)
{
	const ab_queued_packet *p;
	while ((p = ab_queue_peek(&gTimingQueue)) != NULL) {
		uint64_t received, sent;
		if (ab_timing_reply(p->data, p->len, &received, &sent)) {
			gTimingReplies++;
			if (!ab_clock_add_exchange(&gClock, gLastRequestUs, p->local_us, received, sent))
				ab_log("Timing: reply discarded (round trip %ld us)", (long)(p->local_us - gLastRequestUs));
		}
		ab_queue_pop(&gTimingQueue);
	}
}

static void DrainControl(void)
{
	const ab_queued_packet *p;
	while ((p = ab_queue_peek(&gControlQueue)) != NULL) {
		/* As in shairport-sync, sync packets wait for a clock estimate. */
		if (gClock.estimate.valid && ab_timeline_apply_sync(&gTimeline, p->data, p->len,
				gStream.min_latency, gStream.max_latency, gStream.airplay_version)) {
			gSyncs++;
			if (gTimeline.latency != gLoggedLatency) {
				gLoggedLatency = gTimeline.latency;
				ab_log("Sync: latency %lu frames (%lu ms)", (unsigned long)gTimeline.latency,
					(unsigned long)(gTimeline.latency * 1000UL / AB_SAMPLE_RATE));
			}
		}
		ab_queue_pop(&gControlQueue);
	}
}

static void LogStatus(int64_t now)
{
	int64_t offset = gClock.estimate.valid ? ab_clock_local_to_remote(&gClock.estimate, now) - now : 0;
	ab_log("Status: %lu audio packets (%lu gaps, %lu other), last RTP %lu; %lu syncs; "
		"clock %s, %d samples, offset moved %ld us, drift %ld ppb; queues dropped %lu/%lu",
		(unsigned long)gAudioPackets, (unsigned long)gAudioGaps, (unsigned long)gAudioOther,
		(unsigned long)gLastRtp, (unsigned long)gSyncs, gClock.estimate.valid ? "valid" : "not yet valid",
		gClock.count, (long)(gLoggedOffset ? offset - gLoggedOffset : 0), (long)gClock.estimate.drift_ppb,
		(unsigned long)gTimingQueue.dropped, (unsigned long)gControlQueue.dropped);
	gLoggedOffset = offset;
}

static void Publish(void)
{
	int next = !gScheduleIndex;
	gSchedule[next].clock = gClock.estimate;
	gSchedule[next].timeline = gTimeline;
	AB_COMPILER_BARRIER();
	gScheduleIndex = next;
	gScheduleReady = gClock.estimate.valid && gTimeline.valid;
}

int ab_rtp_schedule(ab_schedule *out)
{
	int index;
	if (!gActive || !gScheduleReady) return 0;
	index = gScheduleIndex;
	AB_COMPILER_BARRIER();
	*out = gSchedule[index];
	return 1;
}

void ab_rtp_idle(void)
{
	int64_t now;
	if (!gActive) return;
	now = NowUs();
	DrainTiming();
	DrainControl();
	Publish();
	if (now >= gNextRequestUs) SendTimingRequest(now);
	if (now >= gNextStatusUs) {
		LogStatus(now);
		gNextStatusUs = now + STATUS_INTERVAL_US;
	}
}

void ab_rtp_get_stats(ab_rtp_stats *stats)
{
	stats->audio_packets = gAudioPackets;
	stats->audio_gaps = gAudioGaps;
	stats->audio_other = gAudioOther;
	stats->syncs = gSyncs;
	stats->timing_replies = gTimingReplies;
	stats->clock_valid = gClock.estimate.valid;
	stats->clock_samples = gClock.count;
	stats->drift_ppb = gClock.estimate.drift_ppb;
	stats->latency = gTimeline.latency;
	stats->decoded = gDecoded;
	stats->decode_errors = gDecodeErrors;
	stats->refused = gRing.refused;
	stats->decode_us_max = gDecodeUsMax;
	stats->decode_us_average = gDecoded ? gDecodeUsTotal / gDecoded : 0;
}

uint32_t ab_rtp_read(uint32_t rtp, uint32_t frames, int16_t *out)
{
	return ab_ring_read(&gRing, rtp, frames, out);
}

int64_t ab_rtp_local_to_remote(int64_t local_us)
{
	return ab_clock_local_to_remote(&gClock.estimate, local_us);
}

static void Close(Endpoint *e)
{
	if (e->ep == kOTInvalidEndpointRef) return;
	OTRemoveNotifier(e->ep);
	OTCloseProvider(e->ep);
	e->ep = kOTInvalidEndpointRef;
}

void ab_rtp_close(void)
{
	ab_rtp_stop();
	Close(&gAudio);
	Close(&gControl);
	Close(&gTiming);
}
