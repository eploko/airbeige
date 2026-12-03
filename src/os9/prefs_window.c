#include "prefs_window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Folders.h>
#include <Navigation.h>
#include <Script.h>
#include <TextUtils.h>
#include "measure_window.h"
#include "prefs.h"
#include "strings.h"

enum { kOK = 1, kCancel = 2, kLogBox = 3, kPathArea = 4, kChoose = 5, kDelayLabel = 6, kDelayField = 7, kDelayUnit = 8, kMeasure = 9 };

/* The dialog's state between the user's clicks: whether to log, and where,
   the chosen file or else "AirBeige Log" on the desktop. */
static int gEnabled;
static int gChosen;
static FSSpec gFile;
static UserItemUPP gDrawUPP;
static DialogRef gDialog;
static ab_modal_events gEvents;
static int (*gCanMeasure)(void);

void ab_full_path(const FSSpec *file, short width, char *out, size_t cap)
{
    char path[512];
    size_t n = 0;
    Str255 name;
    CInfoPBRec pb;
    long dir = file->parID;
    short len, total;

    /* Builds the path backwards, from the file up to the volume. */
    memcpy(name, file->name, (size_t)file->name[0] + 1);
    path[sizeof(path) - 1] = 0;
    n = sizeof(path) - 1;
    for (;;) {
        if (n < (size_t)name[0] + 1) break;
        n -= name[0];
        memcpy(path + n, name + 1, name[0]);
        if (dir == 1) break; /* fsRtParID: the name was the volume's */
        memset(&pb, 0, sizeof(pb));
        pb.dirInfo.ioNamePtr = name;
        pb.dirInfo.ioVRefNum = file->vRefNum;
        pb.dirInfo.ioFDirIndex = -1;
        pb.dirInfo.ioDrDirID = dir;
        if (PBGetCatInfoSync(&pb) != noErr) break;
        path[--n] = ':';
        dir = pb.dirInfo.ioDrParID;
    }
    total = (short)(sizeof(path) - 1 - n);
    if (width > 0) {
        Str255 p;
        len = total > 255 ? 255 : total;
        memcpy(p + 1, path + n + (total - len), (size_t)len);
        if (TruncText(width, (Ptr)(p + 1), &len, truncMiddle) >= 0) {
            p[0] = (unsigned char)len;
            memcpy(path + n, p + 1, (size_t)len);
            total = len;
        }
    }
    if ((size_t)total >= cap) total = (short)(cap - 1);
    memcpy(out, path + n, (size_t)total);
    out[total] = 0;
}

/* The location, dimmed with the checkbox off, as Choose… is. */
static pascal void DrawPath(DialogRef dialog, DialogItemIndex item)
{
    DialogItemType type;
    Handle h;
    Rect r;
    char path[256];
    RGBColor black = { 0, 0, 0 };
    GetDialogItem(dialog, item, &type, &h, &r);
    UseThemeFont(kThemeSystemFont, smSystemScript);
    SetThemeTextColor(gEnabled ? kThemeTextColorDialogActive : kThemeTextColorDialogInactive,
        (**(**GetGDevice()).gdPMap).pixelSize, true);
    ab_full_path(&gFile, (short)(r.right - r.left), path, sizeof(path));
    MoveTo(r.left, (short)(r.bottom - 4));
    DrawText(path, 0, (short)strlen(path));
    RGBForeColor(&black);
}

/* Where the log goes until another file is chosen. */
static void DefaultFile(FSSpec *file)
{
    short vref;
    long dir;
    char s[64];
    Str255 name;
    ab_string(kStrPrefsDefaultName, NULL, NULL, s, sizeof(s));
    ab_pstring(s, name);
    if (FindFolder(kOnSystemDisk, kDesktopFolderType, kDontCreateFolder, &vref, &dir) == noErr)
        FSMakeFSSpec(vref, dir, name, file);
}

