#ifndef AIRBEIGE_ABOUT_H
#define AIRBEIGE_ABOUT_H

#include <stddef.h>
#include <Dialogs.h>
#include "modal.h"

/* The About box and the Acknowledgements window it opens. Task time only. */

/* Shows About AirBeige until OK; Acknowledgements… opens the licences.
   Events the dialogs leave to the application go to events. */
void ab_about_run(ab_modal_events events);

/* The dialogs, made and drawn but not run: for tests that look at them.
   Dispose with DisposeDialog. */
DialogRef ab_about_create(void);
DialogRef ab_acknowledgements_create(void);

/* The room, in pixels, between the About box's tightest line, measured in
   the font it is drawn in, and the right edge of its text area; that line
   goes into tightest. For tests. */
short ab_about_spare(DialogRef dialog, char *tightest, size_t cap);

#endif
