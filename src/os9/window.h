#ifndef AIRBEIGE_WINDOW_H
#define AIRBEIGE_WINDOW_H

#include <stddef.h>
#include <Events.h>
#include <Files.h>
#include <MacWindows.h>
#include "modal.h"

/* AirBeige's one window. It shows what the application gives it, either
   asking for the AirPort Express key (a drop well and Choose File…) or the
   receiver's status. It knows nothing about AirPlay: a key file chosen goes
   to the application's handler, and one dropped waits for the application
   to take it. Task time only. */

typedef enum { AB_VIEW_KEY, AB_VIEW_STATUS } ab_view_mode;

typedef enum { AB_LAMP_NONE, AB_LAMP_IDLE, AB_LAMP_PLAYING } ab_lamp;

#define AB_VIEW_ROWS 6

typedef struct {
    ab_view_mode mode;
    char name[64];       /* status: the name senders see */
    char status[128];    /* status: the status line */
    ab_lamp lamp;
    char volume[32];     /* status: "Volume -20 dB", or "" for no volume row */
    short volume_level;  /* 0..256, the meter */
    int details_open;    /* the Details triangle */
    int rows;            /* Details lines, each a label and a value */
    char label[AB_VIEW_ROWS][24];
    char value[AB_VIEW_ROWS][48];
} ab_view;

/* Called with the file the user chose. */
typedef void (*ab_key_file_handler)(const FSSpec *file);

/* Opens the window at top, left (global coordinates; 0, 0 or off every
   screen: the default place). Returns NULL if it could not. */
WindowRef ab_window_open(short top, short left, const ab_view *view, ab_key_file_handler handler);
void ab_window_close(void);

/* Shows view, redrawing only if it changed. */
void ab_window_set_view(const ab_view *view);

/* Event routing from the application's loop. */
int ab_window_is(WindowRef w);
void ab_window_update(void);
void ab_window_activate(int active);
void ab_window_click(const EventRecord *e, ab_modal_events events);

/* The close box and File › Close Window hide the window; Window › AirBeige
   Status shows it again, in front. */
void ab_window_hide(void);
void ab_window_show(void);
int ab_window_visible(void);

/* The file last dropped on the drop well, once: 1 and the file, or 0. It is
   kept rather than handled during the drop, so the Finder is not held up. */
int ab_window_take_drop(FSSpec *file);

/* Shows the Open dialog and gives the chosen file to the handler. Events
   the dialog leaves to the application go to events. */
void ab_window_choose_file(ab_modal_events events);

/* Whether the user has the Details triangle open (it toggles on a click). */
int ab_window_details_open(void);

/* The room, in pixels, between the window's tightest line of text and the
   edge of the space it may fill, measured in the font it is drawn in; that
   line goes into tightest. In the key window Choose File…'s label counts,
   inside its button. For tests. */
short ab_window_spare(char *tightest, size_t cap);

/* Balloon Help for the window's part at where (global): its balloon's index
   in 'STR#' 129 and, in hot, the part's rectangle (global), or 0 where the
   window has no balloon. */
short ab_window_help(Point where, Rect *hot);

/* Called from the event loop with the mouse's place (global): while Balloon
   Help is on and the window is in front, shows the balloon for the part
   under it, tipped as the dialogs' balloons are, 6 pixels inside the part's
   right edge, so it hangs clear of the part; removes it as the mouse leaves. */
void ab_window_balloon(Point where);

/* The window's top left in global coordinates, for the preferences. */
void ab_window_position(short *top, short *left);

#endif
