#include "window.h"

#include <string.h>
#include <AppleEvents.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Drag.h>
#include <Folders.h>
#include <Icons.h>
#include <Navigation.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include "strings.h"

/* 16 pixels from the frame to the nearest ink on every side, as in every
   AirBeige window. */
#define WIDTH 344
#define MARGIN 16
#define WELL_TOP 54
#define WELL_HEIGHT 104
#define BUTTON_WIDTH 108
#define BUTTON_HEIGHT 20
#define MESSAGE_HEIGHT 50
#define STATUS_TOP 52        /* below the icon, name and status line */
#define VOLUME_HEIGHT 34
#define TRIANGLE_HEIGHT 20
#define ROW_HEIGHT 16
#define VALUE_LEFT 118

static WindowRef gWindow;
/* The volume meter is Appearance's relevance bar: a level, in the theme's
   colours, dimmed with the window. */
static ControlHandle gChoose, gTriangle, gMeter;
static ab_view gView;
static ab_key_file_handler gHandler;
static DragTrackingHandlerUPP gTrackUPP;
static DragReceiveHandlerUPP gReceiveUPP;
static int gHilited;

static short VolumeTop(void)
{
	return STATUS_TOP;
}

static short TriangleTop(const ab_view *v)
{
	return (short)(STATUS_TOP + (v->volume[0] ? VOLUME_HEIGHT : 0));
}

static short Height(const ab_view *v)
{
	if (v->mode == AB_VIEW_STATUS)
		return (short)(TriangleTop(v) + TRIANGLE_HEIGHT + (v->details_open && v->rows ? v->rows * ROW_HEIGHT + 4 : 0) + 10);
	return WELL_TOP + WELL_HEIGHT + 12 + (v->message[0] ? MESSAGE_HEIGHT + 10 : 0) + BUTTON_HEIGHT + MARGIN;
}

static void WellRect(Rect *r)
{
	SetRect(r, MARGIN, WELL_TOP, WIDTH - MARGIN, WELL_TOP + WELL_HEIGHT);
}

static void PlaceControls(void)
{
	short bottom = Height(&gView) - MARGIN;
	if (!gChoose || !gTriangle || !gMeter) return;
	if (gView.volume[0]) {
		MoveControl(gMeter, MARGIN + 44, (short)(VolumeTop() + 18));
		SetControlValue(gMeter, gView.volume_level);
		ShowControl(gMeter);
	} else {
		HideControl(gMeter);
	}
	if (gView.mode == AB_VIEW_KEY) {
		HideControl(gTriangle);
		MoveControl(gChoose, WIDTH - MARGIN - BUTTON_WIDTH, bottom - BUTTON_HEIGHT);
		ShowControl(gChoose);
	} else {
		HideControl(gChoose);
		MoveControl(gTriangle, MARGIN, (short)(TriangleTop(&gView) + 2));
		SetControlValue(gTriangle, gView.details_open ? 1 : 0);
		ShowControl(gTriangle);
	}
}

static void Text(const char *s, short left, short baseline)
{
	MoveTo(left, baseline);
	DrawText(s, 0, (short)strlen(s));
}

static void Centred(const char *s, short centre, short baseline)
{
	Text(s, (short)(centre - TextWidth(s, 0, (short)strlen(s)) / 2), baseline);
}

static void Wrapped(const char *s, short left, short top, short right, short bottom)
{
	Rect r;
	SetRect(&r, left, top, right, bottom);
	TETextBox(s, (long)strlen(s), &r, teFlushDefault);
}

static void Colour(unsigned short r, unsigned short g, unsigned short b)
{
	RGBColor c;
	c.red = r; c.green = g; c.blue = b;
	RGBForeColor(&c);
}

