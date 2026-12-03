#include "timeline.h"
#include "drift.h"
#include "check.h"

static void Put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* A sync packet: header 0x80 0xD4, flags, RTP less latency, NTP time, RTP now. */
static void Sync(uint8_t pkt[20], uint16_t flags, uint32_t rtp_less_latency, uint64_t ntp, uint32_t rtp_now)
{
    pkt[0] = 0x80; pkt[1] = 0xD4;
    pkt[2] = (uint8_t)(flags >> 8); pkt[3] = (uint8_t)flags;
    Put32(pkt + 4, rtp_less_latency);
    Put32(pkt + 8, (uint32_t)(ntp >> 32));
    Put32(pkt + 12, (uint32_t)ntp);
    Put32(pkt + 16, rtp_now);
}

/* The fixed 11025-frame offset depends on the sender's version, so the
   User-Agent must be read exactly; macOS 27 sends "AirPlay/1005.13.5". */
static void reads_the_airplay_version(void)
{
    CHECK_EQ_INT(ab_airplay_version("AirPlay/1005.13.5", 17), 1005);
    CHECK_EQ_INT(ab_airplay_version("AirPlay/353", 11), 353);
    CHECK_EQ_INT(ab_airplay_version("iTunes/12.8", 11), 0);
    CHECK_EQ_INT(ab_airplay_version("AirPlay/", 8), 0);
}

/* Reproduces the logged session: macOS's sync packets implied 77175 frames,
   and with the fixed offset shairport-sync used 88200 (exactly 2 s). Frames
   are then due 2 s after the sender played them. */
static void computes_macos_latency_and_deadlines(void)
{
    ab_timeline tl = { 0 };
    uint8_t pkt[20];
    uint64_t ntp = 0xED00000080000000ull; /* some second, plus 0.5 s */
    int64_t sync_us = 3976200192LL * 1000000LL + 500000;

    Sync(pkt, 4, 1150860632u - 77175u + 88200u, ntp, 1150860632u + 88200u);
    CHECK_EQ_INT(ab_timeline_apply_sync(&tl, pkt, 20, 11025, 88200, 1005), 1);
    CHECK_EQ_INT(tl.latency, 88200);
    CHECK_EQ_INT(tl.anchor_rtp, 1150860632u);
    CHECK_EQ_INT(ab_timeline_deadline_remote_us(&tl, 1150860632u), sync_us);
    CHECK_EQ_INT(ab_timeline_deadline_remote_us(&tl, 1150860632u + 44100u), sync_us + 1000000);
    CHECK_EQ_INT(ab_timeline_deadline_remote_us(&tl, 1150860632u + 352u), sync_us + 352LL * 1000000 / 44100);
}

/* The offset applies for iTunes-style flags (7) and for versions up to 353 or
   from 371; versions in between get none. */
static void applies_the_fixed_offset_only_to_the_right_senders(void)
{
    ab_timeline tl = { 0 };
    uint8_t pkt[20];
    Sync(pkt, 4, 1000, 0, 1000 + 44100);
    ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 360);
    CHECK_EQ_INT(tl.latency, 44100);
    ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 353);
    CHECK_EQ_INT(tl.latency, 44100 + 11025);
    Sync(pkt, 7, 1000, 0, 1000 + 44100);
    ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 0);
    CHECK_EQ_INT(tl.latency, 44100 + 11025);
}

/* The sender's ANNOUNCE bounds win over what the sync packets imply. */
static void clamps_latency_to_the_announce_bounds(void)
{
    ab_timeline tl = { 0 };
    uint8_t pkt[20];
    Sync(pkt, 4, 5000, 0, 5000);
    ab_timeline_apply_sync(&tl, pkt, 20, 22050, 88200, 1005);
    CHECK_EQ_INT(tl.latency, 22050);
    Sync(pkt, 4, 0, 0, 120000);
    ab_timeline_apply_sync(&tl, pkt, 20, 11025, 88200, 1005);
    CHECK_EQ_INT(tl.latency, 88200);
}

/* Only sync packets count, and a latency the 4-second ring cannot hold is
   ignored rather than allowed to overrun it. */
static void ignores_other_packets_and_impossible_latencies(void)
{
    ab_timeline tl = { 0 };
    uint8_t pkt[20];
    Sync(pkt, 4, 0, 0, 44100);
    pkt[1] = 0xD3; /* a timing reply */
    CHECK_EQ_INT(ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 1005), 0);
    pkt[1] = 0xD4;
    CHECK_EQ_INT(ab_timeline_apply_sync(&tl, pkt, 19, 0, 0, 1005), 0);
    CHECK_EQ_INT(ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 1005), 1);
    CHECK_EQ_INT(tl.latency, 44100 + 11025);
    Sync(pkt, 4, 0, 0, 10 * 44100);
    ab_timeline_apply_sync(&tl, pkt, 20, 0, 0, 1005);
    CHECK_EQ_INT(tl.latency, 44100 + 11025);
}

/* RTP timestamps wrap every 27 hours at 44.1 kHz; a frame just past the wrap
   is due just after one just before it. */
static void handles_rtp_wraparound(void)
{
    ab_timeline tl = { 1, 88200, 0xFFFFFF00u, 1000000 };
    CHECK_EQ_INT(ab_timeline_deadline_remote_us(&tl, 0x00000100u), 1000000 + 512LL * 1000000 / 44100);
    CHECK_EQ_INT(ab_timeline_deadline_remote_us(&tl, 0xFFFFFE00u), 1000000 - 256LL * 1000000 / 44100);
}

/* Playback asks two questions: which frame is due at a moment, and how late
   a frame will be if heard at a moment. With the sender's clock offset and
   running 200 ppm fast, the answers must agree with each other and with the
   deadlines, so a frame chosen for a moment is never early or late. */
