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

/* One turn of the About box's ModalDialog: the item the user chose
   (1 OK, 2 Acknowledgements…, 4 the link). Run calls it in a loop; tests
   post events and call it once. */
enum { AB_ABOUT_OK = 1, AB_ABOUT_ACKNOWLEDGEMENTS = 2, AB_ABOUT_LINK = 4 };
DialogItemIndex ab_about_next_item(DialogRef about);

#endif
