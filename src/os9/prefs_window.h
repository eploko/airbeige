#ifndef AIRBEIGE_PREFS_WINDOW_H
#define AIRBEIGE_PREFS_WINDOW_H

#include <stddef.h>
#include <Dialogs.h>
#include <Files.h>
#include "modal.h"

/* Edit › Preferences…: whether to write a log, and where. Task time only. */

/* Runs the dialog. On OK the settings and the log file's alias are stored
   and 1 is returned, so the caller can apply them; Cancel returns 0 and
   stores nothing. Events the dialogs leave to the application go to events. */
int ab_prefs_window_run(ab_modal_events events);

/* The dialog made and drawn, showing log_enabled and file (NULL: none
   chosen, so "AirBeige Log" on the desktop), but not run: for tests.
   Dispose with DisposeDialog. */
DialogRef ab_prefs_window_create(int log_enabled, const FSSpec *file);

/* "Volume:Folder:File", shortened in the middle with an ellipsis if wider
   than width pixels in the current font (0: never). */
void ab_full_path(const FSSpec *file, short width, char *out, size_t cap);

#endif
