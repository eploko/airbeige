#include "prefs_window.h"

#include <string.h>
#include <Appearance.h>
#include <Controls.h>
#include <Navigation.h>
#include <Script.h>
#include <TextUtils.h>
#include "prefs.h"
#include "strings.h"

enum { kOK = 1, kCancel = 2, kLogBox = 3, kPathArea = 4, kChoose = 5 };

/* The dialog's state between the user's clicks. */
static int gEnabled;
static int gHaveFile;
static FSSpec gFile;
static UserItemUPP gDrawUPP;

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

static pascal void DrawPath(DialogRef dialog, DialogItemIndex item)
{
	DialogItemType type;
	Handle h;
	Rect r;
	char path[256];
	RGBColor white = { 0xFFFF, 0xFFFF, 0xFFFF }, black = { 0, 0, 0 };
	GetDialogItem(dialog, item, &type, &h, &r);
	RGBForeColor(&white);
	PaintRect(&r);
	RGBForeColor(&black);
	DrawThemeEditTextFrame(&r, kThemeStateActive);
	UseThemeFont(kThemeSystemFont, smSystemScript);
	if (gHaveFile) {
		ab_full_path(&gFile, (short)(r.right - r.left - 8), path, sizeof(path));
		MoveTo((short)(r.left + 4), (short)(r.bottom - 5));
		DrawText(path, 0, (short)strlen(path));
	}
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

static void ShowState(DialogRef dialog)
{
	ControlHandle box;
	DialogItemType type;
	Handle h;
	Rect r;
	GrafPtr saved;
	if (GetDialogItemAsControl(dialog, kLogBox, &box) == noErr) SetControlValue(box, gEnabled ? 1 : 0);
	GetDialogItem(dialog, kPathArea, &type, &h, &r);
	GetPort(&saved);
	SetPort((GrafPtr)GetDialogPort(dialog));
	InvalRect(&r);
	SetPort(saved);
}

DialogRef ab_prefs_window_create(int log_enabled, const FSSpec *file)
{
	DialogRef dialog = GetNewDialog(131, NULL, (WindowRef)-1);
	DialogItemType type;
	Handle h;
	Rect r;
	Str255 title;
	char s[64];
	if (!dialog) return NULL;
	gEnabled = log_enabled;
	gHaveFile = file != NULL;
	if (file) gFile = *file;
	ab_string(kStrTitlePrefs, NULL, NULL, s, sizeof(s));
	ab_pstring(s, title);
	SetWTitle(GetDialogWindow(dialog), title);
	SetTitle(dialog, kLogBox, kStrPrefsLog);
	SetTitle(dialog, kChoose, kStrPrefsChoose);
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
			gHaveFile = 1;
			chosen = 1;
		}
		NavCompleteSave(&reply, kNavTranslateInPlace);
	}
	NavDisposeReply(&reply);
	return chosen;
}

int ab_prefs_window_run(ab_modal_events events)
{
	ab_settings settings;
	FSSpec file;
	int have = ab_prefs_log_file(&file);
	DialogRef dialog;
	DialogItemIndex item = 0;

	ab_prefs_settings(&settings);
	dialog = ab_prefs_window_create(settings.log_enabled && have, have ? &file : NULL);
	if (!dialog) return 0;
	while (item != kOK && item != kCancel) {
		ab_modal_dialog(events, &item);
		if (item == kChoose) {
			if (ChooseFile(events)) gEnabled = 1;
			ShowState(dialog);
		} else if (item == kLogBox) {
			/* Logging needs somewhere to write: ask first if nothing is chosen. */
			if (!gEnabled && !gHaveFile && !ChooseFile(events)) {
				ShowState(dialog);
				continue;
			}
			gEnabled = !gEnabled;
			ShowState(dialog);
		}
	}
	DisposeDialog(dialog);
	if (item == kCancel) return 0;
	if (gHaveFile) ab_prefs_set_log_file(&gFile);
	settings.log_enabled = gEnabled && gHaveFile;
	ab_prefs_set_settings(&settings);
	return 1;
}
