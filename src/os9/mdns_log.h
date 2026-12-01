#ifndef AIRBEIGE_MDNS_LOG_H
#define AIRBEIGE_MDNS_LOG_H

/* mDNSResponder's Mac OS 9 layer reports problems with DebugStr, a MacsBug
   break that freezes a Mac without MacsBug. The mdns library is compiled with
   DebugStr renamed to AirBeigeDebugStr, which queues the message instead; it
   may be called at Open Transport notifier time, so it only copies bytes.
   The event loop drains the queue into the log. */

/* Calls emit for each queued message (task time). Returns how many messages
   were dropped because the queue was full since the last drain. */
int ab_mdns_log_drain(void (*emit)(const char *message));

#endif
