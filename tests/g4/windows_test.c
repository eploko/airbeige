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

	ab_window_close();
	fprintf(gOut, gFailures ? "FAILED: %d failures\n" : "PASSED: %d failures\n", gFailures);
	fclose(gOut);
	return 0;
}
