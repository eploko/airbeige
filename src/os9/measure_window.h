#ifndef AIRBEIGE_MEASURE_WINDOW_H
#define AIRBEIGE_MEASURE_WINDOW_H

#include <stddef.h>
#include <Dialogs.h>
#include "measure.h"
#include "modal.h"

/* Preferences' Measure…: the Measure Output Delay dialog, over Preferences.
   It says how to connect the cable, lets the user pick the input, measures
   (measure.c, holding the Mac for about 10 seconds with a progress bar and
   Stop), and offers the result. Task time only. */

/* Runs the dialog. Returns 1 with the measured delay in *delay_ms, rounded
   to whole milliseconds and kept within 0..999, when the user chooses to use
   it; 0 if the dialog is closed without. busy (NULL: none) is called with 1
   when the dialog opens and 0 when it closes, so senders can be turned away
   meanwhile. */
int ab_measure_window_run(ab_modal_events events, void (*busy)(int on), short *delay_ms);

/* For tests: the dialog made and drawn as it looks before measuring
   (result NULL), while measuring (measuring 1, half done), or after a
   measurement with result, but not run. Dispose with ab_measure_window_dispose. */
DialogRef ab_measure_window_create(const ab_measure_sources *sources, const ab_measure_result *result, int measuring);
void ab_measure_window_dispose(DialogRef dialog);

/* The fewest pixels left under the dialog's text in its area, and the
   paragraph that ends lowest: the text must keep room to grow. */
short ab_measure_window_spare(DialogRef dialog, char *paragraph, size_t cap);

#endif
