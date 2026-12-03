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
#include <Processes.h>
#include <TextUtils.h>
#include <ToolUtils.h>
#include "about.h"
#include "airport_key.h"
#include "bonjour.h"
#include "log.h"
#include "menus.h"
#include "modal.h"
#include "netinfo.h"
#include "playback.h"
#include "prefs.h"
#include "prefs_window.h"
#include "rtp.h"
#include "rtsp_server.h"
#include "strings.h"
#include "volume.h"
#include "window.h"

#ifndef AIRBEIGE_RUN_SECONDS
#define AIRBEIGE_RUN_SECONDS 0 /* 0: run until quit */
#endif

#define RTSP_PORT 5000
static const ab_ports kUdpPorts = { 6000, 6001, 6002 }; /* audio, control, timing */


static ab_airport_key gKey;
static int gHaveKey;
static int gQuit;
static int gNetwork;           /* an address and hardware address were found */
static int gRunning;           /* RTP, RTSP and Bonjour are up */
static uint8_t gIpv4[4], gMac[6];
static unsigned long gLastNetworkTry;
static unsigned long gLastView;  /* when the window last showed the state */
static OSErr gPrefsErr;
/* An alert waiting to be shown in the main loop, once AirBeige is in front. */
static struct {
    int waiting, asked_front;
    AlertType type;
    char error[256], explanation[256];
} gAlert;
static int gDetailsOpen;

/* What the status window derives over time. */
static uint32_t gLastPackets;
static unsigned long gLastPacketTicks;  /* when audio last arrived */
static unsigned long gStreamStartTicks; /* when the current session began streaming */
static int gWasStreaming;
static int32_t gTimingUs = -1;           /* worst smoothed timing error of the last 10 s */
static unsigned long gTimingTicks;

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
    {
        char name[64];
        ab_string(kStrPrefsFileName, NULL, NULL, name, sizeof(name));
        gPrefsErr = ab_prefs_init(name);
    }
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

static void StartServices(void);
static void RefreshView(void);
static void ModalEvents(const EventRecord *e);

/* Queues an alert for the main loop: a file can be dropped on the window
   while AirBeige is in the background, and an alert waits for the front. */
static void QueueAlert(AlertType type, const char *error, const char *explanation)
{
    gAlert.type = type;
    snprintf(gAlert.error, sizeof(gAlert.error), "%s", error);
    snprintf(gAlert.explanation, sizeof(gAlert.explanation), "%s", explanation);
    gAlert.waiting = 1;
    gAlert.asked_front = 0;
}

static int InFront(void)
{
    ProcessSerialNumber front, me;
    Boolean same = false;
    GetFrontProcess(&front);
    GetCurrentProcess(&me);
    SameProcess(&front, &me, &same);
    return same;
}

/* Shows the waiting alert. A refused file was dropped on AirBeige's own
   window, so AirBeige comes to the front for it rather than wait to be
   brought there; the switch happens at the next event call. */
static void ShowAlert(void)
{
    ProcessSerialNumber me;
    if (!gAlert.waiting) return;
    if (!InFront()) {
        if (!gAlert.asked_front) {
            GetCurrentProcess(&me);
            SetFrontProcess(&me);
            gAlert.asked_front = 1;
        }
        return;
    }
    gAlert.waiting = 0;
    ab_modal_alert(gAlert.type, gAlert.error, gAlert.explanation, ModalEvents);
}

/* A file dropped on the window or chosen with Choose File…: keep it if it
   holds the AirPort Express key, otherwise say why not. */
