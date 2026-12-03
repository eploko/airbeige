#include "modal.h"

#include <string.h>
#include "strings.h"

/* The handler of the innermost loop running now: a loop can run inside
   another (an alert over a dialog), so each call restores the one it replaced. */
static ab_modal_events gEvents;
static ModalFilterUPP gFilter;
static NavEventUPP gNav;

static pascal Boolean Filter(DialogRef dialog, EventRecord *e, DialogItemIndex *item)
{
	gEvents(e);
	return StdFilterProc(dialog, e, item);
}

static pascal void Nav(NavEventCallbackMessage message, NavCBRecPtr params, void *context)
{
	(void)context;
	if (message == kNavCBEvent) gEvents(params->eventData.eventDataParms.event);
}

void ab_modal_dialog(ab_modal_events events, DialogItemIndex *item)
{
	ab_modal_events outer = gEvents;
	if (!gFilter) gFilter = NewModalFilterUPP(Filter);
	gEvents = events;
	ModalDialog(gFilter, item);
	gEvents = outer;
}

void ab_modal_alert(AlertType type, const char *error, const char *explanation, ab_modal_events events)
{
	AlertStdAlertParamRec params;
	Str255 e, x;
	DialogItemIndex item;
	ab_modal_events outer = gEvents;
	if (!gFilter) gFilter = NewModalFilterUPP(Filter);
	ab_pstring(error, e);
	ab_pstring(explanation, x);
	memset(&params, 0, sizeof(params));
	params.filterProc = gFilter;
	params.defaultText = (ConstStringPtr)kAlertDefaultOKText;
	params.defaultButton = kAlertStdAlertOKButton;
	params.position = kWindowDefaultPosition;
	gEvents = events;
	StandardAlert(type, e, x[0] ? x : NULL, &params, &item);
	gEvents = outer;
}

NavEventUPP ab_modal_nav(ab_modal_events events)
{
	if (!gNav) gNav = NewNavEventUPP(Nav);
	gEvents = events;
	return gNav;
}
