#ifndef AIRBEIGE_BONJOUR_H
#define AIRBEIGE_BONJOUR_H

#include <stdint.h>

/* Advertises this receiver as _raop._tcp with Apple's mDNSResponder and its
   Mac OS 9 layer. Task time only. */

/* Starts the responder. Returns 1 on success. */
int ab_bonjour_start(void);

/* Call from the event loop. Registers the service once the responder is
   ready (named "<device id>@<File Sharing computer name>"), and logs the
   outcome of registration. */
void ab_bonjour_idle(const uint8_t device_id[6], uint16_t port);

/* Withdraws the service (Bonjour's goodbye) and stops the responder:
   mDNS_StartExit, wait for mDNS_ExitNow, then mDNS_FinalExit. The mDNS_Close
   macro would skip the wait and the goodbye with it. */
void ab_bonjour_stop(void);

#endif
