#include "window.h"

#include <string.h>
#include <AppleEvents.h>
#include <Appearance.h>
#include <Balloons.h>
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
   AirBeige window. 376 wide so the longest lines in use fit with 24 pixels
   to spare (ab_window_spare): "No network…" and a long session's Packets. */
#define WIDTH 376
#define MARGIN 16
#define WELL_TOP 54
#define WELL_HEIGHT 104
#define BUTTON_WIDTH 108
#define BUTTON_HEIGHT 20
#define STATUS_TOP 52        /* below the icon, name and status line */
#define VOLUME_HEIGHT 34
#define TRIANGLE_HEIGHT 20
#define ROW_HEIGHT 16
#define VALUE_LEFT 125

static WindowRef gWindow;
/* The volume meter is Appearance's relevance bar: a level, in the theme's
   colours, dimmed with the window. */
static ControlHandle gChoose, gTriangle, gMeter;
static ab_view gView;
static ab_key_file_handler gHandler;
static DragTrackingHandlerUPP gTrackUPP;
static DragReceiveHandlerUPP gReceiveUPP;
static int gHilited;
static int gDropped;     /* a file waits in gDrop */
static FSSpec gDrop;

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
    return WELL_TOP + WELL_HEIGHT + 12 + BUTTON_HEIGHT + MARGIN;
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

/* One line of text in the window, as drawn and as measured: its font, its
   text, the space it may fill (centred in it, or from its left), and its
   baseline. Details labels are drawn in dark grey. */
typedef struct {
    ThemeFontID font;
    const char *text;
    short left, right, baseline;
    int centred, label;
} TextLine;

#define TEXT_LEFT (MARGIN + 44) /* beside the status icon */
#define LAMP_WIDTH 15
#define MAX_LINES (4 + 2 * AB_VIEW_ROWS)

static void Add(TextLine *line, ThemeFontID font, const char *text, short left, short right, short baseline, int centred, int label)
{
    line->font = font;
    line->text = text;
    line->left = left;
    line->right = right;
    line->baseline = baseline;
    line->centred = centred;
    line->label = label;
}

/* The lines the current view draws, into out; returns how many. */
static short Lines(TextLine *out)
{
    static char drop[64], hint[96], details[32];
    short n = 0, i;
    if (gView.mode == AB_VIEW_KEY) {
        ab_string(kStrFirstDrop, NULL, NULL, drop, sizeof(drop));
        ab_string(kStrFirstHint, NULL, NULL, hint, sizeof(hint));
        Add(&out[n++], kThemeEmphasizedSystemFont, drop, MARGIN, WIDTH - MARGIN, WELL_TOP + 66, 1, 0);
        Add(&out[n++], kThemeSmallSystemFont, hint, MARGIN, WIDTH - MARGIN, WELL_TOP + 84, 1, 0);
        return n;
    }
    Add(&out[n++], kThemeEmphasizedSystemFont, gView.name, TEXT_LEFT, WIDTH - MARGIN, 27, 0, 0);
    Add(&out[n++], kThemeSystemFont, gView.status,
        (short)(TEXT_LEFT + (gView.lamp != AB_LAMP_NONE ? LAMP_WIDTH : 0)), WIDTH - MARGIN, 44, 0, 0);
    if (gView.volume[0])
        Add(&out[n++], kThemeSystemFont, gView.volume, TEXT_LEFT, WIDTH - MARGIN, (short)(VolumeTop() + 12), 0, 0);
    ab_string(kStrDetails, NULL, NULL, details, sizeof(details));
    Add(&out[n++], kThemeSystemFont, details, MARGIN + 18, WIDTH - MARGIN, (short)(TriangleTop(&gView) + 13), 0, 0);
    if (gView.details_open) {
        for (i = 0; i < gView.rows; i++) {
            short baseline = (short)(TriangleTop(&gView) + TRIANGLE_HEIGHT + 12 + i * ROW_HEIGHT);
            Add(&out[n++], kThemeSystemFont, gView.label[i], MARGIN + 18, VALUE_LEFT, baseline, 0, 1);
            Add(&out[n++], kThemeSystemFont, gView.value[i], VALUE_LEFT, WIDTH - MARGIN, baseline, 0, 0);
        }
    }
    return n;
}

static void DrawLines(void)
{
    TextLine lines[MAX_LINES];
    short n = Lines(lines), i;
    for (i = 0; i < n; i++) {
        UseThemeFont(lines[i].font, smSystemScript);
        if (lines[i].label) Colour(0x3333, 0x3333, 0x3333);
        if (lines[i].centred) Centred(lines[i].text, (short)((lines[i].left + lines[i].right) / 2), lines[i].baseline);
        else Text(lines[i].text, lines[i].left, lines[i].baseline);
        Colour(0, 0, 0);
    }
    UseThemeFont(kThemeSystemFont, smSystemScript);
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
    DrawLines();
}

