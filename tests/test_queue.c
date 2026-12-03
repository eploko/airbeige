#include "queue.h"
#include "check.h"

/* Packets come out in the order they went in, each with the arrival time the
   producer recorded: timing replies are useless without it. */
static void delivers_packets_in_order_with_their_arrival_times(void)
{
    ab_packet_queue q;
    const ab_queued_packet *p;
    uint8_t a[3] = { 1, 2, 3 }, b[1] = { 9 };

    ab_queue_init(&q);
    CHECK(ab_queue_peek(&q) == NULL);
    CHECK_EQ_INT(ab_queue_push(&q, a, sizeof(a), 1000), 1);
    CHECK_EQ_INT(ab_queue_push(&q, b, sizeof(b), 2000), 1);
    p = ab_queue_peek(&q);
    CHECK(p != NULL && p->len == 3 && p->local_us == 1000 && memcmp(p->data, a, 3) == 0);
    ab_queue_pop(&q);
    p = ab_queue_peek(&q);
    CHECK(p != NULL && p->len == 1 && p->local_us == 2000 && p->data[0] == 9);
    ab_queue_pop(&q);
    CHECK(ab_queue_peek(&q) == NULL);
    ab_queue_pop(&q); /* popping an empty queue changes nothing */
    CHECK(ab_queue_peek(&q) == NULL);
}

/* A notifier cannot wait for the event loop: when the queue is full, or a
   packet is too big for a slot, it is dropped and counted, never overwritten. */
static void drops_and_counts_what_does_not_fit(void)
{
    ab_packet_queue q;
    uint8_t big[AB_QUEUE_BYTES + 1] = { 0 };
    uint8_t byte;
    int i;

    ab_queue_init(&q);
    for (i = 0; i < AB_QUEUE_SLOTS; i++) {
        byte = (uint8_t)i;
        CHECK_EQ_INT(ab_queue_push(&q, &byte, 1, i), 1);
    }
    byte = 99;
    CHECK_EQ_INT(ab_queue_push(&q, &byte, 1, 99), 0);
    CHECK_EQ_INT(ab_queue_push(&q, big, sizeof(big), 0), 0);
    CHECK_EQ_INT(q.dropped, 2);
    CHECK(ab_queue_peek(&q)->data[0] == 0); /* the oldest survives */
}

/* The indices run on past the slot count: wrapping must keep working. */
static void keeps_working_across_many_wraps(void)
{
    ab_packet_queue q;
    uint32_t i;
    int ok = 1;
    ab_queue_init(&q);
    for (i = 0; i < 1000; i++) {
        uint8_t v = (uint8_t)i;
        const ab_queued_packet *p;
        ab_queue_push(&q, &v, 1, (int64_t)i);
        p = ab_queue_peek(&q);
        if (!p || p->data[0] != v || p->local_us != (int64_t)i) ok = 0;
        ab_queue_pop(&q);
    }
    CHECK(ok);
    CHECK_EQ_INT(q.dropped, 0);
}

int main(void)
{
    RUN(delivers_packets_in_order_with_their_arrival_times);
    RUN(drops_and_counts_what_does_not_fit);
    RUN(keeps_working_across_many_wraps);
    return check_failures;
}
