#ifndef AIRBEIGE_ABOUT_H
#define AIRBEIGE_ABOUT_H

#include <stddef.h>
#include <Dialogs.h>
#include "modal.h"

/* The About box. The licences are in the "AirBeige Acknowledgements"
   document shipped beside the application. Task time only. */

/* Shows About AirBeige until OK. Events the dialog leaves to the
   application go to events. */
void ab_about_run(ab_modal_events events);

/* The dialog, made and drawn but not run: for tests that look at it.
   Dispose with DisposeDialog. */
DialogRef ab_about_create(void);

/* The room, in pixels, between the About box's tightest line, measured in
   the font it is drawn in, and the right edge of its text area; that line
   goes into tightest. For tests. */
short ab_about_spare(DialogRef dialog, char *tightest, size_t cap);

#endif
