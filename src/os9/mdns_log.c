#include "mdns_log.h"

#include <MacTypes.h>

#define QUEUE_LENGTH 16
#define MESSAGE_BYTES 128

static char gMessages[QUEUE_LENGTH][MESSAGE_BYTES];
static volatile unsigned gWritten, gRead, gDropped;

/* Replaces DebugStr in the mdns library (-DDebugStr=AirBeigeDebugStr).
   Notifier-safe: no allocation, no Toolbox calls, just a copy. */
void AirBeigeDebugStr(ConstStr255Param message)
{
	unsigned slot, n, i;
	if (gWritten - gRead >= QUEUE_LENGTH) {
		gDropped++;
		return;
	}
	slot = gWritten % QUEUE_LENGTH;
	n = message[0] < MESSAGE_BYTES - 1 ? message[0] : MESSAGE_BYTES - 1;
	for (i = 0; i < n; i++) gMessages[slot][i] = (char)message[1 + i];
	gMessages[slot][n] = '\0';
	gWritten++;
}

int ab_mdns_log_drain(void (*emit)(const char *message))
{
	int dropped;
	while (gRead != gWritten) {
		emit(gMessages[gRead % QUEUE_LENGTH]);
		gRead++;
	}
	dropped = (int)gDropped;
	gDropped = 0;
	return dropped;
}
