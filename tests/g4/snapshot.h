#ifndef AIRBEIGE_SNAPSHOT_H
#define AIRBEIGE_SNAPSHOT_H

#include <stdio.h>
#include <MacWindows.h>

/* Copies a window as the screen shows it, frame and title bar included, and
   writes it to out as "SNAP <name> <width> <height>" and one line per row of
   run-length "<count>*<RRGGBB>" tokens; tools/snapshots_to_png.py turns them
   into PNG files. The window must be in front and wholly on screen. Returns 1
   if it was written. */
int ab_snapshot(FILE *out, const char *name, WindowRef window);

/* The same for any part of the main screen, in global coordinates: a
   dialog with the balloon it shows, which is a window of its own. */
int ab_snapshot_rect(FILE *out, const char *name, const Rect *global);

#endif