static void DrawKey(void)
{
	char s[256];
	Rect r, icon;
	IconRef doc;

	UseThemeFont(kThemeSystemFont, smSystemScript);
	ab_string(kStrFirstIntro, NULL, NULL, s, sizeof(s));
	Wrapped(s, MARGIN, 13, WIDTH - MARGIN, WELL_TOP - 4);

	WellRect(&r);
	Colour(0xEEEE, 0xEEEE, 0xEEEE);
	PaintRoundRect(&r, 12, 12);
	Colour(0x5555, 0x5555, 0x5555);
	PenSize(2, 2);
	PenPat(&qd.gray);
	FrameRoundRect(&r, 12, 12);
	PenNormal();
	Colour(0, 0, 0);

	SetRect(&icon, WIDTH / 2 - 16, WELL_TOP + 14, WIDTH / 2 + 16, WELL_TOP + 46);
	if (GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericDocumentIcon, &doc) == noErr) {
		PlotIconRef(&icon, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, doc);
		ReleaseIconRef(doc);
	}
	UseThemeFont(kThemeEmphasizedSystemFont, smSystemScript);
	ab_string(kStrFirstDrop, NULL, NULL, s, sizeof(s));
	Centred(s, WIDTH / 2, WELL_TOP + 66);
	UseThemeFont(kThemeSmallSystemFont, smSystemScript);
	ab_string(kStrFirstHint, NULL, NULL, s, sizeof(s));
	Centred(s, WIDTH / 2, WELL_TOP + 84);

	if (gView.message[0]) {
		short top = WELL_TOP + WELL_HEIGHT + 12;
		SetRect(&r, MARGIN, top, WIDTH - MARGIN, top + MESSAGE_HEIGHT);
		Colour(0xFFFF, 0xFFFF, 0xFFFF);
		PaintRect(&r);
		Colour(0, 0, 0);
		FrameRect(&r);
		UseThemeFont(kThemeEmphasizedSystemFont, smSystemScript);
		Text("!", MARGIN + 10, top + 17);
		UseThemeFont(kThemeSystemFont, smSystemScript);
		{
			/* TETextBox erases its box in the background colour: white here. */
			RGBColor saved, white = { 0xFFFF, 0xFFFF, 0xFFFF };
			GetBackColor(&saved);
			RGBBackColor(&white);
			Wrapped(gView.message, MARGIN + 24, top + 5, WIDTH - MARGIN - 8, top + MESSAGE_HEIGHT - 4);
			RGBBackColor(&saved);
		}
	}
}

static void DrawStatus(void)
{
	Rect icon, lamp;
	short x = MARGIN + 32 + 12;
	/* The icon's art starts 5 pixels into its cell: its ink lines up with the margin. */
	SetRect(&icon, MARGIN - 5, 14, MARGIN + 27, 46);
	PlotIconID(&icon, kAlignNone, kTransformNone, 128);
	UseThemeFont(kThemeEmphasizedSystemFont, smSystemScript);
	Text(gView.name, x, 27);
	UseThemeFont(kThemeSystemFont, smSystemScript);
	if (gView.lamp != AB_LAMP_NONE) {
		SetRect(&lamp, x, 35, x + 9, 44);
		if (gView.lamp == AB_LAMP_PLAYING) Colour(0x1D1D, 0x8F8F, 0x3A3A);
		else Colour(0xBBBB, 0xBBBB, 0xBBBB);
		PaintOval(&lamp);
		Colour(0, 0, 0);
		FrameOval(&lamp);
		x += 15;
	}
	Text(gView.status, x, 44);

	if (gView.volume[0]) Text(gView.volume, MARGIN + 44, (short)(VolumeTop() + 12));

	{
		char s[32];
		short top = TriangleTop(&gView), i;
		ab_string(kStrDetails, NULL, NULL, s, sizeof(s));
		Text(s, MARGIN + 18, (short)(top + 13));
		if (gView.details_open) {
			for (i = 0; i < gView.rows; i++) {
				short baseline = (short)(top + TRIANGLE_HEIGHT + 12 + i * ROW_HEIGHT);
				Colour(0x3333, 0x3333, 0x3333);
				Text(gView.label[i], MARGIN + 18, baseline);
				Colour(0, 0, 0);
				Text(gView.value[i], VALUE_LEFT, baseline);
			}
		}
	}
}