static void SetTitle(DialogRef dialog, DialogItemIndex item, short string)
{
    ControlHandle control;
    char s[64];
    Str255 p;
    ab_string(string, NULL, NULL, s, sizeof(s));
    ab_pstring(s, p);
    if (GetDialogItemAsControl(dialog, item, &control) == noErr) SetControlTitle(control, p);
}

static void SetText(DialogRef dialog, DialogItemIndex item, ResType tag, const char *s)
{
    ControlHandle control;
    if (GetDialogItemAsControl(dialog, item, &control) == noErr)
        SetControlData(control, 0, tag, (Size)strlen(s), (Ptr)s);
}

int ab_prefs_delay_accepts(const char *text, long len)
{
    long i;
    if (len > 3) return 0;
    for (i = 0; i < len; i++)
        if (text[i] < '0' || text[i] > '9') return 0;
    return 1;
}

/* OK is dimmed while the delay is empty: there is no value to keep. */
static void ShowOK(DialogRef dialog)
{
    ControlHandle ok;
    char text[8];
    ab_modal_field_text(dialog, kDelayField, text, sizeof(text));
    if (GetDialogItemAsControl(dialog, kOK, &ok) == noErr) HiliteControl(ok, text[0] ? 0 : 255);
}

static void ShowMeasure(DialogRef dialog, int can)
{
    ControlHandle measure;
    if (GetDialogItemAsControl(dialog, kMeasure, &measure) == noErr && ((**measure).contrlHilite == 255) == can)
        HiliteControl(measure, can ? 0 : 255);
}

/* The application's events, and with each idle moment Measure… follows
   whether a sender is connected. */
static void Events(const EventRecord *e)
{
    gEvents(e);
    if (e->what == nullEvent && gDialog && gCanMeasure) ShowMeasure(gDialog, gCanMeasure());
}

static void ShowState(DialogRef dialog)
{
    ControlHandle box, choose;
    DialogItemType type;
    Handle h;
    Rect r;
    GrafPtr saved;
    if (GetDialogItemAsControl(dialog, kLogBox, &box) == noErr) SetControlValue(box, gEnabled ? 1 : 0);
    if (GetDialogItemAsControl(dialog, kChoose, &choose) == noErr) HiliteControl(choose, gEnabled ? 0 : 255);
    GetDialogItem(dialog, kPathArea, &type, &h, &r);
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(dialog));
    InvalRect(&r);
    SetPort(saved);
}

DialogRef ab_prefs_window_create(int log_enabled, const FSSpec *file, short delay_ms, int can_measure)
{
    DialogRef dialog = GetNewDialog(131, NULL, (WindowRef)-1);
    DialogItemType type;
    Handle h;
    Rect r;
    Str255 title;
    char s[64];
    if (!dialog) return NULL;
    gEnabled = log_enabled;
    gChosen = file != NULL;
    if (file) gFile = *file;
    else DefaultFile(&gFile);
    ab_string(kStrTitlePrefs, NULL, NULL, s, sizeof(s));
    ab_pstring(s, title);
    SetWTitle(GetDialogWindow(dialog), title);
    SetTitle(dialog, kLogBox, kStrPrefsLog);
    SetTitle(dialog, kChoose, kStrPrefsChoose);
    ab_string(kStrPrefsDelay, NULL, NULL, s, sizeof(s));
    SetText(dialog, kDelayLabel, kControlStaticTextTextTag, s);
    ab_string(kStrPrefsMs, NULL, NULL, s, sizeof(s));
    SetText(dialog, kDelayUnit, kControlStaticTextTextTag, s);
    SetTitle(dialog, kMeasure, kStrPrefsMeasure);
    ShowMeasure(dialog, can_measure);
    snprintf(s, sizeof(s), "%d", delay_ms);
    SetText(dialog, kDelayField, kControlEditTextTextTag, s);
    SelectDialogItemText(dialog, kDelayField, 0, 32767);
    if (!gDrawUPP) gDrawUPP = NewUserItemUPP(DrawPath);
    GetDialogItem(dialog, kPathArea, &type, &h, &r);
    SetDialogItem(dialog, kPathArea, type, (Handle)gDrawUPP, &r);
    SetDialogDefaultItem(dialog, kOK);
    SetDialogCancelItem(dialog, kCancel);
    ShowState(dialog);
    ShowWindow(GetDialogWindow(dialog));
    return dialog;
}

