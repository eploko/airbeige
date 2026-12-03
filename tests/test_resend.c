#include "resend.h"
#include "check.h"

typedef struct { int runs; uint16_t first[8], count[8]; } Requests;

static void Collect(uint16_t first, uint16_t count, void *context)
{
    Requests *q = (Requests *)context;
    if (q->runs < 8) { q->first[q->runs] = first; q->count[q->runs] = count; }
    q->runs++;
}

static Requests Poll(ab_resend *r, int64_t now)
{
    Requests q;
    memset(&q, 0, sizeof(q));
    ab_resend_poll(r, now, Collect, &q);
    return q;
}

static void Seen(ab_resend *r, uint16_t from, uint16_t to)
{
    uint16_t s;
    for (s = from; s != (uint16_t)(to + 1); s++) ab_resend_seen(r, s);
}

/* A lost packet is asked for once it has been missing 100 ms, not before:
   it may only be late. The request names exactly the lost packet. */
static void asks_for_a_lost_packet_after_100_ms(void)
{
    ab_resend r;
    Requests q;
    ab_resend_init(&r);
    Seen(&r, 100, 104);
    Seen(&r, 106, 110); /* 105 lost */
    q = Poll(&r, 1000000);
    CHECK_EQ_INT(q.runs, 0);
    q = Poll(&r, 1050000);
    CHECK_EQ_INT(q.runs, 0);
    q = Poll(&r, 1100001);
    CHECK_EQ_INT(q.runs, 1);
    CHECK_EQ_INT(q.first[0], 105);
    CHECK_EQ_INT(q.count[0], 1);
}

/* Consecutive losses go out as one request (first, count), as senders expect. */
static void asks_for_runs_in_one_request(void)
{
    ab_resend r;
    Requests q;
    ab_resend_init(&r);
    Seen(&r, 200, 201);
    Seen(&r, 206, 207); /* 202..205 lost */
    Seen(&r, 209, 210); /* 208 lost */
    Poll(&r, 1000000);
    q = Poll(&r, 1200000);
    CHECK_EQ_INT(q.runs, 2);
    CHECK_EQ_INT(q.first[0], 202);
    CHECK_EQ_INT(q.count[0], 4);
    CHECK_EQ_INT(q.first[1], 208);
    CHECK_EQ_INT(q.count[1], 1);
}

/* A packet that arrives (late or resent) is never asked for again. */
static void stops_asking_once_it_arrives(void)
{
    ab_resend r;
    Requests q;
    ab_resend_init(&r);
    Seen(&r, 300, 301);
    Seen(&r, 303, 304);
    Poll(&r, 1000000);
    CHECK_EQ_INT(Poll(&r, 1100001).runs, 1);
    ab_resend_seen(&r, 302);
    q = Poll(&r, 1400000);
    CHECK_EQ_INT(q.runs, 0);
}

/* Unanswered requests repeat every 250 ms, three times at most, and stop
   after a second: by then the audio is too close to playing. */
static void repeats_then_gives_up(void)
{
    ab_resend r;
    int64_t t;
    int total = 0;
    ab_resend_init(&r);
    Seen(&r, 400, 401);
    Seen(&r, 403, 404);
    Poll(&r, 1000000);
    for (t = 1000000; t <= 3000000; t += 10000) total += Poll(&r, t).runs;
    CHECK_EQ_INT(total, 3);
    CHECK_EQ_INT(r.given_up, 1);
}

/* Nothing before the stream's first packet is missing, or the receiver would
   ask for 255 packets that never existed. */
static void does_not_ask_for_packets_before_the_first(void)
{
    ab_resend r;
    ab_resend_init(&r);
    Seen(&r, 5000, 5010);
    Poll(&r, 1000000);
    CHECK_EQ_INT(Poll(&r, 1500000).runs, 0);
}

/* Sequence numbers wrap at 65536; a loss across the wrap is still found. */
static void handles_sequence_wraparound(void)
{
    ab_resend r;
    Requests q;
    ab_resend_init(&r);
    Seen(&r, 65530, 65535);
    Seen(&r, 1, 5); /* 0 lost */
    Poll(&r, 1000000);
    q = Poll(&r, 1200000);
    CHECK_EQ_INT(q.runs, 1);
    CHECK_EQ_INT(q.first[0], 0);
    CHECK_EQ_INT(q.count[0], 1);
}

/* The request is shairport-sync's 8 bytes: 80 D5 00 01, first, count. */
static void builds_the_request_packet(void)
{
    static const uint8_t kExpected[8] = { 0x80, 0xD5, 0x00, 0x01, 0x12, 0x34, 0x00, 0x03 };
    uint8_t pkt[8];
    ab_resend_request_packet(0x1234, 3, pkt);
    CHECK_EQ_MEM(pkt, kExpected, 8);
}

int main(void)
{
    RUN(asks_for_a_lost_packet_after_100_ms);
    RUN(asks_for_runs_in_one_request);
    RUN(stops_asking_once_it_arrives);
    RUN(repeats_then_gives_up);
    RUN(does_not_ask_for_packets_before_the_first);
    RUN(handles_sequence_wraparound);
    RUN(builds_the_request_packet);
    return check_failures;
}
