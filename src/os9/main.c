/* AirBeige: a classic AirPlay receiver for Mac OS 9. */
#include <Events.h>
#include <string.h>
#include <Files.h>
#include <OpenTransport.h>
#include "airport_key.h"
#include "bonjour.h"
#include "log.h"
#include "netinfo.h"
#include "prefs.h"
#include "rtp.h"
#include "rtsp_server.h"

#ifndef AIRBEIGE_RUN_SECONDS
#define AIRBEIGE_RUN_SECONDS 0 /* 0: run until Cmd-Q or Cmd-. */
#endif

#define RTSP_PORT 5000
static const ab_ports kUdpPorts = { 6000, 6001, 6002 }; /* audio, control, timing */

static ab_airport_key gKey;

#if AIRBEIGE_DEV_KEY
extern const char ab_dev_key_pem[];
#endif

/* The key comes from the preferences file, where it is kept once given.
   Development builds (AIRBEIGE_EMBED_DEV_KEY) fall back to the developer's
   key for testing through LaunchAPPL, without storing it. Release builds
   contain no key; until AirBeige can be given one, they cannot accept AirPlay. */
static int LoadKey(void)
{
	uint8_t der[AB_KEY_DER_MAX];
	size_t len = ab_prefs_key(der, sizeof(der));
	ab_key_status status;
	if (len) {
		status = ab_airport_key_from_der(&gKey, der, len);
		ab_log("Key: the stored key %s (status %d)", status == AB_KEY_OK ? "is loaded" : "was refused", (int)status);
		if (status == AB_KEY_OK) return 1;
	}
#if AIRBEIGE_DEV_KEY
	status = ab_airport_key_from_pem(&gKey, ab_dev_key_pem, strlen(ab_dev_key_pem));
	ab_log("Key: the development key %s (status %d)", status == AB_KEY_OK ? "is loaded" : "was refused", (int)status);
	return status == AB_KEY_OK;
#else
	ab_log("Key: none stored, so AirBeige cannot accept AirPlay.");
	return 0;
#endif
}

static OSErr gPrefsErr;

/* Development and test builds name a log file (AIRBEIGE_LOG_FILE) and always
   write it. Otherwise the log goes to a file only when Preferences say so,
   to the file chosen there. */
static void StartLog(void)
{
#ifndef AIRBEIGE_LOG_FILE
	ab_settings settings;
	FSSpec spec;
#endif
	gPrefsErr = ab_prefs_init("AirBeige Preferences");
#ifdef AIRBEIGE_LOG_FILE
	ab_log_open(AIRBEIGE_LOG_FILE);
#else
	ab_prefs_settings(&settings);
	if (settings.log_enabled && ab_prefs_log_file(&spec)) ab_log_open_file(&spec);
	else ab_log_open(NULL);
#endif
}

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

	StartLog();
	ab_log("AirBeige starting");
	if (gPrefsErr) ab_log("Preferences: unavailable (%d)", gPrefsErr);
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
	if (!LoadKey()) {
		CloseOpenTransport();
		ab_log_close();
		return 1;
	}

	if (ab_rtp_open(&kUdpPorts) && ab_rtsp_server_start(RTSP_PORT, &gKey, ipv4, mac, &kUdpPorts) && ab_bonjour_start()) {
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
