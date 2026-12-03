#ifndef AIRBEIGE_MODAL_H
#define AIRBEIGE_MODAL_H

#include <Dialogs.h>
#include <Events.h>
#include <Navigation.h>

/* Dialogs, alerts and Navigation Services' dialogs run loops of their own
   until they close. Each takes the application's handler, which sees every
   event such a loop gets: null events, for the receiver's idle work, and
   update events, for AirBeige's window behind. Task time only. */
typedef void (*ab_modal_events)(const EventRecord *e);

/* ModalDialog for the frontmost dialog, with Return, Enter, Escape and
   Command-period handled as the standard filter handles them. */
void ab_modal_dialog(ab_modal_events events, DialogItemIndex *item);

/* A standard alert of type, with an OK button; explanation may be "". */
void ab_modal_alert(AlertType type, const char *error, const char *explanation, ab_modal_events events);

/* The event callback to give NavGetFile or NavPutFile, for one call at a time. */
NavEventUPP ab_modal_nav(ab_modal_events events);

#endif