static void KeyFile(const FSSpec *file)
{
    static char text[16384];
    char name[64], number[16], error[256], explanation[256];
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
        ab_string(kStrErrRead, name, number, error, sizeof(error));
        ab_string(kStrErrTryAnother, NULL, NULL, explanation, sizeof(explanation));
        ab_log("Key: could not read \"%s\" (%d)", name, err);
        QueueAlert(kAlertStopAlert, error, explanation);
        return;
    }
    status = ab_airport_key_from_pem(&candidate, text, (size_t)len);
    ab_log("Key: \"%s\" gives status %d", name, (int)status);
    if (status == AB_KEY_NOT_PEM || status == AB_KEY_NOT_RSA) {
        ab_string(kStrErrNotPem, name, NULL, error, sizeof(error));
        ab_string(kStrErrNotPemHint, NULL, NULL, explanation, sizeof(explanation));
        QueueAlert(kAlertStopAlert, error, explanation);
        return;
    }
    if (status != AB_KEY_OK) {
        ab_string(kStrErrWrongKey, name, NULL, error, sizeof(error));
        ab_string(kStrErrTryAnother, NULL, NULL, explanation, sizeof(explanation));
        QueueAlert(kAlertStopAlert, error, explanation);
        return;
    }
    /* Load it again in place: the parsed key points into itself. */
    der_len = ab_pem_to_der(text, (size_t)len, der, sizeof(der));
    ab_airport_key_from_der(&gKey, der, der_len);
    gHaveKey = 1;
    err = ab_prefs_set_key(der, der_len);
    if (err) {
        snprintf(number, sizeof(number), "%d", err);
        ab_string(kStrErrSave, NULL, number, error, sizeof(error));
        ab_string(kStrErrSaveHint, NULL, NULL, explanation, sizeof(explanation));
        ab_log("Key: could not store it in the preferences (%d)", err);
        QueueAlert(kAlertCautionAlert, error, explanation);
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
    /* mDNSResponder's Mac OS 9 layer falls back to the same literal for the
       Bonjour name, so this one stays in C, not in ui.r: the two must match. */
    if (!out[0]) snprintf(out, cap, "Macintosh");
}

/* 24778 as "24,778". */
static void Thousands(uint32_t n, char *out, size_t cap)
{
    if (n >= 1000000) snprintf(out, cap, "%lu,%03lu,%03lu", (unsigned long)(n / 1000000), (unsigned long)(n / 1000 % 1000), (unsigned long)(n % 1000));
    else if (n >= 1000) snprintf(out, cap, "%lu,%03lu", (unsigned long)(n / 1000), (unsigned long)(n % 1000));
    else snprintf(out, cap, "%lu", (unsigned long)n);
}

/* Hundredths of a decibel as "-20" or "-12.5", with an en dash for the sign
   (Mac Roman has no minus sign). */
static void Decibels(int32_t cdb, char *out, size_t cap)
{
    long a = cdb < 0 ? -(long)cdb : (long)cdb;
    const char *sign = cdb < 0 ? "\xD0" : "";
    if (a % 100 / 10 == 0) snprintf(out, cap, "%s%ld", sign, a / 100);
    else snprintf(out, cap, "%s%ld.%ld", sign, a / 100, a % 100 / 10);
}

static void Row(ab_view *v, short label, const char *value)
{
    if (v->rows >= AB_VIEW_ROWS) return;
    ab_string(label, NULL, NULL, v->label[v->rows], sizeof(v->label[0]));
    snprintf(v->value[v->rows], sizeof(v->value[0]), "%s", value);
    v->rows++;
}

/* Follows the session for the status window: when audio last arrived, how
   long the session has streamed, and every 10 s the worst smoothed timing
   error, read from playback and reset. */
static void Track(const ab_server_state *state, const ab_rtp_stats *stats)
{
    unsigned long now = TickCount();
    ab_playback_stats p;
    if (state->streaming && !gWasStreaming) {
        gStreamStartTicks = now;
        gLastPackets = 0;
        gTimingUs = -1;
        gTimingTicks = now;
    }
    gWasStreaming = state->streaming;
    if (!state->streaming) return;
    if (stats->audio_packets != gLastPackets) {
        gLastPackets = stats->audio_packets;
        gLastPacketTicks = now;
    }
    if (now - gTimingTicks >= 600) {
        gTimingTicks = now;
        ab_playback_get_stats(&p);
        if (p.centred_min_us != INT32_MAX) {
            int32_t lo = p.centred_min_us < 0 ? -p.centred_min_us : p.centred_min_us;
            int32_t hi = p.centred_max_us < 0 ? -p.centred_max_us : p.centred_max_us;
            gTimingUs = lo > hi ? lo : hi;
        }
        ab_playback_reset_range();
    }
}