static void DrawStatus(void)
{
    Rect icon, lamp;
    /* The icon's art starts 5 pixels into its cell: its ink lines up with the margin. */
    SetRect(&icon, MARGIN - 5, 14, MARGIN + 27, 46);
    PlotIconID(&icon, kAlignNone, kTransformNone, 128);
    if (gView.lamp != AB_LAMP_NONE) {
        SetRect(&lamp, TEXT_LEFT, 35, TEXT_LEFT + 9, 44);
        if (gView.lamp == AB_LAMP_PLAYING) Colour(0x1D1D, 0x8F8F, 0x3A3A);
        else Colour(0xBBBB, 0xBBBB, 0xBBBB);
        PaintOval(&lamp);
        Colour(0, 0, 0);
        FrameOval(&lamp);
    }
    DrawLines();
}

short ab_window_spare(char *tightest, size_t cap)
{
    TextLine lines[MAX_LINES];
    short n, i, room, worst = 32767;
    Str255 title;
    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)gWindow);
    n = Lines(lines);
    tightest[0] = 0;
    for (i = 0; i < n; i++) {
        UseThemeFont(lines[i].font, smSystemScript);
        room = (short)(lines[i].right - lines[i].left - TextWidth(lines[i].text, 0, (short)strlen(lines[i].text)));
        if (room < worst) {
            worst = room;
            strncpy(tightest, lines[i].text, cap - 1);
            tightest[cap - 1] = 0;
        }
    }
    if (gView.mode == AB_VIEW_KEY) {
        /* Choose File…'s label, in its button: 12 pixels clear on each side. */
        UseThemeFont(kThemeSystemFont, smSystemScript);
        GetControlTitle(gChoose, title);
        room = (short)((**gChoose).contrlRect.right - (**gChoose).contrlRect.left - StringWidth(title));
        if (room < worst) {
            worst = room;
            size_t len = (size_t)title[0] < cap - 1 ? (size_t)title[0] : cap - 1;
            memcpy(tightest, title + 1, len);
            tightest[len] = 0;
        }
    }
    UseThemeFont(kThemeSystemFont, smSystemScript);
    SetPort(saved);
    return worst;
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
    gDrop = hfs.fileSpec;
    gDropped = 1;
    return noErr;
}

int ab_window_take_drop(FSSpec *file)
{
    if (!gDropped) return 0;
    gDropped = 0;
    *file = gDrop;
    return 1;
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

short ab_window_help(Point where, Rect *hot)
{
    struct { Rect r; short help; } part[4];
    short n = 0, i, help = 0, top = TriangleTop(&gView);
    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)gWindow);
    GlobalToLocal(&where);
    if (gView.mode == AB_VIEW_KEY) {
        WellRect(&part[n].r);
        part[n++].help = kHelpDrop;
        part[n].r = (**gChoose).contrlRect;
        part[n++].help = kHelpChoose;
    } else {
        SetRect(&part[n].r, MARGIN - 5, 14, WIDTH - MARGIN, 46);
        part[n++].help = kHelpStatus;
        if (gView.volume[0]) {
            SetRect(&part[n].r, TEXT_LEFT, VolumeTop(), WIDTH - MARGIN, (short)(VolumeTop() + 30));
            part[n++].help = kHelpVolume;
        }
        SetRect(&part[n].r, MARGIN, top, WIDTH - MARGIN, (short)(top + TRIANGLE_HEIGHT));
        part[n++].help = gView.details_open ? kHelpDetailsHide : kHelpDetailsShow;
        if (gView.details_open && gView.rows) {
            SetRect(&part[n].r, MARGIN, (short)(top + TRIANGLE_HEIGHT), WIDTH - MARGIN,
                (short)(top + TRIANGLE_HEIGHT + gView.rows * ROW_HEIGHT + 4));
            part[n++].help = kHelpDetails;
        }
    }
    for (i = 0; i < n && !help; i++) {
        if (!PtInRect(where, &part[i].r)) continue;
        help = part[i].help;
        *hot = part[i].r;
        LocalToGlobal((Point *)&hot->top);
        LocalToGlobal((Point *)&hot->bottom);
    }
    SetPort(saved);
    return help;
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

void ab_window_balloon(Point where)
{
    static short shown;
    Rect hot;
    Point tip;
    HMMessageRecord message;
    short help = HMGetBalloons() && gWindow && FrontWindow() == gWindow ? ab_window_help(where, &hot) : 0;
    if (help == shown) return;
    if (shown && HMIsBalloon()) HMRemoveBalloon();
    shown = help;
    if (!help) return;
    tip.h = (short)(hot.right - 6);
    tip.v = (short)(hot.top + (hot.bottom - hot.top < 20 ? (hot.bottom - hot.top) / 2 : 10));
    message.hmmHelpType = khmmStringRes;
    message.u.hmmStringRes.hmmResID = 129;
    message.u.hmmStringRes.hmmIndex = help;
    HMShowBalloon(&message, tip, &hot, NULL, 0, 0, kHMRegularWindow);
}
