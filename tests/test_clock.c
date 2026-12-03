#include "clock.h"
#include "check.h"

/* A simulated sender: its clock reads local * (1 + drift) + offset, in
   microseconds since 1900, the way NTP time counts. */
typedef struct {
    double offset_us;
    double drift; /* e.g. 200e-6 for +200 ppm */
} Sender;

static double SenderTime(const Sender *s, double local_us)
{
    return local_us * (1.0 + s->drift) + s->offset_us;
}

static uint64_t ToNtp(double us)
{
    double seconds = (double)(uint64_t)(us / 1e6);
    double fraction = (us - seconds * 1e6) / 1e6;
    return ((uint64_t)seconds << 32) | (uint64_t)(fraction * 4294967296.0);
}

/* One exchange: the request takes `out_us` to arrive, the sender takes
   `processing_us` to reply, and the reply takes `back_us` to come back. */
static int Exchange(ab_clock *clock, const Sender *s, double sent_local,
    double out_us, double processing_us, double back_us)
{
    double remote_received = SenderTime(s, sent_local + out_us);
    double remote_sent = SenderTime(s, sent_local + out_us + processing_us);
    double received_local = sent_local + out_us + processing_us + back_us;
    return ab_clock_add_exchange(clock, (int64_t)sent_local, (int64_t)received_local,
        ToNtp(remote_received), ToNtp(remote_sent));
}

static long long ErrorUs(const ab_clock *clock, const Sender *s, double local_us)
{
    double truth = SenderTime(s, local_us);
    return (long long)ab_clock_local_to_remote(&clock->estimate, (int64_t)local_us) - (long long)(truth + 0.5);
}

static unsigned gSeed = 12345;
static double Jitter(double max_us)
{
    gSeed = gSeed * 1103515245u + 12345u;
    return (double)((gSeed >> 8) % 1000) / 1000.0 * max_us;
}

/* Sync packets carry NTP 32.32 times; one wrong shift misplaces every deadline. */
static void converts_ntp_fixed_point_to_microseconds(void)
{
    CHECK_EQ_INT(ab_ntp_to_us(0x0000000100000000ull), 1000000);
    CHECK_EQ_INT(ab_ntp_to_us(0x0000000080000000ull), 500000);
    CHECK_EQ_INT(ab_ntp_to_us(0x0000000A40000000ull), 10250000);
    /* A real 2026 timestamp (about 3.97e9 s since 1900) must not overflow. */
    CHECK_EQ_INT(ab_ntp_to_us(0xED00000000000000ull), 3976200192LL * 1000000LL);
}

/* With symmetric delays the offset is exact, whatever the round trip and
   however long the sender takes to answer. */
static void recovers_the_offset_from_a_symmetric_exchange(void)
{
    Sender s = { 3.9e15, 0 };
    ab_clock clock;
    ab_clock_init(&clock);
    CHECK_EQ_INT(Exchange(&clock, &s, 1e6, 5000, 1000, 5000), 1);
    CHECK(clock.estimate.valid);
    CHECK(ErrorUs(&clock, &s, 1e6 + 11000) >= -1 && ErrorUs(&clock, &s, 1e6 + 11000) <= 1);
}

/* A congested exchange (one direction slow) skews its offset; the model must
   keep using the cleaner sample rather than the latest one. */
static void prefers_the_least_delayed_sample(void)
{
    Sender s = { 3.9e15, 0 };
    ab_clock clock;
    ab_clock_init(&clock);
    Exchange(&clock, &s, 1e6, 1000, 500, 1000);        /* clean: 2 ms */
    Exchange(&clock, &s, 4e6, 1000, 500, 40000);       /* reply held up by 39 ms */
    CHECK(ErrorUs(&clock, &s, 4.1e6) >= -1 && ErrorUs(&clock, &s, 4.1e6) <= 1);
}