static void schedules_frames_against_the_senders_clock(void)
{
    ab_clock_estimate clock = { 1, 5000000, 3976200192LL * 1000000LL, 200000 };
    ab_timeline tl = { 1, 88200, 1150860632u, 3976200192LL * 1000000LL + 7000000 };
    int64_t t;
    int ok = 1;

    for (t = 5000000; t < 5000000 + 600 * 1000000LL; t += 37 * 1000000LL) {
        uint32_t rtp = ab_timeline_rtp_at_local(&tl, &clock, t);
        int32_t late = ab_timeline_lateness_us(&tl, &clock, rtp, t);
        /* Picking a whole frame rounds down: at most one frame (22.7 us) early. */
        if (late < -1 || late > 23) ok = 0;
        if (ab_timeline_lateness_us(&tl, &clock, rtp, t + 1000) - late < 999
            || ab_timeline_lateness_us(&tl, &clock, rtp, t + 1000) - late > 1001) ok = 0;
    }
    CHECK(ok);
    /* The anchor frame is due at sender time offset + 7 s: local t with
       t + 200e-6 * (t - 5 s) = 7 s, that is t = 6,999,600.08 us. */
    CHECK_EQ_INT(ab_timeline_rtp_at_local(&tl, &clock, 6999601), 1150860632u);
    CHECK_EQ_INT(ab_timeline_rtp_at_local(&tl, &clock, 6999599), 1150860631u);
}

static ab_drift_action Feed(ab_drift *d, int count, int32_t error_us)
{
    ab_drift_action a = AB_DRIFT_NONE;
    int i;
    for (i = 0; i < count; i++) a = ab_drift_update(d, error_us, 352);
    return a;
}

/* Right after a start or flush the estimate is still settling; correcting
   then would add audible glitches for nothing. */
static void waits_to_settle_before_correcting(void)
{
    ab_drift d;
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 29, 3000), AB_DRIFT_NONE); /* 29 x 352 = 10208 < 10240 frames */
    CHECK_EQ_INT(Feed(&d, 1, 3000), AB_DRIFT_DROP_FRAME);
}

/* Beyond ±2 ms one frame per packet is dropped or added; within it, nothing. */
static void corrects_by_one_frame_beyond_two_milliseconds(void)
{
    ab_drift d;
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 40, 1000), AB_DRIFT_NONE);
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 40, 2500), AB_DRIFT_DROP_FRAME);
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 40, -2500), AB_DRIFT_INSERT_FRAME);
}

/* One late callback must not trigger a correction: the centred error ignores
   the single highest and lowest values. */
static void ignores_a_single_outlier(void)
{
    ab_drift d;
    ab_drift_init(&d);
    Feed(&d, 39, 0);
    CHECK_EQ_INT(Feed(&d, 1, 100000), AB_DRIFT_NONE);
    CHECK_EQ_INT(d.centred_us, 0); /* the smoothed error ignores it too */
}

/* Large errors resynchronise only when the whole history agrees on the side;
   one sample on the other side of zero holds it back. */
static void resyncs_only_on_consistent_large_errors(void)
{
    ab_drift d;
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 40, 60000), AB_DRIFT_SKIP_AHEAD);
    ab_drift_init(&d);
    CHECK_EQ_INT(Feed(&d, 40, -60000), AB_DRIFT_WAIT);
    ab_drift_init(&d);
    Feed(&d, 1, -1000);
    CHECK_EQ_INT(Feed(&d, 39, 60000), AB_DRIFT_DROP_FRAME);
}

/* Two hours at 200 ppm, 352-frame packets: the error grows 1.6 us per packet
   and one frame is 22.7 us. Single-frame corrections must hold the error just
   at the tolerance (the 40-packet smoothing lets it overshoot by about 30 us),
   never resync, and drop as many frames as the drift requires. */
static void keeps_up_with_200_ppm_for_two_hours(void)
{
    ab_drift d;
    double error_us = 0, worst = 0;
    const double per_packet_us = 352.0 / 44100.0 * 1e6 * 200e-6;
    const double frame_us = 1e6 / 44100.0;
    long packets = 2L * 3600 * 44100 / 352, p, drops = 0;
    double expected_drops = (double)packets * per_packet_us / frame_us;
    ab_drift_init(&d);
    for (p = 0; p < packets; p++) {
        ab_drift_action a;
        error_us += per_packet_us;
        a = ab_drift_update(&d, (int32_t)error_us, 352);
        if (a == AB_DRIFT_DROP_FRAME) { error_us -= frame_us; drops++; }
        else if (a == AB_DRIFT_INSERT_FRAME) error_us += frame_us;
        else if (a != AB_DRIFT_NONE) break;
        if (error_us > worst || -error_us > worst) worst = error_us > 0 ? error_us : -error_us;
    }
    CHECK_EQ_INT(p, packets);
    CHECK(worst < AB_DRIFT_TOLERANCE_US + 100);
    CHECK(drops > expected_drops * 0.99 && drops < expected_drops * 1.01);
}

int main(void)
{
    RUN(reads_the_airplay_version);
    RUN(computes_macos_latency_and_deadlines);
    RUN(applies_the_fixed_offset_only_to_the_right_senders);
    RUN(clamps_latency_to_the_announce_bounds);
    RUN(ignores_other_packets_and_impossible_latencies);
    RUN(handles_rtp_wraparound);
    RUN(schedules_frames_against_the_senders_clock);
    RUN(waits_to_settle_before_correcting);
    RUN(corrects_by_one_frame_beyond_two_milliseconds);
    RUN(ignores_a_single_outlier);
    RUN(resyncs_only_on_consistent_large_errors);
    RUN(keeps_up_with_200_ppm_for_two_hours);
    return check_failures;
}