static void CurrentView(ab_view *v)
{
    char peer[24], a[32], b[32], value[48];
    ab_server_state state;
    ab_rtp_stats stats;
    unsigned long seconds;
    memset(v, 0, sizeof(*v));
    v->details_open = gDetailsOpen;
    if (!gHaveKey) {
        v->mode = AB_VIEW_KEY;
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
    ab_rtp_get_stats(&stats);
    Track(&state, &stats);
    Address(state.peer, peer, sizeof(peer));
    Address(gIpv4, a, sizeof(a));
    Row(v, kStrAddress, a);
    if (state.streaming && TickCount() - gLastPacketTicks < 60) {
        ab_string(kStrPlaying, peer, NULL, v->status, sizeof(v->status));
        v->lamp = AB_LAMP_PLAYING;
    } else if (state.connected) {
        ab_string(kStrConnected, peer, NULL, v->status, sizeof(v->status));
        v->lamp = AB_LAMP_IDLE;
    } else {
        ab_string(kStrReady, NULL, NULL, v->status, sizeof(v->status));
        v->lamp = AB_LAMP_IDLE;
    }
    if (!state.streaming) return;

    if (state.have_volume) {
        Decibels(state.volume_cdb, a, sizeof(a));
        ab_string(kStrVolume, a, NULL, v->volume, sizeof(v->volume));
        v->volume_level = (short)ab_volume_level(state.volume_cdb);
    }
    Thousands(stats.audio_packets, a, sizeof(a));
    if (stats.resend_given_up) {
        Thousands(stats.resend_given_up, b, sizeof(b));
        ab_string(kStrPacketsLost, a, b, value, sizeof(value));
    } else if (stats.audio_gaps) {
        Thousands(stats.audio_gaps, b, sizeof(b));
        ab_string(kStrPacketsLate, a, b, value, sizeof(value));
    } else {
        snprintf(value, sizeof(value), "%s", a);
    }
    Row(v, kStrPackets, value);
    if (gTimingUs >= 0) {
        long ms = ((long)gTimingUs + 999) / 1000; /* rounded up, at least 1 */
        snprintf(a, sizeof(a), "%ld", ms < 1 ? 1L : ms);
        ab_string(kStrTimingWithin, a, NULL, value, sizeof(value));
        Row(v, kStrTiming, value);
    }
    seconds = (TickCount() - gStreamStartTicks) / 60;
    snprintf(a, sizeof(a), "%lu", seconds / 60);
    snprintf(b, sizeof(b), "%lu", seconds % 60);
    ab_string(kStrMinutes, a, b, value, sizeof(value));
    Row(v, kStrPlayingFor, value);
    if (stats.decoded) {
        snprintf(a, sizeof(a), "%lu", (unsigned long)stats.decode_us_average);
        ab_string(kStrDecodingTime, a, NULL, value, sizeof(value));
        Row(v, kStrDecoding, value);
    }
    if (state.airplay_version) {
        snprintf(a, sizeof(a), "%d", state.airplay_version);
        ab_string(kStrAirPlayVersion, a, NULL, value, sizeof(value));
        Row(v, kStrSender, value);
    }
}

static void RefreshView(void)
{
    ab_view view;
    CurrentView(&view);
    ab_window_set_view(&view);
}

/* The receiver's work between events. The main loop runs it, and so does
   every dialog's loop, so answering senders, keeping time and asking for lost
   audio never wait for a dialog to close. */
static void Idle(void)
{
    if (!gNetwork && TickCount() - gLastNetworkTry > 5 * 60) {
        FindNetwork();
        StartServices();
    }
    if (gRunning) {
        ab_bonjour_idle(gMac, RTSP_PORT);
        ab_rtsp_server_idle();
        ab_rtp_idle();
    }
    if (TickCount() - gLastView >= 30) {
        gLastView = TickCount();
        RefreshView();
    }
}

/* What a dialog's loop leaves to AirBeige: idle time, and its window's
   updates, which nothing else would draw while the dialog is open. */
static void ModalEvents(const EventRecord *e)
{
    if (e->what == nullEvent) Idle();
    else if (e->what == updateEvt && ab_window_is((WindowRef)e->message)) ab_window_update();
}

/* Balloon Help for the window, whose parts AirBeige draws itself: while
   Show Balloons is on, the balloon for the part under the pointer. Menus
   and dialogs show theirs from their help resources. */
static void SavePosition(void)
{
    ab_settings settings;
    ab_prefs_settings(&settings);
    ab_window_position(&settings.window_top, &settings.window_left);
    ab_prefs_set_settings(&settings);
}

/* The menus outside dialogs; a dialog dims what does not act on it
   (modal.c), and the main loop puts them back as soon as it runs again. */
static void AdjustMenus(void)
{
    MenuHandle file = GetMenuHandle(kFileMenu), edit = GetMenuHandle(kEditMenu);
    MenuHandle window = GetMenuHandle(kWindowMenu);
    int titles = ((**file).enableFlags & 1) && ((**edit).enableFlags & 1) && ((**window).enableFlags & 1);
    short i;
    EnableItem(GetMenuHandle(kAppleMenu), kAboutItem);
    if (gHaveKey) DisableItem(file, kOpenKeyItem);
    else EnableItem(file, kOpenKeyItem);
    if (ab_window_visible()) EnableItem(file, kCloseItem);
    else DisableItem(file, kCloseItem);
    EnableItem(file, kQuitItem);
    for (i = 1; i < kPrefsItem; i++) DisableItem(edit, i);
    EnableItem(edit, kPrefsItem);
    EnableItem(file, 0);
    EnableItem(edit, 0);
    EnableItem(window, 0);
    if (!titles) DrawMenuBar();
}

/* After Preferences: start or stop the user's log at once. Builds that name
   a log file (AIRBEIGE_LOG_FILE) keep writing it. */
static void ApplyLog(void)
{
#ifndef AIRBEIGE_LOG_FILE
    ab_settings settings;
    FSSpec spec;
    ab_prefs_settings(&settings);
    ab_log("Preferences: logging %s", settings.log_enabled ? "on" : "off");
    ab_log_close();
    if (settings.log_enabled && ab_prefs_log_file(&spec)) {
        ab_log_open_file(&spec);
        ab_log("Logging started");
    } else {
        ab_log_open(NULL);
    }
#endif
}

/* Measuring needs the sound output, so not while a sender is connected. */
static int CanMeasure(void)
{
    ab_server_state state;
    if (!gRunning) return 1;
    ab_rtsp_server_state(&state);
    return !state.connected;
}

/* While the measuring dialog is open, senders may connect but not stream. */
static void Busy(int on)
{
    if (gRunning) ab_rtsp_server_set_busy(on);
}

/* After Preferences, and at start: playback follows the output delay at once. */
static void ApplyDelay(void)
{
    ab_settings settings;
    ab_prefs_settings(&settings);
    ab_playback_set_output_delay((int32_t)settings.output_delay_ms * 1000);
    ab_log("Output delay: %d ms", settings.output_delay_ms);
}

static void DoMenuCommand(long choice)
{
    short menu = HiWord(choice), item = LoWord(choice);
    Str255 name;
    switch (menu) {
    case kAppleMenu:
        if (item == kAboutItem) ab_about_run(ModalEvents);
        else {
            GetMenuItemText(GetMenuHandle(kAppleMenu), item, name);
            OpenDeskAcc(name);
        }
        break;
    case kFileMenu:
        if (item == kOpenKeyItem) ab_window_choose_file(ModalEvents);
        else if (item == kCloseItem) ab_window_hide();
        else if (item == kQuitItem) gQuit = 1;
        break;
    case kEditMenu:
        if (item == kPrefsItem && ab_prefs_window_run(ModalEvents, CanMeasure, Busy)) {
            ApplyLog();
            ApplyDelay();
        }
        break;
    case kWindowMenu:
        if (item == kStatusItem) ab_window_show();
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
        if (TrackGoAway(w, e->where) && ab_window_is(w)) ab_window_hide();
        break;
    case inContent:
        if (w != FrontWindow()) SelectWindow(w);
        else if (ab_window_is(w)) {
            ab_window_click(e, ModalEvents);
            if (ab_window_details_open() != gDetailsOpen) {
                ab_settings settings;
                gDetailsOpen = ab_window_details_open();
                ab_prefs_settings(&settings);
                settings.details_open = gDetailsOpen;
                ab_prefs_set_settings(&settings);
            }
        }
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
    gDetailsOpen = settings.details_open;
    ApplyDelay();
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
        AdjustMenus();
        if (WaitNextEvent(everyEvent, &e, 1, NULL)) HandleEvent(&e);
        ab_window_balloon(e.where);
#if AIRBEIGE_RUN_SECONDS
        if (TickCount() - start >= AIRBEIGE_RUN_SECONDS * 60UL) break;
#endif
        Idle();
        {
            /* Outside every dialog: handling a dropped file may show an alert. */
            FSSpec dropped;
            if (ab_window_take_drop(&dropped)) KeyFile(&dropped);
        }
        ShowAlert();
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
