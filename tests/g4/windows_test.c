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
#include <Timer.h>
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

/* Stands in for the application while a dialog runs its own loop: counts
   the idle time the loop passes on, draws the window when asked, and after
   30 null events captures the front window, if asked to, and presses
   gKey: Escape for a dialog with Cancel, Return for an alert with only OK. */
#define KEY_ESCAPE 0x351B  /* key code 0x35, character 0x1B */
#define KEY_RETURN 0x240D  /* key code 0x24, character 0x0D */
static int gNulls, gUpdates;
static long gKey = KEY_ESCAPE;
static const char *gShot;
static volatile int gEscaped;

static void Escape(void)
{
	if (gEscaped) return;
	gEscaped = 1;
	PostEvent(keyDown, gKey);
}

static void TestEvents(const EventRecord *e)
{
	if (e->what == nullEvent) gNulls++;
	else if (e->what == updateEvt && ab_window_is((WindowRef)e->message)) {
		gUpdates++;
		ab_window_update();
	}
	if (gNulls >= 30) {
		if (gShot) {
			Check(ab_snapshot(gOut, gShot, FrontWindow()), gShot);
			gShot = NULL;
		}
		Escape();
	}
}

/* A watchdog presses Escape 10 seconds after a dialog opens, even if the
   dialog passes nothing on, so a broken loop fails the checks instead of
   leaving the G4 waiting for a person. It runs at interrupt time, as the
   keyboard driver does when it posts a key. */
static TMTask gWatchdog;

static pascal void Watchdog(TMTaskPtr task)
{
	(void)task;
	Escape();
}

/* Readies TestEvents for one dialog, with w needing a redraw behind it. */
static void Expect(WindowRef w)
{
	static TimerUPP upp;
	GrafPtr saved;
	gNulls = gUpdates = gEscaped = 0;
	GetPort(&saved);
	SetPort((GrafPtr)w);
	InvalRect(&w->portRect);
	SetPort(saved);
	if (!upp) upp = NewTimerUPP(Watchdog);
	memset(&gWatchdog, 0, sizeof(gWatchdog));
	gWatchdog.tmAddr = upp;
	InsTime((QElemPtr)&gWatchdog);
	PrimeTime((QElemPtr)&gWatchdog, 10000);
}

static void Done(void)
{
	RmvTime((QElemPtr)&gWatchdog);
}

/* Whether a key closes dialog with OK, as ModalDialog would see it: every
   loop that runs a dialog hands keys to the standard filter. Key events
   carry btnState while the mouse button is up. */
static int ClosesWith(DialogRef dialog, unsigned char c, short key, EventModifiers modifiers)
{
	EventRecord e;
	DialogItemIndex item = 0;
	memset(&e, 0, sizeof(e));
	e.what = keyDown;
	e.message = ((long)key << 8) | c;
	e.modifiers = modifiers | btnState;
	e.when = TickCount();
	return StdFilterProc(dialog, &e, &item) && item == 1;
}

/* Escape and Command-period close a box that has only OK, which loses nothing.
   The period is the keypad's: the filter reads the character the key makes,
   and the main keyboard's period key is not "." in every layout. */
static void EscapeCloses(DialogRef dialog, const char *name)
{
	char what[96];
	snprintf(what, sizeof(what), "Escape closes %s", name);
	Check(ClosesWith(dialog, 0x1B, 0x35, 0), what);
	snprintf(what, sizeof(what), "Command-period closes %s", name);
	Check(ClosesWith(dialog, '.', 0x41, cmdKey), what);
}

/* Whether Preferences' Choose… can be clicked: it only picks where the log
   goes, so it is dimmed while logging is off, as the location is. */
static int ChooseActive(DialogRef prefs)
{
	ControlHandle choose;
	return GetDialogItemAsControl(prefs, 5, &choose) == noErr && (**choose).contrlHilite != 255;
}

/* The visible control showing a level out of 256, the volume meter: its
   value, or -1 if none is shown. */
static short Meter(WindowRef w)
{
	ControlHandle c;
	for (c = (ControlHandle)((WindowPeek)w)->controlList; c; c = (**c).nextControl)
		if ((**c).contrlVis && (**c).contrlMax == 256) return (**c).contrlValue;
	return -1;
}

/* Every line the window draws fits its space with room to grow, as button
   labels must: a line that is too long runs into the frame, or into the
   next column, unnoticed. */
