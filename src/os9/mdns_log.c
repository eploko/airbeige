#include "mdns_log.h"

#include <string.h>
#include <MacTypes.h>
#include "queue.h"

static ab_packet_queue gQueue; /* zero-initialised, which is an empty queue */
static uint32_t gReportedDrops;

/* Replaces DebugStr in the mdns library (-DDebugStr=AirBeigeDebugStr).
   Notifier-safe: the queue only copies bytes. Longer messages are cut. */
void AirBeigeDebugStr(ConstStr255Param message)
{
    size_t n = message[0] < AB_QUEUE_BYTES ? message[0] : AB_QUEUE_BYTES;
    ab_queue_push(&gQueue, message + 1, n, 0);
}

int ab_mdns_log_drain(void (*emit)(const char *message))
{
    const ab_queued_packet *p;
    char text[AB_QUEUE_BYTES + 1];
    uint32_t dropped;

    while ((p = ab_queue_peek(&gQueue)) != NULL) {
        memcpy(text, p->data, p->len);
        text[p->len] = '\0';
        ab_queue_pop(&gQueue);
        emit(text);
    }
    dropped = gQueue.dropped - gReportedDrops;
    gReportedDrops += dropped;
    return (int)dropped;
}
