/* G4 loopback test for the UDP side of a session (plan step 4), runnable
   without a Mac: the real receiver (src/os9/rtp.c) talks to a fake sender in
   the same application over the G4's own address.

   The fake sender's clock runs 100 ppm fast and is offset by about 124 years,
   like an NTP clock against Microseconds(). It answers timing requests inside
   its notifier, so the exchange is as symmetric as a real one; it sends a sync
   packet every second (latency 77175 + 11025 = 88200 frames, as macOS 27) and
   audio-shaped packets at 44.1 kHz in 352-frame packets.

   The audio is real: a one-second loop of a test signal, encoded by Apple's
   ALAC encoder and AES-encrypted as macOS does. The test plays the receiver's
   ring back about a second behind and compares every frame with the source.

   Checks after RUN_SECONDS (60 by default) go to "out": timing replies,
   clock validity and accuracy, drift, sync packets and latency, audio
   packets without gaps, decoding without errors, bit-exact audio in the
   ring, and decode time per packet.

   The same file builds the other loopback programs: AirBeigeG4Loss
   (DROP_EVERY: one packet in 50 lost, and recovered by resend requests),
   AirBeigeG4Playback (PLAYBACK_TEST: the ring played through the Sound
   Manager, muted, checked for lateness and drift instead of compared, with
   the output delay changed mid-run), AirBeigeG4Stall (STALL_TEST: the same
   with the event loop stalled for 10 s) and AirBeigeG4Soak (the playback
   test for two hours). */
#include <stdio.h>
#include <string.h>
#include <Events.h>
#include <Files.h> /* Universal Interfaces 3.4: before OpenTransportProviders.h */
#include <OpenTransport.h>
#include <OpenTransportProviders.h>
#include <Timer.h>
#include "alac_encode.h"
#include "bearssl_block.h"
#include "log.h"
#include "netinfo.h"
#include "rtp.h"
#ifdef PLAYBACK_TEST
#include "playback.h"
#endif

#ifndef RUN_SECONDS
#define RUN_SECONDS 60
#endif
#ifndef DROP_EVERY
#define DROP_EVERY 0 /* > 0: the sender loses one packet in DROP_EVERY and answers resend requests */
#endif
#define FIRST_SEQ 1000
#define DRIFT_PPM 100
#define SENDER_OFFSET_US 3900000000000000LL
#define RTP_BASE 1150860632u
#define FRAMES_PER_PACKET 352
#define DELAY_CHANGE_MS 100

static const ab_ports kReceiver = { 6000, 6001, 6002 };
enum { kSenderAudio = 7000, kSenderControl = 7001, kSenderTiming = 7002 };

#define LOOP_PACKETS 125 /* one second of 352-frame packets */
#define MAX_PACKET 1500