/* shairport-sync drops exchanges of 200 ms or more: they say little about the offset. */
static void discards_very_slow_exchanges(void)
{
    Sender s = { 3.9e15, 0 };
    ab_clock clock;
    ab_clock_init(&clock);
    CHECK_EQ_INT(Exchange(&clock, &s, 1e6, 100000, 0, 100000), 0);
    CHECK(!clock.estimate.valid);
    CHECK_EQ_INT(Exchange(&clock, &s, 2e6, 99000, 0, 99000), 1);
}

/* The two crystals drift apart. Without correction, 200 ppm becomes 12 ms a
   minute, far beyond the 2 ms playback tolerance. After two minutes of
   exchanges every 3 s with up to 4 ms of jitter, the prediction 3 s ahead
   must stay well inside it. */
static void tracks_drift_between_the_clocks(void)
{
    double drifts[] = { 200e-6, -200e-6, 50e-6 };
    int d;
    for (d = 0; d < 3; d++) {
        Sender s = { 3.9e15, drifts[d] };
        ab_clock clock;
        double t;
        long long err;
        ab_clock_init(&clock);
        for (t = 1e6; t < 121e6; t += 3e6)
            Exchange(&clock, &s, t, 500 + Jitter(2000), 200, 500 + Jitter(2000));
        CHECK(clock.estimate.drift_ppb > (int32_t)(drifts[d] * 1e9) - 20000 && clock.estimate.drift_ppb < (int32_t)(drifts[d] * 1e9) + 20000);
        err = ErrorUs(&clock, &s, 124e6);
        CHECK(err > -500 && err < 500);
    }
}

/* Deadlines arrive as sender times and are played on the local clock: the
   two conversions must undo each other to the microsecond. */
static void converts_both_ways_consistently(void)
{
    Sender s = { 3.9e15, 150e-6 };
    ab_clock clock;
    double t;
    int64_t local = 90000000, remote;
    ab_clock_init(&clock);
    for (t = 1e6; t < 61e6; t += 3e6) Exchange(&clock, &s, t, 1000, 200, 1000);
    remote = ab_clock_local_to_remote(&clock.estimate, local);
    CHECK(ab_clock_remote_to_local(&clock.estimate, remote) - local >= -1);
    CHECK(ab_clock_remote_to_local(&clock.estimate, remote) - local <= 1);
}

/* The request must be what senders expect from shairport-sync: 80 D2 00 07
   and zeros. A reply's two NTP times are what the clock model is fed. */
static void builds_requests_and_reads_replies(void)
{
    static const uint8_t kExpected[AB_TIMING_PACKET_BYTES] = { 0x80, 0xD2, 0x00, 0x07 };
    uint8_t pkt[AB_TIMING_PACKET_BYTES];
    uint64_t received = 0, sent = 0;
    int i;

    memset(pkt, 0xAA, sizeof(pkt));
    ab_timing_request(pkt);
    CHECK_EQ_MEM(pkt, kExpected, AB_TIMING_PACKET_BYTES);

    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0x80; pkt[1] = 0xD3; pkt[3] = 0x07;
    for (i = 0; i < 8; i++) { pkt[16 + i] = (uint8_t)(0x11 * (i + 1)); pkt[24 + i] = (uint8_t)(0x10 + i); }
    CHECK_EQ_INT(ab_timing_reply(pkt, sizeof(pkt), &received, &sent), 1);
    CHECK(received == 0x1122334455667788ull);
    CHECK(sent == 0x1011121314151617ull);

    /* Anything else on the timing port is not a reply. */
    pkt[1] = 0xD2;
    CHECK_EQ_INT(ab_timing_reply(pkt, sizeof(pkt), &received, &sent), 0);
    pkt[1] = 0xD3;
    CHECK_EQ_INT(ab_timing_reply(pkt, 31, &received, &sent), 0);
}

int main(void)
{
    RUN(converts_ntp_fixed_point_to_microseconds);
    RUN(recovers_the_offset_from_a_symmetric_exchange);
    RUN(prefers_the_least_delayed_sample);
    RUN(discards_very_slow_exchanges);
    RUN(tracks_drift_between_the_clocks);
    RUN(converts_both_ways_consistently);
    RUN(builds_requests_and_reads_replies);
    return check_failures;
}
