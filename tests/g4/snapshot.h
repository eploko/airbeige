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

#endif
