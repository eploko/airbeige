/* AirBeige: a classic AirPlay receiver for Mac OS 9. The application: the
   Toolbox, menus and Apple events, the window, the key, and the receiver's
   services once there is a key and a network. */
#include <stdio.h>
#include <string.h>
#include <Appearance.h>
#include <AppleEvents.h>
#include <Devices.h>
#include <Dialogs.h>
#include <Events.h>
#include <Files.h>
#include <Fonts.h>
#include <Menus.h>
#include <OpenTransport.h>
#include <TextUtils.h>
#include <ToolUtils.h>
#include "airport_key.h"
#include "bonjour.h"
#include "log.h"
#include "netinfo.h"
#include "prefs.h"
#include "rtp.h"
#include "rtsp_server.h"
#include "strings.h"
#include "window.h"

#ifndef AIRBEIGE_RUN_SECONDS
#define AIRBEIGE_RUN_SECONDS 0 /* 0: run until quit */
#endif

#define RTSP_PORT 5000
static const ab_ports kUdpPorts = { 6000, 6001, 6002 }; /* audio, control, timing */

enum { kAppleMenu = 128, kFileMenu, kEditMenu, kWindowMenu };
enum { kAboutItem = 1 };
enum { kOpenKeyItem = 1, kCloseItem = 3, kQuitItem = 5 };
enum { kPrefsItem = 8 };
enum { kStatusItem = 1 };

static ab_airport_key gKey;
static int gHaveKey;
static int gQuit;
static int gNetwork;           /* an address and hardware address were found */
static int gRunning;           /* RTP, RTSP and Bonjour are up */
static uint8_t gIpv4[4], gMac[6];
static unsigned long gLastNetworkTry;
static OSErr gPrefsErr;
static char gKeyMessage[256];

#if AIRBEIGE_DEV_KEY
extern const char ab_dev_key_pem[];
#endif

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

/* The key comes from the preferences file, where it is kept once given.
   Development builds (AIRBEIGE_EMBED_DEV_KEY) fall back to the developer's
   key for testing through LaunchAPPL, without storing it. */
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
	ab_log("Key: none stored yet");
	return 0;
#endif
}

static void CName(const unsigned char *p, char *out, size_t cap)
{
	size_t n = p[0] < cap - 1 ? p[0] : cap - 1;
	memcpy(out, p + 1, n);
	out[n] = 0;
}

static void Caution(const char *message)
{
	Str255 text;
	SInt16 item;
	ab_pstring(message, text);
	StandardAlert(kAlertCautionAlert, text, NULL, NULL, &item);
}

static void StartServices(void);
static void RefreshView(void);

/* A file dropped on the window or chosen with Choose File…: keep it if it
   holds the AirPort Express key, otherwise say why not. */
static void KeyFile(const FSSpec *file)
{
	static char text[16384];
	char name[64], number[16];
	long len = sizeof(text);
	short ref;
	OSErr err;
	ab_airport_key candidate;
	ab_key_status status;
	uint8_t der[AB_KEY_DER_MAX];
	size_t der_len;

	CName(file->name, name, sizeof(name));
	err = FSpOpenDF(file, fsRdPerm, &ref);
	if (!err) {
		err = FSRead(ref, &len, text);
		if (err == eofErr) err = noErr;
		FSClose(ref);
	}
	if (err) {
		snprintf(number, sizeof(number), "%d", err);
		ab_string(kStrErrRead, name, number, gKeyMessage, sizeof(gKeyMessage));
		ab_log("Key: could not read \"%s\" (%d)", name, err);
		RefreshView();
		return;
	}
	status = ab_airport_key_from_pem(&candidate, text, (size_t)len);
	ab_log("Key: \"%s\" gives status %d", name, (int)status);
	if (status == AB_KEY_NOT_PEM || status == AB_KEY_NOT_RSA) {
		ab_string(kStrErrNotPem, name, NULL, gKeyMessage, sizeof(gKeyMessage));
		RefreshView();
		return;
	}
	if (status != AB_KEY_OK) {
		ab_string(kStrErrWrongKey, name, NULL, gKeyMessage, sizeof(gKeyMessage));
		RefreshView();
		return;
	}
	/* Load it again in place: the parsed key points into itself. */
	der_len = ab_pem_to_der(text, (size_t)len, der, sizeof(der));
	ab_airport_key_from_der(&gKey, der, der_len);
	gHaveKey = 1;
	gKeyMessage[0] = 0;
	err = ab_prefs_set_key(der, der_len);
	if (err) {
		char message[256];
		snprintf(number, sizeof(number), "%d", err);
		ab_string(kStrErrSave, NULL, number, message, sizeof(message));
		ab_log("Key: could not store it in the preferences (%d)", err);
		Caution(message);
	} else {
		ab_log("Key: stored in the preferences");
	}
	StartServices();
	RefreshView();
}

