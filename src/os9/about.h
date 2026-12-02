#ifndef AIRBEIGE_ABOUT_H
#define AIRBEIGE_ABOUT_H

#include <Dialogs.h>

/* The About box and the Acknowledgements window it opens. Task time only. */

/* Shows About AirBeige until OK; Acknowledgements… opens the licences. */
void ab_about_run(void);

/* The dialogs, made and drawn but not run: for tests that look at them.
   Dispose with DisposeDialog. */
DialogRef ab_about_create(void);
DialogRef ab_acknowledgements_create(void);

#endif
