/* AirBeige: a classic AirPlay receiver for Mac OS 9. */
#include <Events.h>
#include <Files.h>
#include <OpenTransport.h>
#include "bonjour.h"
#include "log.h"
#include "netinfo.h"
#include "rtp.h"
#include "rtsp_server.h"

#ifndef AIRBEIGE_LOG_FILE
#define AIRBEIGE_LOG_FILE "AirBeige Log"
#endif
#ifndef AIRBEIGE_RUN_SECONDS
#define AIRBEIGE_RUN_SECONDS 0 /* 0: run until Cmd-Q or Cmd-. */
#endif

#define RTSP_PORT 5000
static const ab_ports kUdpPorts = { 6000, 6001, 6002 }; /* audio, control, timing */

static int QuitRequested(const EventRecord *e)
{
	if (e->what != keyDown || !(e->modifiers & cmdKey)) return 0;
	return (e->message & charCodeMask) == 'q' || (e->message & charCodeMask) == '.';
}

int main(void)
{
	uint8_t ipv4[4], mac[6];
#if AIRBEIGE_RUN_SECONDS
	unsigned long start;
#endif
	EventRecord e;

	ab_log_open(AIRBEIGE_LOG_FILE);
	ab_log("AirBeige starting");
	if (InitOpenTransport() != noErr) {
		ab_log("Open Transport is not available");
		ab_log_close();
		return 1;
	}
	if (!ab_netinfo(ipv4, mac)) {
		ab_log("No IPv4 address or Ethernet hardware address");
		CloseOpenTransport();
		ab_log_close();
		return 1;
	}
	ab_log("Address %d.%d.%d.%d, device ID %02X%02X%02X%02X%02X%02X",
		ipv4[0], ipv4[1], ipv4[2], ipv4[3], mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

	if (ab_rtp_open(&kUdpPorts) && ab_rtsp_server_start(RTSP_PORT, ipv4, mac, &kUdpPorts) && ab_bonjour_start()) {
#if AIRBEIGE_RUN_SECONDS
		start = TickCount();
#endif
		for (;;) {
			if (WaitNextEvent(everyEvent, &e, 1, NULL) && QuitRequested(&e)) break;
#if AIRBEIGE_RUN_SECONDS
			if (TickCount() - start >= AIRBEIGE_RUN_SECONDS * 60UL) break;
#endif
			ab_bonjour_idle(mac, RTSP_PORT);
			ab_rtsp_server_idle();
			ab_rtp_idle();
		}
		ab_log("Quitting");
		ab_rtsp_server_stop();
		ab_rtp_close();
		ab_bonjour_stop();
	} else {
		ab_rtsp_server_stop();
		ab_rtp_close();
	}
	CloseOpenTransport();
	ab_log("Done");
	ab_log_close();
	return 0;
}