static void FindNetwork(void)
{
	gLastNetworkTry = TickCount();
	if (gNetwork || !ab_netinfo(gIpv4, gMac)) return;
	gNetwork = 1;
	ab_log("Address %d.%d.%d.%d, device ID %02X%02X%02X%02X%02X%02X",
		gIpv4[0], gIpv4[1], gIpv4[2], gIpv4[3], gMac[0], gMac[1], gMac[2], gMac[3], gMac[4], gMac[5]);
}

static void StartServices(void)
{
	if (gRunning || !gHaveKey || !gNetwork) return;
	if (ab_rtp_open(&kUdpPorts) && ab_rtsp_server_start(RTSP_PORT, &gKey, gIpv4, gMac, &kUdpPorts)
		&& ab_bonjour_start()) {
		gRunning = 1;
		return;
	}
	ab_rtsp_server_stop();
	ab_rtp_close();
}

static void StopServices(void)
{
	if (!gRunning) return;
	ab_rtsp_server_stop();
	ab_rtp_close();
	ab_bonjour_stop();
	gRunning = 0;
}

static void Address(const uint8_t ip[4], char *out, size_t cap)
{
	snprintf(out, cap, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
}

/* The File Sharing computer name, as Bonjour advertises it. */
static void ComputerName(char *out, size_t cap)
{
	StringHandle h = GetString(-16413);
	out[0] = 0;
	if (h && **h) CName(*h, out, cap);
	if (!out[0]) snprintf(out, cap, "Macintosh");
}

static void CurrentView(ab_view *v)
{
	char peer[24];
	ab_server_state state;
	memset(v, 0, sizeof(*v));
	if (!gHaveKey) {
		v->mode = AB_VIEW_KEY;
		memcpy(v->message, gKeyMessage, sizeof(v->message));
		return;
	}
	v->mode = AB_VIEW_STATUS;
	ComputerName(v->name, sizeof(v->name));
	if (!gNetwork) {
		ab_string(kStrNoNetwork, NULL, NULL, v->status, sizeof(v->status));
		return;
	}
	if (!gRunning) {
		ab_string(kStrStarting, NULL, NULL, v->status, sizeof(v->status));
		return;
	}
	ab_rtsp_server_state(&state);
	Address(state.peer, peer, sizeof(peer));
	if (state.streaming) {
		ab_string(kStrPlaying, peer, NULL, v->status, sizeof(v->status));
		v->lamp = AB_LAMP_PLAYING;
	} else if (state.connected) {
		ab_string(kStrConnected, peer, NULL, v->status, sizeof(v->status));
		v->lamp = AB_LAMP_IDLE;
	} else {
		ab_string(kStrReady, NULL, NULL, v->status, sizeof(v->status));
		v->lamp = AB_LAMP_IDLE;
	}
}

static void RefreshView(void)
{
	ab_view view;
	CurrentView(&view);
	ab_window_set_view(&view);
}

static void SavePosition(void)
{
	ab_settings settings;
	ab_prefs_settings(&settings);
	ab_window_position(&settings.window_top, &settings.window_left);
	ab_prefs_set_settings(&settings);
}

static void ShowStatusWindow(void)
{
	WindowRef w = FrontWindow();
	for (w = FrontWindow(); w && !ab_window_is(w); w = (WindowRef)((WindowPeek)w)->nextWindow) {}
	if (!w) return;
	ShowWindow(w);
	SelectWindow(w);
}

static void HideStatusWindow(void)
{
	WindowRef w;
	for (w = FrontWindow(); w && !ab_window_is(w); w = (WindowRef)((WindowPeek)w)->nextWindow) {}
	if (w) HideWindow(w);
}

static void AdjustMenus(void)
{
	MenuHandle file = GetMenuHandle(kFileMenu), edit = GetMenuHandle(kEditMenu);
	short i;
	if (gHaveKey) DisableItem(file, kOpenKeyItem);
	else EnableItem(file, kOpenKeyItem);
	for (i = 1; i <= kPrefsItem; i++) DisableItem(edit, i);
}

static void About(void)
{
	/* The About box arrives with the interface's later steps. */
}

static void DoMenuCommand(long choice)
{
	short menu = HiWord(choice), item = LoWord(choice);
	Str255 name;
	switch (menu) {
	case kAppleMenu:
		if (item == kAboutItem) About();
		else {
			GetMenuItemText(GetMenuHandle(kAppleMenu), item, name);
			OpenDeskAcc(name);
		}
		break;
	case kFileMenu:
		if (item == kOpenKeyItem) ab_window_choose_file();
		else if (item == kCloseItem) HideStatusWindow();
		else if (item == kQuitItem) gQuit = 1;
		break;
	case kWindowMenu:
		if (item == kStatusItem) ShowStatusWindow();
		break;
	}
	HiliteMenu(0);
}

static void MouseDown(const EventRecord *e)
{
	WindowRef w;
	short part = FindWindow(e->where, &w);
	switch (part) {
	case inMenuBar:
		AdjustMenus();
		DoMenuCommand(MenuSelect(e->where));
		break;
	case inSysWindow:
		SystemClick(e, w);
		break;
	case inDrag:
		DragWindow(w, e->where, &qd.screenBits.bounds);
		if (ab_window_is(w)) SavePosition();
		break;
	case inGoAway:
		if (TrackGoAway(w, e->where) && ab_window_is(w)) HideWindow(w);
		break;
	case inContent:
		if (w != FrontWindow()) SelectWindow(w);
		else if (ab_window_is(w)) ab_window_click(e);
		break;
	}
}

static void HandleEvent(EventRecord *e)
{
	switch (e->what) {
	case mouseDown:
		MouseDown(e);
		break;
	case keyDown:
	case autoKey:
		if (e->modifiers & cmdKey) {
			AdjustMenus();
			DoMenuCommand(MenuKey((char)(e->message & charCodeMask)));
		}
		break;
	case updateEvt:
		if (ab_window_is((WindowRef)e->message)) ab_window_update();
		break;
	case activateEvt:
		if (ab_window_is((WindowRef)e->message)) ab_window_activate((e->modifiers & activeFlag) != 0);
		break;
	case osEvt:
		if (((e->message >> 24) & 0xFF) == suspendResumeMessage)
			ab_window_activate((e->message & resumeFlag) != 0);
		break;
	case kHighLevelEvent:
		AEProcessAppleEvent(e);
		break;
	}
}

static pascal OSErr QuitEvent(const AppleEvent *event, AppleEvent *reply, long refcon)
{
	(void)event; (void)reply; (void)refcon;
	gQuit = 1;
	return noErr;
}

static pascal OSErr IgnoredEvent(const AppleEvent *event, AppleEvent *reply, long refcon)
{
	(void)event; (void)reply; (void)refcon;
	return noErr;
}

static void InitToolbox(void)
{
	Handle bar;
	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(NULL);
	InitCursor();
	RegisterAppearanceClient();
	bar = GetNewMBar(128);
	SetMenuBar(bar);
	AppendResMenu(GetMenuHandle(kAppleMenu), 'DRVR');
	DrawMenuBar();
	AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(QuitEvent), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEOpenApplication, NewAEEventHandlerUPP(IgnoredEvent), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(IgnoredEvent), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments, NewAEEventHandlerUPP(IgnoredEvent), 0, false);
}