/* The Save dialog: on a choice, makes the file if it is new (an alias needs
   a file to point at) and remembers it. Returns 1 if a file was chosen. */
static int ChooseFile(ab_modal_events events)
{
    NavDialogOptions options;
    NavReplyRecord reply;
    AEKeyword keyword;
    DescType type;
    FSSpec spec;
    Size size;
    char s[256];
    int chosen = 0;
    if (!NavServicesAvailable() || NavGetDefaultDialogOptions(&options) != noErr) return 0;
    ab_string(kStrPrefsDefaultName, NULL, NULL, s, sizeof(s));
    ab_pstring(s, options.savedFileName);
    ab_string(kStrPrefsSavePrompt, NULL, NULL, s, sizeof(s));
    ab_pstring(s, options.message);
    options.dialogOptionFlags |= kNavNoTypePopup;
    if (NavPutFile(NULL, &reply, &options, ab_modal_nav(events), 'TEXT', 'ttxt', NULL) != noErr) return 0;
    if (reply.validRecord && AEGetNthPtr(&reply.selection, 1, typeFSS, &keyword, &type, &spec, sizeof(spec), &size) == noErr) {
        OSErr err = FSpCreate(&spec, 'ttxt', 'TEXT', smSystemScript);
        if (err == noErr || err == dupFNErr) {
            gFile = spec;
            gChosen = 1;
            chosen = 1;
        }
        NavCompleteSave(&reply, kNavTranslateInPlace);
    }
    NavDisposeReply(&reply);
    return chosen;
}

int ab_prefs_window_run(ab_modal_events events, int (*can_measure)(void), void (*busy)(int on))
{
    ab_settings settings;
    FSSpec file;
    int have = ab_prefs_log_file(&file);
    DialogRef dialog;
    DialogItemIndex item = 0;

    ab_prefs_settings(&settings);
    dialog = ab_prefs_window_create(settings.log_enabled && have, have ? &file : NULL, settings.output_delay_ms,
        can_measure ? can_measure() : 1);
    if (!dialog) return 0;
    gDialog = dialog;
    gEvents = events;
    gCanMeasure = can_measure;
    while (item != kOK && item != kCancel) {
        ab_modal_dialog(Events, kDelayField, ab_prefs_delay_accepts, &item);
        if (item == kDelayField) {
            ShowOK(dialog);
        } else if (item == kMeasure) {
            short ms;
            if (ab_measure_window_run(events, busy, &ms)) {
                char text[8];
                snprintf(text, sizeof(text), "%d", ms);
                SetText(dialog, kDelayField, kControlEditTextTextTag, text);
                SelectDialogItemText(dialog, kDelayField, 0, 32767);
                {
                    ControlHandle field;
                    if (GetDialogItemAsControl(dialog, kDelayField, &field) == noErr) Draw1Control(field);
                }
                ShowOK(dialog);
            }
        } else if (item == kChoose) {
            ChooseFile(events);
            ShowState(dialog);
        } else if (item == kLogBox) {
            gEnabled = !gEnabled;
            ShowState(dialog);
        }
    }
    gDialog = NULL;
    if (item == kOK) {
        char text[8];
        ab_modal_field_text(dialog, kDelayField, text, sizeof(text));
        settings.output_delay_ms = (short)atoi(text);
    }
    DisposeDialog(dialog);
    if (item == kCancel) return 0;
    /* The default file is made only once logging is on: an alias needs a file. */
    if (gEnabled) {
        OSErr err = FSpCreate(&gFile, 'ttxt', 'TEXT', smSystemScript);
        if (err != noErr && err != dupFNErr) gEnabled = 0;
    }
    if (gEnabled || gChosen) ab_prefs_set_log_file(&gFile);
    settings.log_enabled = gEnabled;
    ab_prefs_set_settings(&settings);
    return 1;
}
