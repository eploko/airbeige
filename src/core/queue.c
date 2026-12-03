#include "queue.h"

#include <string.h>

void ab_queue_init(ab_packet_queue *q)
{
    memset(q, 0, sizeof(*q));
}

int ab_queue_push(ab_packet_queue *q, const uint8_t *data, size_t len, int64_t local_us)
{
    ab_queued_packet *slot;

    if (len > AB_QUEUE_BYTES || q->written - q->read >= AB_QUEUE_SLOTS) {
        q->dropped++;
        return 0;
    }
    slot = &q->slots[q->written % AB_QUEUE_SLOTS];
    memcpy(slot->data, data, len);
    slot->len = (uint16_t)len;
    slot->local_us = local_us;
    AB_COMPILER_BARRIER(); /* the slot is complete before the consumer can see it */
    q->written++;
    return 1;
}

const ab_queued_packet *ab_queue_peek(const ab_packet_queue *q)
{
    if (q->read == q->written) return NULL;
    AB_COMPILER_BARRIER();
    return &q->slots[q->read % AB_QUEUE_SLOTS];
}

void ab_queue_pop(ab_packet_queue *q)
{
    AB_COMPILER_BARRIER(); /* finished with the slot before the producer may reuse it */
    if (q->read != q->written) q->read++;
}