static const uint8_t kKey[16] = { 0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6, 0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c };
static const uint8_t kIv[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

static int16_t gSource[LOOP_PACKETS][FRAMES_PER_PACKET * 2];
static uint8_t gEncrypted[LOOP_PACKETS][MAX_PACKET];
static size_t gEncryptedLen[LOOP_PACKETS];

static EndpointRef gAudioOut, gControlOut, gTimingResponder;
static InetHost gSelf;
static int64_t gStartLocal;
static volatile uint32_t gTimingAnswered;

static int64_t NowUs(void)
{
    UnsignedWide w;
    Microseconds(&w);
    return (int64_t)(((uint64_t)w.hi << 32) | w.lo);
}

/* The fake sender's clock, integer-only so the notifier can use it. */
static int64_t SenderUs(int64_t local_us)
{
    return local_us + SENDER_OFFSET_US + local_us / (1000000 / DRIFT_PPM);
}

static void PutNtp(uint8_t *p, int64_t us)
{
    uint64_t seconds = (uint64_t)us / 1000000u;
    uint64_t fraction = (((uint64_t)us % 1000000u) << 32) / 1000000u;
    uint64_t ntp = (seconds << 32) | fraction;
    int i;
    for (i = 0; i < 8; i++) p[i] = (uint8_t)(ntp >> (56 - 8 * i));
}

static void Put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* RTP time of the frame playing at the sender now. */
static uint32_t RtpNow(int64_t local_us)
{
    int64_t elapsed = SenderUs(local_us) - SenderUs(gStartLocal);
    return RTP_BASE + (uint32_t)(elapsed * 44100 / 1000000);
}

static void Send(EndpointRef ep, uint16_t port, const uint8_t *data, size_t len)
{
    InetAddress to;
    TUnitData ud;
    OTInitInetAddress(&to, port, gSelf);
    memset(&ud, 0, sizeof(ud));
    ud.addr.len = sizeof(to);
    ud.addr.buf = (UInt8 *)&to;
    ud.udata.len = len;
    ud.udata.buf = (UInt8 *)data;
    OTSndUData(ep, &ud);
}

/* Answers timing requests at once, at notifier time, like a real sender. */
static pascal void TimingResponder(void *context, OTEventCode code, OTResult result, void *cookie)
{
    uint8_t req[64], reply[32];
    InetAddress from;
    TUnitData ud;
    OTFlags flags;
    (void)context; (void)result; (void)cookie;
    if (code != T_DATA) return;
    for (;;) {
        int64_t received;
        memset(&ud, 0, sizeof(ud));
        ud.addr.maxlen = sizeof(from);
        ud.addr.buf = (UInt8 *)&from;
        ud.udata.maxlen = sizeof(req);
        ud.udata.buf = req;
        if (OTRcvUData(gTimingResponder, &ud, &flags) != kOTNoError) break;
        received = SenderUs(NowUs());
        if (ud.udata.len < 32 || req[1] != 0xD2) continue;
        memset(reply, 0, sizeof(reply));
        reply[0] = 0x80; reply[1] = 0xD3; reply[3] = 0x07;
        memcpy(reply + 8, req + 24, 8);
        PutNtp(reply + 16, received);
        PutNtp(reply + 24, SenderUs(NowUs()));
        memset(&ud, 0, sizeof(ud));
        ud.addr.len = sizeof(from);
        ud.addr.buf = (UInt8 *)&from;
        ud.udata.len = sizeof(reply);
        ud.udata.buf = reply;
        OTSndUData(gTimingResponder, &ud);
        gTimingAnswered++;
    }
}

static EndpointRef OpenUdp(uint16_t port, OTNotifyProcPtr notifier)
{
    InetAddress addr;
    TBind req;
    OSStatus err;
    EndpointRef ep = OTOpenEndpoint(OTCreateConfiguration(kUDPName), 0, NULL, &err);
    if (err) return kOTInvalidEndpointRef;
    OTSetSynchronous(ep);
    OTInitInetAddress(&addr, port, 0);
    memset(&req, 0, sizeof(req));
    req.addr.len = sizeof(addr);
    req.addr.buf = (UInt8 *)&addr;
    if (OTBind(ep, &req, NULL) != kOTNoError) { OTCloseProvider(ep); return kOTInvalidEndpointRef; }
    if (notifier) {
        OTInstallNotifier(ep, NewOTNotifyUPP(notifier), NULL);
        OTSetAsynchronous(ep);
    }
    OTSetNonBlocking(ep);
    return ep;
}

/* A stereo test signal with structure and noise, fixed per frame index. */
static int16_t Sample(uint32_t frame, int right)
{
    uint32_t h = frame * 2654435761u + (right ? 0x9E3779B9u : 0);
    int noise = (int)((h >> 20) % 4001) - 2000;
    int tone = right ? (int)((frame * 3) % 500) * 100 - 25000 : (int)(frame % 200) * 300 - 30000;
    return (int16_t)(tone / 2 + noise);
}

/* Encodes and encrypts the loop once, as macOS would send it. */
static int PrepareAudio(void)
{
    br_aes_big_cbcenc_keys aes;
    uint32_t p, i;
    br_aes_big_cbcenc_init(&aes, kKey, 16);
    for (p = 0; p < LOOP_PACKETS; p++) {
        uint8_t iv[16];
        size_t len, whole;
        for (i = 0; i < FRAMES_PER_PACKET; i++) {
            gSource[p][2 * i] = Sample(p * FRAMES_PER_PACKET + i, 0);
            gSource[p][2 * i + 1] = Sample(p * FRAMES_PER_PACKET + i, 1);
        }
        len = test_alac_encode(gSource[p], gEncrypted[p], MAX_PACKET);
        if (!len) return 0;
        whole = len & ~(size_t)15; /* only whole blocks are encrypted, fresh IV each packet */
        memcpy(iv, kIv, 16);
        br_aes_big_cbcenc_run(&aes, iv, gEncrypted[p], whole);
        gEncryptedLen[p] = len;
    }
    return 1;
}

/* An audio packet as sent: header, then the encrypted payload. */
static size_t BuildAudio(uint8_t *packet, uint32_t index)
{
    uint32_t k = index % LOOP_PACKETS;
    uint16_t seq = (uint16_t)(FIRST_SEQ + index);
    packet[0] = 0x80; packet[1] = 0x60;
    packet[2] = (uint8_t)(seq >> 8); packet[3] = (uint8_t)seq;
    Put32(packet + 4, RTP_BASE + index * FRAMES_PER_PACKET);
    Put32(packet + 8, 0x12345678);
    memcpy(packet + 12, gEncrypted[k], gEncryptedLen[k]);
    return 12 + gEncryptedLen[k];
}

/* Answers resend requests (80 D5 00 01, first, count) on the sender's control
   port with 0xD6 retransmissions: 4 bytes, then the original packet. */
static uint32_t gResent;
static void AnswerResends(uint32_t sent)
{
    uint8_t req[64], out[4 + 12 + MAX_PACKET];
    InetAddress from;
    TUnitData ud;
    OTFlags flags;
    for (;;) {
        uint16_t first, count, i;
        memset(&ud, 0, sizeof(ud));
        ud.addr.maxlen = sizeof(from);
        ud.addr.buf = (UInt8 *)&from;
        ud.udata.maxlen = sizeof(req);
        ud.udata.buf = req;
        if (OTRcvUData(gControlOut, &ud, &flags) != kOTNoError) break;
        if (ud.udata.len < 8 || req[1] != 0xD5) continue;
        first = (uint16_t)((req[4] << 8) | req[5]);
        count = (uint16_t)((req[6] << 8) | req[7]);
        for (i = 0; i < count; i++) {
            uint32_t index = (uint16_t)(first + i - FIRST_SEQ);
            size_t len;
            if (index >= sent) continue;
            out[0] = 0x80; out[1] = 0xD6; out[2] = 0; out[3] = 0;
            len = BuildAudio(out + 4, index);
            Send(gControlOut, kReceiver.control, out, 4 + len);
            gResent++;
        }
    }
}

static int gFailures;
static void Check(int ok, const char *what)
{
    ab_log("%s %s", ok ? "PASS" : "FAIL", what);
    if (!ok) gFailures++;
}

int main(void)
{
    uint8_t ipv4[4], mac[6], packet[12 + MAX_PACKET];
    static int16_t played[FRAMES_PER_PACKET * 2];
    uint32_t play_packet = 0, compared = 0, mismatched = 0, missing = 0;
    int range_reset = 0;
#ifdef PLAYBACK_TEST
    int delay_changed = 0;
#endif
    ab_stream stream;
    ab_rtp_stats st;
    EventRecord e;
    int64_t now, next_sync, error_us;
    uint32_t audio_sent = 0, dropped = 0;
    char line[160];

    ab_log_open("out");
    if (InitOpenTransport() != noErr || !ab_netinfo(ipv4, mac)) { ab_log("FAIL no network"); ab_log_close(); return 1; }
    gSelf = ((InetHost)ipv4[0] << 24) | ((InetHost)ipv4[1] << 16) | ((InetHost)ipv4[2] << 8) | ipv4[3];

    gAudioOut = OpenUdp(kSenderAudio, NULL);
    gControlOut = OpenUdp(kSenderControl, NULL);
    gTimingResponder = OpenUdp(kSenderTiming, TimingResponder);
    if (gAudioOut == kOTInvalidEndpointRef || gControlOut == kOTInvalidEndpointRef
        || gTimingResponder == kOTInvalidEndpointRef || !ab_rtp_open(&kReceiver)) {
        ab_log("FAIL could not open UDP endpoints");
        ab_log_close();
        return 1;
    }

    if (!PrepareAudio()) { ab_log("FAIL could not encode the test signal"); ab_log_close(); return 1; }
    ab_log("Encoded and encrypted %d packets of test audio", LOOP_PACKETS);

    memset(&stream, 0, sizeof(stream));
    stream.announced = 1;
    stream.codec = AB_CODEC_ALAC;
    {
        static const uint32_t kMacFmtp[12] = { 96, 352, 0, 16, 40, 10, 14, 2, 255, 0, 0, 44100 };
        memcpy(stream.fmtp, kMacFmtp, sizeof(kMacFmtp));
    }
    stream.encrypted = 1;
    memcpy(stream.aes_key, kKey, 16);
    memcpy(stream.aes_iv, kIv, 16);
    stream.min_latency = 11025;
    stream.max_latency = 88200;
    stream.airplay_version = 1005;
    gStartLocal = NowUs();
    ab_rtp_start(ipv4, kSenderControl, kSenderTiming, &stream);
#ifdef PLAYBACK_TEST
    /* Play the ring through the Sound Manager, channel muted: the G4 makes no sound. */
    if (!ab_playback_start()) { ab_log("FAIL could not start playback"); ab_log_close(); return 1; }
    ab_playback_set_channel_volume(0);
#endif

    next_sync = gStartLocal;
    for (;;) {
        now = NowUs();
        if (now - gStartLocal >= RUN_SECONDS * 1000000LL) break;
#ifdef STALL_TEST
        /* From 35 s to 45 s the receiver's event loop stalls, as when a menu is
           held: no events, no receiver work at task time. The sender carries on. */
        if (now - gStartLocal < 35000000 || now - gStartLocal >= 45000000)
#endif
        {
            WaitNextEvent(everyEvent, &e, 0, NULL);
            ab_rtp_idle();
        }
        if (now >= next_sync) {
            uint8_t sync[20];
            uint32_t rtp = RtpNow(now);
            sync[0] = 0x80; sync[1] = 0xD4; sync[2] = 0; sync[3] = 4;
            Put32(sync + 4, rtp - 77175);
            PutNtp(sync + 8, SenderUs(now));
            Put32(sync + 16, rtp);
            Send(gControlOut, kReceiver.control, sync, sizeof(sync));
            next_sync += 1000000;
        }
        /* Audio-shaped packets at the real rate, caught up each pass. */
        while ((int64_t)audio_sent * FRAMES_PER_PACKET * 1000000 / 44100 < now - gStartLocal) {
            size_t len = BuildAudio(packet, audio_sent);
            if (DROP_EVERY && audio_sent % DROP_EVERY == 7) dropped++;
            else Send(gAudioOut, kReceiver.audio, packet, len);
            audio_sent++;
        }
        if (DROP_EVERY) AnswerResends(audio_sent);
#ifdef PLAYBACK_TEST
        if (!range_reset && now - gStartLocal >= 20000000) { ab_playback_reset_range(); range_reset = 1; }
        /* Preferences' OK mid-song: 100 ms more output delay must move
           playback 100 ms ahead at once, without a resync or a lateness spike. */
        if (!delay_changed && now - gStartLocal >= 50000000) {
            ab_playback_set_output_delay((AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS + DELAY_CHANGE_MS) * 1000L);
            delay_changed = 1;
        }
#else
        /* Play the ring about a second behind the newest packet and compare. */
        while (play_packet + LOOP_PACKETS < audio_sent) {
            uint32_t real = ab_rtp_read(RTP_BASE + play_packet * FRAMES_PER_PACKET, FRAMES_PER_PACKET, played);
            if (real != FRAMES_PER_PACKET) missing++;
            else if (memcmp(played, gSource[play_packet % LOOP_PACKETS], sizeof(played)) != 0) mismatched++;
            else compared++;
            play_packet++;
        }
#endif
    }

    now = NowUs();
    ab_rtp_get_stats(&st);
    error_us = ab_rtp_local_to_remote(now) - SenderUs(now);

    snprintf(line, sizeof(line), "timing replies: %lu (answered %lu)", (unsigned long)st.timing_replies, (unsigned long)gTimingAnswered);
    Check(st.timing_replies >= 15, line);
    snprintf(line, sizeof(line), "clock valid with %d samples", st.clock_samples);
    Check(st.clock_valid, line);
    snprintf(line, sizeof(line), "clock error now: %ld us (want within 1000)", (long)error_us);
    Check(error_us > -1000 && error_us < 1000, line);
    snprintf(line, sizeof(line), "drift: %ld ppb (sender runs at %d ppm, so want %d +- 20000)", (long)st.drift_ppb, DRIFT_PPM, DRIFT_PPM * 1000);
    Check(st.drift_ppb > DRIFT_PPM * 1000 - 20000 && st.drift_ppb < DRIFT_PPM * 1000 + 20000, line);
    snprintf(line, sizeof(line), "sync packets applied: %lu, latency %lu frames (want 88200)", (unsigned long)st.syncs, (unsigned long)st.latency);
    Check(st.syncs >= 50 && st.latency == 88200, line);
    snprintf(line, sizeof(line), "audio packets: %lu of %lu sent (%lu lost on purpose), %lu gaps, %lu other",
        (unsigned long)st.audio_packets, (unsigned long)audio_sent, (unsigned long)dropped,
        (unsigned long)st.audio_gaps, (unsigned long)st.audio_other);
    Check(st.audio_packets + dropped + 2 >= audio_sent && st.audio_gaps <= dropped && st.audio_other == 0, line);
    if (DROP_EVERY) {
        snprintf(line, sizeof(line), "resends: %lu requests, %lu packets resent, %lu retransmissions received, %lu given up",
            (unsigned long)st.resend_requests, (unsigned long)gResent, (unsigned long)st.retransmits,
            (unsigned long)st.resend_given_up);
        Check(st.retransmits + 2 >= dropped && st.resend_given_up == 0, line);
    }

    snprintf(line, sizeof(line), "decoded %lu packets, %lu errors, %lu refused by the ring",
        (unsigned long)st.decoded, (unsigned long)st.decode_errors, (unsigned long)st.refused);
    Check(st.decode_errors == 0 && st.refused == 0 && st.decoded + 2 >= audio_sent, line);
#ifdef PLAYBACK_TEST
    {
        ab_playback_stats ps;
        ab_playback_get_stats(&ps);
        snprintf(line, sizeof(line), "playback: %lu buffers, %lu waiting for a schedule, queue error %ld",
            (unsigned long)ps.buffers, (unsigned long)ps.waiting_buffers, (long)ps.queue_error);
        Check(ps.buffers > (RUN_SECONDS - 1) * 43 && ps.queue_error == 0, line);
        snprintf(line, sizeof(line), "silence while playing: %lu frames (want under 2.5 s, the 2 s latency's start-up)",
            (unsigned long)ps.silent_frames);
        Check(ps.silent_frames < 110250, line);
        /* Raw lateness is measured when the callback runs, so a late callback
           reads as late audio even though the queued buffers played on time;
           the drift module acts on the smoothed (centred) error instead. */
        snprintf(line, sizeof(line), "smoothed lateness after 20 s: %ld..%ld us (want within +-3000)",
            (long)ps.centred_min_us, (long)ps.centred_max_us);
        Check(ps.centred_min_us > -3000 && ps.centred_max_us < 3000, line);
        snprintf(line, sizeof(line), "raw lateness after 20 s: %ld..%ld us, last %ld; %lu buffers beyond 3 ms (want under 0.1%%)",
            (long)ps.lateness_min_us, (long)ps.lateness_max_us, (long)ps.last_lateness_us, (unsigned long)ps.spikes);
        Check(ps.spikes * 1000 < ps.buffers, line);
        snprintf(line, sizeof(line), "output delay +%d ms at 50 s: playback jumped %ld frames (want %d +- 200)",
            DELAY_CHANGE_MS, (long)ps.restart_jump_frames, DELAY_CHANGE_MS * 441 / 10);
        Check(delay_changed && ps.restart_jump_frames > DELAY_CHANGE_MS * 441 / 10 - 200
            && ps.restart_jump_frames < DELAY_CHANGE_MS * 441 / 10 + 200, line);
        snprintf(line, sizeof(line), "drift: %lu frames dropped, %lu repeated, %lu resyncs",
            (unsigned long)ps.dropped_frames, (unsigned long)ps.repeated_frames, (unsigned long)ps.resyncs);
        Check(ps.resyncs == 0 && ps.dropped_frames + ps.repeated_frames < 1000UL * RUN_SECONDS / 60, line);
        ab_playback_stop();
    }
#else
    snprintf(line, sizeof(line), "played back %lu packets bit-exact, %lu mismatched, %lu missing",
        (unsigned long)compared, (unsigned long)mismatched, (unsigned long)missing);
    Check(compared >= (RUN_SECONDS - 2) * 125 && mismatched == 0 && missing == 0, line);
#endif
    snprintf(line, sizeof(line), "decode time per packet: %lu us average, %lu us worst (packets every 7982 us)",
        (unsigned long)st.decode_us_average, (unsigned long)st.decode_us_max);
    Check(st.decode_us_max < 4000, line);

    ab_rtp_stop();
    ab_rtp_close();
    OTCloseProvider(gAudioOut);
    OTCloseProvider(gControlOut);
    OTCloseProvider(gTimingResponder);
    CloseOpenTransport();
    ab_log("%s: %d failure%s", gFailures ? "FAILED" : "PASSED", gFailures, gFailures == 1 ? "" : "s");
    ab_log_close();
    return 0;
}