void ab_window_update(void)
{
	GrafPtr saved;
	if (!gWindow) return;
	GetPort(&saved);
	SetPort((GrafPtr)gWindow);
	BeginUpdate(gWindow);
	EraseRect(&gWindow->portRect);
	if (gView.mode == AB_VIEW_KEY) DrawKey();
	else DrawStatus();
	DrawControls(gWindow);
	EndUpdate(gWindow);
	SetPort(saved);
}

static void Invalidate(void)
{
	GrafPtr saved;
	GetPort(&saved);
	SetPort((GrafPtr)gWindow);
	InvalRect(&gWindow->portRect);
	SetPort(saved);
}

void ab_window_set_view(const ab_view *view)
{
	short old;
	if (!gWindow || memcmp(view, &gView, sizeof(gView)) == 0) return;
	old = Height(&gView);
	gView = *view;
	if (Height(&gView) != old) SizeWindow(gWindow, WIDTH, Height(&gView), true);
	PlaceControls();
	Invalidate();
}

static int HasFile(DragRef drag)
{
	UInt16 items;
	ItemReference item;
	FlavorFlags flags;
	return CountDragItems(drag, &items) == noErr && items == 1
		&& GetDragItemReferenceNumber(drag, 1, &item) == noErr
		&& GetFlavorFlags(drag, item, flavorTypeHFS, &flags) == noErr;
}

static pascal OSErr Track(DragTrackingMessage message, WindowRef w, void *refcon, DragRef drag)
{
	RgnHandle rgn;
	Rect r;
	(void)refcon;
	if (w != gWindow) return noErr;
	if (message == kDragTrackingEnterWindow && gView.mode == AB_VIEW_KEY && HasFile(drag) && !gHilited) {
		rgn = NewRgn();
		WellRect(&r);
		RectRgn(rgn, &r);
		ShowDragHilite(drag, rgn, true);
		DisposeRgn(rgn);
		gHilited = 1;
	} else if (message == kDragTrackingLeaveWindow && gHilited) {
		HideDragHilite(drag);
		gHilited = 0;
	}
	return noErr;
}

static pascal OSErr Receive(WindowRef w, void *refcon, DragRef drag)
{
	ItemReference item;
	HFSFlavor hfs;
	Size size = sizeof(hfs);
	(void)refcon;
	if (gHilited) {
		HideDragHilite(drag);
		gHilited = 0;
	}
	if (w != gWindow || gView.mode != AB_VIEW_KEY || !HasFile(drag)) return dragNotAcceptedErr;
	if (GetDragItemReferenceNumber(drag, 1, &item) != noErr
		|| GetFlavorData(drag, item, flavorTypeHFS, &hfs, &size, 0) != noErr)
		return dragNotAcceptedErr;
	if (gHandler) gHandler(&hfs.fileSpec);
	return noErr;
}

static int OnScreen(short top, short left)
{
	Point p;
	p.v = (short)(top - 8);
	p.h = (short)(left + 40);
	return (top || left) && PtInRgn(p, GetGrayRgn());
}

WindowRef ab_window_open(short top, short left, const ab_view *view, ab_key_file_handler handler)
{
	Rect bounds, button;
	Str255 title;
	char s[64];

	gView = *view;
	gHandler = handler;
	if (!OnScreen(top, left)) {
		top = 64;
		left = 40;
	}
	SetRect(&bounds, left, top, left + WIDTH, top + Height(&gView));
	ab_string(kStrTitleMain, NULL, NULL, s, sizeof(s));
	ab_pstring(s, title);
	gWindow = NewCWindow(NULL, &bounds, title, false, noGrowDocProc, (WindowRef)-1, true, 0);
	if (!gWindow) return NULL;
	SetThemeWindowBackground(gWindow, kThemeBrushDialogBackgroundActive, false);
	ab_string(kStrFirstButton, NULL, NULL, s, sizeof(s));
	ab_pstring(s, title);
	SetRect(&button, 0, 0, BUTTON_WIDTH, BUTTON_HEIGHT);
	gChoose = NewControl(gWindow, &button, title, false, 0, 0, 1, kControlPushButtonProc, 0);
	SetRect(&button, 0, 0, 12, 12);
	gTriangle = NewControl(gWindow, &button, (ConstStr255Param)"\p", false, gView.details_open ? 1 : 0, 0, 1,
		kControlTriangleAutoToggleProc, 0);
	SetRect(&button, 0, 0, WIDTH - MARGIN - (MARGIN + 44), 10);
	gMeter = NewControl(gWindow, &button, (ConstStr255Param)"\p", false, 0, 0, 256, kControlRelevanceBarProc, 0);
	PlaceControls();
	gTrackUPP = NewDragTrackingHandlerUPP(Track);
	gReceiveUPP = NewDragReceiveHandlerUPP(Receive);
	InstallTrackingHandler(gTrackUPP, gWindow, NULL);
	InstallReceiveHandler(gReceiveUPP, gWindow, NULL);
	ShowWindow(gWindow);
	return gWindow;
}

