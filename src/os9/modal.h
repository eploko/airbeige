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

/* Whether a dialog's text field may hold text (len bytes, not terminated):
   the field's whole text as a key or a paste would leave it. */
typedef int (*ab_modal_accepts)(const char *text, long len);

/* ModalDialog for the frontmost dialog, with Return, Enter, Escape and ⌘.
   handled as the standard filter handles them, except that Return and
   Enter do nothing while the default button is dimmed.

   The menu bar works while the dialog is open: File and Window are dimmed,
   as is About; Edit's Cut, Copy, Paste and Clear act on the text field item
   field (0: the dialog has none), by menu or by ⌘X, ⌘C and ⌘V (Clear
   has no key). Undo stays dimmed: a field in a dialog keeps no undo. After
   an Edit command item is field, so the caller can look at the text again.

   With accepts (NULL: anything goes), typing or pasting that would leave the
   field holding text it refuses beeps and changes nothing. */
void ab_modal_dialog(ab_modal_events events, DialogItemIndex field, ab_modal_accepts accepts, DialogItemIndex *item);

/* A standard alert of type, with an OK button; explanation may be "". */
void ab_modal_alert(AlertType type, const char *error, const char *explanation, ab_modal_events events);

/* The event callback to give NavGetFile or NavPutFile, for one call at a time. */
NavEventUPP ab_modal_nav(ab_modal_events events);

/* A text field's text, cut short at cap - 1 bytes, NUL-terminated. */
void ab_modal_field_text(DialogRef dialog, DialogItemIndex field, char *out, long cap);

#endif
