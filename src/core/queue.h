#ifndef AIRBEIGE_QUEUE_H
#define AIRBEIGE_QUEUE_H

#include <stddef.h>
#include <stdint.h>

/* A fixed-size packet queue from interrupt time to task time: one producer
   (an Open Transport notifier) and one consumer (the event loop). Pushing only
   copies bytes, so it is safe in a notifier. Each packet keeps the local time
   it arrived, taken by the producer. */

#define AB_QUEUE_SLOTS 16
#define AB_QUEUE_BYTES 128 /* control and timing packets are at most 32 bytes; mDNS messages are cut at 128 */

/* Stops the compiler moving memory accesses across this point. The G4 has one
   CPU and runs interrupt code in program order, so this is all that is needed
   between filling a slot and publishing it. */
#define AB_COMPILER_BARRIER() __asm__ __volatile__("" ::: "memory")

typedef struct {
    uint8_t data[AB_QUEUE_BYTES];
    uint16_t len;
    int64_t local_us;
} ab_queued_packet;

typedef struct {
    ab_queued_packet slots[AB_QUEUE_SLOTS];
    volatile uint32_t written;
    volatile uint32_t read;
    volatile uint32_t dropped; /* full queue or oversized packet */
} ab_packet_queue;

void ab_queue_init(ab_packet_queue *q);

/* Producer. Returns 1 if queued, 0 if dropped. */
int ab_queue_push(ab_packet_queue *q, const uint8_t *data, size_t len, int64_t local_us);

/* Consumer: the oldest packet, or NULL if empty; then pop it when done. */
const ab_queued_packet *ab_queue_peek(const ab_packet_queue *q);
void ab_queue_pop(ab_packet_queue *q);

#endif
