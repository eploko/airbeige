/* Draws AirBeige's window in each of its states on the G4's screen and sends
   back what the screen shows (tests/g4/snapshot.c), so the drawing can be
   checked without being in front of the G4. Also checks the window's sizes
   follow its states. Reports to "out". */
#include <stdio.h>
#include <string.h>
#include <Appearance.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <Menus.h>
#include <Resources.h>
#include "about.h"
#include "prefs_window.h"
#include "snapshot.h"
#include "strings.h"
#include "window.h"

static FILE *gOut;
static int gFailures;

static void Check(int ok, const char *what)
{
	fprintf(gOut, "%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) gFailures++;
}

static void NoFile(const FSSpec *file)
{
	(void)file;
}

/* Lets the Window Manager and the window draw, then copies it. */
static void Show(const char *name, WindowRef w)
{
	EventRecord e;
	unsigned long start = TickCount();
	while (TickCount() - start < 30) {
		if (WaitNextEvent(everyEvent, &e, 1, NULL) && e.what == updateEvt && ab_window_is((WindowRef)e.message))
			ab_window_update();
	}
	Check(ab_snapshot(gOut, name, w), name);
}

static int Find(const char *text, long len, const char *what)
{
	long n = (long)strlen(what), i;
	for (i = 0; i + n <= len; i++)
		if (memcmp(text + i, what, (size_t)n) == 0) return 1;
	return 0;
}

/* Every titled button leaves room around its label: Platinum buttons draw
   their rounded ends inside the bounds, so a label needs about 12 pixels
   clear on each side or it touches them. */
static void ButtonsFit(DialogRef dialog, const char *name)
{
	short i, n = CountDITL(dialog), worst = 999;
	char what[128], first[64] = "";
	GrafPtr saved;
	GetPort(&saved);
	SetPort((GrafPtr)GetDialogPort(dialog));
	UseThemeFont(kThemeSystemFont, smSystemScript);
	for (i = 1; i <= n; i++) {
		ControlHandle c;
		short room;
		if (GetDialogItemAsControl(dialog, i, &c) != noErr || !(**c).contrlTitle[0]) continue;
		room = (short)((**c).contrlRect.right - (**c).contrlRect.left - StringWidth((**c).contrlTitle));
		if (room < worst) {
			worst = room;
			memcpy(first, (**c).contrlTitle + 1, (**c).contrlTitle[0]);
			first[(**c).contrlTitle[0]] = 0;
		}
	}
	SetPort(saved);
	snprintf(what, sizeof(what), "%s: every button label has 24 pixels to spare (tightest: \"%s\", %d)", name, first, worst);
	Check(worst >= 24, what);
}

/* In every menu, separators are disabled and every other item enabled in the
   resource; the application then dims items by state. */
static void MenusMatch(void)
{
	short id, i;
	char what[160];
	for (id = 128; id <= 131; id++) {
		MenuHandle m = GetMenu(id);
		int ok = m != NULL;
		what[0] = 0;
		for (i = 1; m && i <= CountMItems(m); i++) {
			Str255 text;
			int separator, enabled;
			GetMenuItemText(m, i, text);
			separator = text[0] == 1 && text[1] == '-';
			enabled = ((**m).enableFlags & (1L << i)) != 0;
			if (enabled == separator) {
				ok = 0;
				snprintf(what, sizeof(what), "item %d (\"%.*s\") is %s", i, text[0], text + 1, enabled ? "enabled" : "disabled");
				break;
			}
		}
		{
			char line[200];
			snprintf(line, sizeof(line), "menu %d enables every item but separators%s%s", id, what[0] ? ": " : "", what);
			Check(ok, line);
		}
	}
}

static short Height(WindowRef w)
{
	return (short)(w->portRect.bottom - w->portRect.top);
}

int main(void)
{
	ab_view view;
	WindowRef w;
	short key_height, error_height;

	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(NULL);
	InitCursor();
	RegisterAppearanceClient();
	gOut = fopen("out", "w");
	if (!gOut) return 1;

	memset(&view, 0, sizeof(view));
	view.mode = AB_VIEW_KEY;
	w = ab_window_open(80, 60, &view, NoFile);
	Check(w != NULL, "the window opens");
	if (!w) return 0;
	SelectWindow(w);
	Show("key", w);
	key_height = Height(w);

	ab_string(kStrErrNotPem, "notes.txt", NULL, view.message, sizeof(view.message));
	ab_window_set_view(&view);
	Show("key-refused", w);
	error_height = Height(w);
	Check(error_height > key_height, "the window grows to show why a file was refused");

	memset(&view, 0, sizeof(view));
	view.mode = AB_VIEW_STATUS;
	strcpy(view.name, "Media G4");
	ab_string(kStrReady, NULL, NULL, view.status, sizeof(view.status));
	view.lamp = AB_LAMP_IDLE;
	ab_window_set_view(&view);
	Show("status-ready", w);
	Check(Height(w) < key_height, "the status window is smaller than the key window");

	ab_string(kStrPlaying, "192.0.2.220", NULL, view.status, sizeof(view.status));
	view.lamp = AB_LAMP_PLAYING;
	ab_window_set_view(&view);
	Show("status-playing", w);

	/* The close box hides AirBeige's only window; the Window menu must bring it back. */
	ab_window_hide();
	Check(!((WindowPeek)w)->visible, "closing hides the window");
	ab_window_show();
	Check(((WindowPeek)w)->visible && FrontWindow() == w, "Window \xC4 AirBeige Status shows it again, in front");

	{
		/* Today's real figures, as the application formats them. */
		static const char *const values[AB_VIEW_ROWS] = {
			"192.0.2.149", "24,778, 2 late, all recovered", "within 3 ms of the sender",
			"3 min 19 s", "112 \xB5s a packet", "AirPlay 1005" };
		static const short labels[AB_VIEW_ROWS] = {
			kStrAddress, kStrPackets, kStrTiming, kStrPlayingFor, kStrDecoding, kStrSender };
		short closed_height, i;
		ab_string(kStrVolume, "\xD0" "20", NULL, view.volume, sizeof(view.volume));
		view.volume_level = 26;
		for (i = 0; i < AB_VIEW_ROWS; i++) {
			ab_string(labels[i], NULL, NULL, view.label[i], sizeof(view.label[0]));
			strcpy(view.value[i], values[i]);
		}
		view.rows = AB_VIEW_ROWS;
		ab_window_set_view(&view);
		Show("status-volume", w);
		closed_height = Height(w);
		view.details_open = 1;
		ab_window_set_view(&view);
		Show("status-details", w);
		Check(Height(w) > closed_height + AB_VIEW_ROWS * 14, "opening Details makes room for every line");
		view.details_open = 0;
		ab_window_set_view(&view);
		Check(Height(w) == closed_height, "closing Details gives the room back");
	}

	ab_window_close();
	MenusMatch();

	{
		DialogRef about = ab_about_create(), licences;
		Handle text = GetResource('TEXT', 128);
		Check(about != NULL, "the About box opens");
		if (about) {
			DialogItemType type;
			Handle h;
			Rect link, ok, text;
			char url[128];
			GetDialogItem(about, 3, &type, &h, &text);
			GetDialogItem(about, 4, &type, &h, &link);
			GetDialogItem(about, 1, &type, &h, &ok);
			ab_string(kStrProjectUrl, NULL, NULL, url, sizeof(url));
			SetPort((GrafPtr)GetDialogPort(about));
			UseThemeFont(kThemeSystemFont, smSystemScript);
			Check(link.right - link.left == TextWidth(url, 0, (short)strlen(url)) && link.bottom - link.top == 16,
				"the link's click area is exactly the drawn address");
			Check(ok.top - text.bottom >= 16, "the text keeps at least 16 pixels clear of the buttons");
			Check(link.top > text.top + 100 && link.bottom < text.bottom - 30, "the link sits between the credits and the licence lines");
			{
				/* A click on the link, as the Event Manager delivers it; Return
				   follows, so a dialog that ignores the click answers OK rather
				   than waiting for ever. */
				EvQElPtr queued;
				Point centre;
				DialogItemIndex hit;
				centre.h = (short)((link.left + link.right) / 2);
				centre.v = (short)((link.top + link.bottom) / 2);
				LocalToGlobal(&centre);
				FlushEvents(everyEvent, 0);
				if (PPostEvent(mouseDown, 0, &queued) == noErr) queued->evtQWhere = centre;
				if (PPostEvent(mouseUp, 0, &queued) == noErr) queued->evtQWhere = centre;
				PostEvent(keyDown, 0x0D);
				hit = ab_about_next_item(about);
				Check(hit == AB_ABOUT_LINK, "a click on the link is reported as the link");
				FlushEvents(everyEvent, 0);
				PostEvent(keyDown, 0x0D);
				Check(ab_about_next_item(about) == AB_ABOUT_OK, "Return still presses OK");
			}
			ButtonsFit(about, "About");
			DrawDialog(about);
			Show("about", GetDialogWindow(about));
			DisposeDialog(about);
		}
		Check(text && GetHandleSize(text) > 9000 && memcmp(*text, "AirBeige", 8) == 0,
			"the licences are built in, starting with AirBeige's own");
		if (text) {
			HLock(text);
			Check(Find(*text, GetHandleSize(text), "BearSSL") && Find(*text, GetHandleSize(text), "Apple Lossless Audio Codec")
				&& Find(*text, GetHandleSize(text), "mDNSResponder"), "and include BearSSL's, ALAC's and mDNSResponder's");
			HUnlock(text);
		}
		licences = ab_acknowledgements_create();
		Check(licences != NULL, "the Acknowledgements window opens");
		if (licences) {
			ButtonsFit(licences, "Acknowledgements");
			DrawDialog(licences);
			Show("acknowledgements", GetDialogWindow(licences));
			DisposeDialog(licences);
		}
	}

	{
		FSSpec file;
		char path[256];
		DialogRef prefs;
		FSMakeFSSpec(0, 0, (ConstStr255Param)"\pout", &file);
		ab_full_path(&file, 0, path, sizeof(path));
		fprintf(gOut, "path %s\n", path);
		Check(strlen(path) > 4 && strcmp(path + strlen(path) - 4, ":out") == 0 && strchr(path, ':') != strrchr(path, ':'),
			"a full path runs from the volume to the file");
		TextFont(systemFont);
		ab_full_path(&file, 60, path, sizeof(path));
		fprintf(gOut, "short path %s\n", path);
		Check(strchr(path, (char)0xC9) != NULL && TextWidth(path, 0, (short)strlen(path)) <= 60,
			"a long path is shortened in the middle to fit");
		prefs = ab_prefs_window_create(1, &file);
		Check(prefs != NULL, "the Preferences dialog opens");
		if (prefs) {
			ButtonsFit(prefs, "Preferences");
			DrawDialog(prefs);
			Show("preferences", GetDialogWindow(prefs));
			DisposeDialog(prefs);
		}
	}

	fprintf(gOut, gFailures ? "FAILED: %d failures\n" : "PASSED: %d failures\n", gFailures);
	fclose(gOut);
	return 0;
}