int main(void)
{
	ab_settings settings;
	ab_view view;
	EventRecord e;
	unsigned long last_view = 0;
#if AIRBEIGE_RUN_SECONDS
	unsigned long start;
#endif

	InitToolbox();
	StartLog();
	ab_log("AirBeige starting");
	if (gPrefsErr) ab_log("Preferences: unavailable (%d)", gPrefsErr);
	if (InitOpenTransport() != noErr) {
		ab_log("Open Transport is not available");
		ab_log_close();
		return 1;
	}
	FindNetwork();
	if (!gNetwork) ab_log("No IPv4 address or Ethernet hardware address yet");
	gHaveKey = LoadKey();
	ab_prefs_settings(&settings);
	CurrentView(&view);
	if (!ab_window_open(settings.window_top, settings.window_left, &view, KeyFile)) {
		ab_log("Could not open the window");
		CloseOpenTransport();
		ab_log_close();
		return 1;
	}
	StartServices();

#if AIRBEIGE_RUN_SECONDS
	start = TickCount();
#endif
	while (!gQuit) {
		if (WaitNextEvent(everyEvent, &e, 1, NULL)) HandleEvent(&e);
#if AIRBEIGE_RUN_SECONDS
		if (TickCount() - start >= AIRBEIGE_RUN_SECONDS * 60UL) break;
#endif
		if (!gNetwork && TickCount() - gLastNetworkTry > 5 * 60) {
			FindNetwork();
			StartServices();
		}
		if (gRunning) {
			ab_bonjour_idle(gMac, RTSP_PORT);
			ab_rtsp_server_idle();
			ab_rtp_idle();
		}
		if (TickCount() - last_view >= 30) {
			last_view = TickCount();
			RefreshView();
		}
	}
	ab_log("Quitting");
	SavePosition();
	StopServices();
	ab_window_close();
	CloseOpenTransport();
	ab_log("Done");
	ab_log_close();
	return 0;
}