static void WindowTextFits(const char *state)
{
	char line[128], what[200];
	short spare = ab_window_spare(line, sizeof(line));
	snprintf(what, sizeof(what), "%s: every line has 24 pixels to spare (tightest: \"%s\", %d)", state, line, spare);
	Check(spare >= 24, what);
}

/* The balloon the window shows at its local point h, v. */
static short HelpAt(WindowRef w, short h, short v)
{
	Point p;
	Rect hot;
	GrafPtr saved;
	p.h = h;
	p.v = v;
	GetPort(&saved);
	SetPort((GrafPtr)w);
	LocalToGlobal(&p);
	SetPort(saved);
	return ab_window_help(p, &hot);
}

/* A dialog finds its balloons through the help item at the end of its items. */
static void DialogHelp(DialogRef dialog, short id, const char *name)
{
	DialogItemType type;
	Handle h;
	Rect r;
	char what[96];
	GetDialogItem(dialog, CountDITL(dialog), &type, &h, &r);
	snprintf(what, sizeof(what), "%s has Balloon Help", name);
	Check((type & 0x7F) == kHelpDialogItem && GetResource('hdlg', id) != NULL, what);
}

static short Height(WindowRef w)
{
	return (short)(w->portRect.bottom - w->portRect.top);
}

int main(void)
{
	ab_view view;
	WindowRef w;
	short key_height;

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
	WindowTextFits("key");
	Check(HelpAt(w, 188, 106) == kHelpDrop && HelpAt(w, 306, 180) == kHelpChoose && HelpAt(w, 100, 20) == 0,
		"the key window's drop well and Choose File\xC9 have their own balloons");
	key_height = Height(w);

	{
		/* A refused file gets a stop alert, as the application words it. */
		char error[256], explanation[256];
		ab_string(kStrErrNotPem, "notes.txt", NULL, error, sizeof(error));
		ab_string(kStrErrNotPemHint, NULL, NULL, explanation, sizeof(explanation));
		Expect(w);
		gKey = KEY_RETURN;
		gShot = "alert-refused";
		ab_modal_alert(kAlertStopAlert, error, explanation, TestEvents);
		Done();
		gKey = KEY_ESCAPE;
		Check(gNulls >= 30, "idle time reaches the application while an alert is open");
		Check(gUpdates > 0, "and so does the window's redraw");
		Check(Height(w) == key_height, "the key window keeps its size");

		/* A key that could not be kept: a caution, and what to do about it. */
		ab_string(kStrErrSave, NULL, "-34", error, sizeof(error));
		ab_string(kStrErrSaveHint, NULL, NULL, explanation, sizeof(explanation));
		Check(strstr(explanation, "free space") != NULL, "the key-saving alert says what to check");
		Expect(w);
		gKey = KEY_RETURN;
		gShot = "alert-save";
		ab_modal_alert(kAlertCautionAlert, error, explanation, TestEvents);
		Done();
		gKey = KEY_ESCAPE;
	}

	memset(&view, 0, sizeof(view));
	view.mode = AB_VIEW_STATUS;
	strcpy(view.name, "Media G4");
	ab_string(kStrReady, NULL, NULL, view.status, sizeof(view.status));
	view.lamp = AB_LAMP_IDLE;
	ab_window_set_view(&view);
	Show("status-ready", w);
	WindowTextFits("status-ready");
	Check(Height(w) < key_height, "the status window is smaller than the key window");

	ab_string(kStrPlaying, "192.0.2.220", NULL, view.status, sizeof(view.status));
	view.lamp = AB_LAMP_PLAYING;
	ab_window_set_view(&view);
	Show("status-playing", w);
	WindowTextFits("status-playing");
	Check(Meter(w) == -1, "no volume meter before the sender sets a volume");

	/* The close box hides AirBeige's only window; the Window menu must bring it back. */
	ab_window_hide();
	Check(!((WindowPeek)w)->visible, "closing hides the window");
	ab_window_show();
	Check(((WindowPeek)w)->visible && FrontWindow() == w, "Window \xC4 AirBeige Status shows it again, in front");

	/* The receiver's idle work runs from these events, so a dialog must pass
	   them on for as long as it is open, and the window's redraw with them. */
	Expect(w);
	ab_window_choose_file(TestEvents);
	Done();
	Check(gNulls >= 30, "idle time reaches the application while the Open dialog is open");
	Check(gUpdates > 0, "and so does the window's redraw");
	Expect(w);
	{
		int result = ab_prefs_window_run(TestEvents);
		Done();
		Check(result == 0, "Escape cancels Preferences");
	}
	Check(gNulls >= 30, "idle time reaches the application while Preferences is open");
	Check(gUpdates > 0, "and so does the window's redraw");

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
		Check(Meter(w) == 26, "the volume meter shows the sender's level");
		closed_height = Height(w);
		view.details_open = 1;
		ab_window_set_view(&view);
		Show("status-details", w);
		WindowTextFits("status-details");
		Check(HelpAt(w, 70, 30) == kHelpStatus && HelpAt(w, 200, 75) == kHelpVolume
			&& HelpAt(w, 40, 96) == kHelpDetailsHide && HelpAt(w, 150, 140) == kHelpDetails,
			"each part of the status window has its own balloon");
		Check(Height(w) > closed_height + AB_VIEW_ROWS * 14, "opening Details makes room for every line");
		view.details_open = 0;
		ab_window_set_view(&view);
		Check(Height(w) == closed_height, "closing Details gives the room back");

		/* The longest each line gets in use: a File Sharing name of 30
		   characters (31 is the most), the status with no network, and the
		   Details of a three-hour session with losses. */
		strcpy(view.name, "Andrey Subbotin\xD5s Power Mac G4");
		ab_string(kStrNoNetwork, NULL, NULL, view.status, sizeof(view.status));
		view.lamp = AB_LAMP_NONE;
		ab_string(kStrPacketsLate, "1,350,000", "1,250", view.value[1], sizeof(view.value[0]));
		strcpy(view.value[2], "within 15 ms of the sender");
		strcpy(view.value[3], "180 min 59 s");
		strcpy(view.value[4], "1250 \xB5s a packet");
		view.details_open = 1;
		ab_window_set_view(&view);
		Show("status-longest", w);
		WindowTextFits("status at its longest");
		ab_string(kStrPacketsLost, "1,350,000", "1,250", view.value[1], sizeof(view.value[0]));
		ab_window_set_view(&view);
		WindowTextFits("status with losses");
	}

	ab_window_close();
	MenusMatch();
	{
		short id, i, empty = 0;
		Str255 s;
		for (id = 128; id <= 131; id++)
			Check(GetResource('hmnu', id) != NULL, id == 128 ? "the Apple menu has Balloon Help" : id == 129 ? "the File menu has Balloon Help"
				: id == 130 ? "the Edit menu has Balloon Help" : "the Window menu has Balloon Help");
		for (i = kHelpDrop; i <= kHelpDetails; i++) {
			GetIndString(s, 129, i);
			if (!s[0]) empty++;
		}
		Check(empty == 0, "every window balloon has its text");
	}

	{
		DialogRef about = ab_about_create(), licences;
		Handle text = GetResource('TEXT', 128);
		Check(about != NULL, "the About box opens");
		if (about) {
			DialogItemType type;
			Handle h;
			Rect ok, text;
			GetDialogItem(about, 3, &type, &h, &text);
			GetDialogItem(about, 1, &type, &h, &ok);
			Check(ok.top - text.bottom >= 16, "the text keeps at least 16 pixels clear of the buttons");
			ButtonsFit(about, "About");
			EscapeCloses(about, "About");
			DialogHelp(about, 129, "About");
			{
				/* Each line drawn beside the icon must fit its text area with
				   room to grow, as button labels must: nothing stops an
				   overlong line at the area's edge, only at the window's. */
				char line[128], what[200];
				short spare = ab_about_spare(about, line, sizeof(line));
				snprintf(what, sizeof(what), "About: every line has 24 pixels to spare (tightest: \"%s\", %d)", line, spare);
				Check(spare >= 24, what);
			}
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
			EscapeCloses(licences, "Acknowledgements");
			DialogHelp(licences, 130, "Acknowledgements");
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
			DialogHelp(prefs, 131, "Preferences");
			Check(ChooseActive(prefs), "with logging on, Choose\xC9 can be clicked");
			DrawDialog(prefs);
			Show("preferences", GetDialogWindow(prefs));
			DisposeDialog(prefs);
		}
		prefs = ab_prefs_window_create(0, NULL);
		if (prefs) {
			Check(!ChooseActive(prefs), "with logging off, Choose\xC9 is dimmed");
			DrawDialog(prefs);
			Show("preferences-off", GetDialogWindow(prefs));
			DisposeDialog(prefs);
		}
	}

	fprintf(gOut, gFailures ? "FAILED: %d failures\n" : "PASSED: %d failures\n", gFailures);
	fclose(gOut);
	return 0;
}