void ab_window_close(void)
{
	if (!gWindow) return;
	RemoveTrackingHandler(gTrackUPP, gWindow);
	RemoveReceiveHandler(gReceiveUPP, gWindow);
	DisposeWindow(gWindow);
	gWindow = NULL;
	gChoose = NULL;
	gTriangle = NULL;
	gMeter = NULL;
}

void ab_window_hide(void)
{
	if (gWindow) HideWindow(gWindow);
}

/* The window is found by its own reference: FrontWindow() only returns
   visible windows, so a search from it never finds a hidden one. */
void ab_window_show(void)
{
	if (!gWindow) return;
	ShowWindow(gWindow);
	SelectWindow(gWindow);
}

int ab_window_visible(void)
{
	return gWindow && ((WindowPeek)gWindow)->visible;
}

int ab_window_is(WindowRef w)
{
	return w && w == gWindow;
}

void ab_window_activate(int active)
{
	if (gChoose) HiliteControl(gChoose, active ? 0 : 255);
	if (gTriangle) HiliteControl(gTriangle, active ? 0 : 255);
	if (gMeter) HiliteControl(gMeter, active ? 0 : 255);
}

void ab_window_choose_file(ab_modal_events events)
{
	NavDialogOptions options;
	NavReplyRecord reply;
	AEKeyword keyword;
	DescType type;
	FSSpec spec;
	Size size;
	if (!NavServicesAvailable() || NavGetDefaultDialogOptions(&options) != noErr) return;
	options.dialogOptionFlags |= kNavNoTypePopup;
	options.dialogOptionFlags &= ~(kNavAllowMultipleFiles | kNavAllowPreviews);
	if (NavGetFile(NULL, &reply, &options, ab_modal_nav(events), NULL, NULL, NULL, NULL) == noErr) {
		if (reply.validRecord && AEGetNthPtr(&reply.selection, 1, typeFSS, &keyword, &type,
				&spec, sizeof(spec), &size) == noErr && gHandler)
			gHandler(&spec);
		NavDisposeReply(&reply);
	}
}

void ab_window_click(const EventRecord *e, ab_modal_events events)
{
	GrafPtr saved;
	Point p = e->where;
	ControlHandle control;
	GetPort(&saved);
	SetPort((GrafPtr)gWindow);
	GlobalToLocal(&p);
	if (FindControl(p, gWindow, &control) && TrackControl(control, p, NULL)) {
		if (control == gChoose) {
			ab_window_choose_file(events);
		} else if (control == gTriangle) {
			ab_view v = gView;
			v.details_open = GetControlValue(gTriangle) != 0;
			ab_window_set_view(&v);
		}
	}
	SetPort(saved);
}

int ab_window_details_open(void)
{
	return gView.details_open;
}

void ab_window_position(short *top, short *left)
{
	GrafPtr saved;
	Point p = { 0, 0 };
	GetPort(&saved);
	SetPort((GrafPtr)gWindow);
	LocalToGlobal(&p);
	SetPort(saved);
	*top = p.v;
	*left = p.h;
}
