#include "measure_window.h"

#include <stdio.h>
#include <string.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Events.h>
#include <Folders.h>
#include <Icons.h>
#include <Menus.h>
#include <Script.h>
#include <ToolUtils.h>
#include "strings.h"

enum { kMain = 1, kCancel = 2, kLeft = 3, kSource = 4, kText = 5, kBar = 6 };
enum { kReady, kMeasuring, kResult, kProblem };

#define MENU_ID 132
#define MARGIN 16
#define ICON_SIZE 32
#define PARAGRAPH_GAP 8
#define BAR_TOP 40         /* the progress bar's place in 'DITL' 132 */
#define BAR_HEIGHT 12
#define ROUGH_US 1000      /* clicks further apart than this make a rough result */
#define MAX_PARAGRAPHS 3

/* As in a standard alert: what happened in the system font, what to do in
   the small system font. */
typedef struct {
    short string;
    int small;
    char text[256];
} Paragraph;

/* What the dialog shows, between the user's clicks. */
static struct {
    int state;
    ab_measure_sources sources;
    ab_measure_result result;
    long done_us, total_us;
    Paragraph p[MAX_PARAGRAPHS];
    int count;
} gView;
static UserItemUPP gDrawUPP;

static short Ms(int32_t us)
{
    long ms = ((long)us + 500) / 1000;
    return (short)(ms < 0 ? 0 : ms > 999 ? 999 : ms);
}

static void Add(short string, int small, const char *arg0, const char *arg1, const char *arg2)
{
    Paragraph *p = &gView.p[gView.count++];
    char first[256];
    p->string = string;
    p->small = small;
    ab_string(string, arg0, arg1, first, sizeof(first));
    if (arg2) {
        /* The strings take two arguments; a third is spliced in at "^2". */
        char *at = strstr(first, "^2");
        if (at) {
            size_t head = (size_t)(at - first), mid = strlen(arg2), tail = strlen(at + 2);
            if (head + mid + tail < sizeof(p->text)) {
                memcpy(p->text, first, head);
                memcpy(p->text + head, arg2, mid);
                memcpy(p->text + head + mid, at + 2, tail + 1);
                return;
            }
        }
    }
    snprintf(p->text, sizeof(p->text), "%s", first);
}

/* The paragraphs for the state. */
static void Compose(void)
{
    char a[16], b[16], c[16];
    const ab_measure_result *r = &gView.result;
    gView.count = 0;
    switch (gView.state) {
    case kReady:
        Add(kStrMeasureIntro, 0, NULL, NULL, NULL);
        Add(kStrMeasureCable, 0, NULL, NULL, NULL);
        Add(kStrMeasureLoud, 0, NULL, NULL, NULL);
        break;
    case kMeasuring: {
        long left = (gView.total_us - gView.done_us + 999999) / 1000000;
        snprintf(a, sizeof(a), "%ld", left < 0 ? 0 : left);
        Add(kStrMeasuring, 0, NULL, NULL, NULL);
        /* The system font: the small one has no ⌘ to show ⌘. with. */
        Add(kStrMeasureTimeLeft, 0, a, NULL, NULL);
        break;
    }
    case kResult:
        snprintf(a, sizeof(a), "%d", Ms(r->delay_us));
        Add(kStrMeasureResult, 0, a, NULL, NULL);
        snprintf(a, sizeof(a), "%d", r->heard);
        snprintf(b, sizeof(b), "%d", r->clicks);
        snprintf(c, sizeof(c), "%ld", (long)(r->max_us - r->min_us));
        Add(kStrMeasureHeard, 1, a, b, c);
        if (r->max_us - r->min_us > ROUGH_US) Add(kStrMeasureRough, 1, NULL, NULL, NULL);
        break;
    default:
        switch (r->status) {
        case AB_MEASURE_NOT_HEARD:
            Add(kStrMeasureNotHeard, 0, NULL, NULL, NULL);
            Add(kStrMeasureNotHeardHint, 1, NULL, NULL, NULL);
            break;
        case AB_MEASURE_NO_INPUT:
            Add(kStrMeasureNoInput, 0, NULL, NULL, NULL);
            Add(kStrMeasureTypeIt, 1, NULL, NULL, NULL);
            break;
        case AB_MEASURE_NO_FORMAT:
            Add(kStrMeasureNoFormat, 0, NULL, NULL, NULL);
            Add(kStrMeasureTypeIt, 1, NULL, NULL, NULL);
            break;
        case AB_MEASURE_NO_MEMORY:
            Add(kStrMeasureNoMemory, 0, NULL, NULL, NULL);
            Add(kStrMeasureNoMemoryHint, 1, NULL, NULL, NULL);
            break;
        default:
            snprintf(a, sizeof(a), "%d", r->err);
            Add(kStrMeasureFailed, 0, a, NULL, NULL);
            Add(kStrMeasureFailedHint, 1, NULL, NULL, NULL);
            break;
        }
        break;
    }
}

/* Problems that measuring again cannot fix: the dialog offers only OK. */
static int Final(void)
{
    return gView.state == kProblem
        && (gView.result.status == AB_MEASURE_NO_INPUT || gView.result.status == AB_MEASURE_NO_FORMAT);
}

static void TextArea(DialogRef dialog, Rect *r)
{
    DialogItemType type;
    Handle h;
    GetDialogItem(dialog, kText, &type, &h, r);
    if (gView.state == kReady) {
        Rect source;
        GetDialogItem(dialog, kSource, &type, &h, &source);
        r->bottom = (short)(source.top - 12);
    }
    if (gView.state == kProblem) r->left += ICON_SIZE + MARGIN;
    /* Charcoal's ink runs up to 3 pixels past the width TextWidth gives a
       line (measured on the G4), so lines wrap that much short of the edge. */
    r->right -= 4;
}

/* Lays out (and with draw, draws) the paragraphs from the area's top,
   wrapping at spaces. Returns the bottom of the last line. */
static short Layout(const Rect *area, int draw)
{
    short y = area->top, width = (short)(area->right - area->left), i;
    for (i = 0; i < gView.count; i++) {
        const char *s = gView.p[i].text;
        long len = (long)strlen(s), start = 0;
        FontInfo fi;
        UseThemeFont(gView.p[i].small ? kThemeSmallSystemFont : kThemeSystemFont, smSystemScript);
        GetFontInfo(&fi);
        if (i) y += PARAGRAPH_GAP;
        while (start < len) {
            long end = start, fit = start;
            while (end <= len) {
                long next = end;
                while (next < len && s[next] != ' ') next++;
                if (TextWidth(s, (short)start, (short)(next - start)) > width && fit > start) break;
                fit = next;
                end = next + 1;
            }
            y += fi.ascent;
            if (draw) {
                MoveTo(area->left, y);
                DrawText(s, (short)start, (short)(fit - start));
            }
            y += fi.descent + fi.leading;
            start = fit;
            while (start < len && s[start] == ' ') start++;
        }
        if (gView.state == kMeasuring && i == 0) {
            /* The bar sits under the first paragraph, "Measuring…". */
            y = BAR_TOP + BAR_HEIGHT;
        }
    }
    return y;
}

static pascal void DrawText_(DialogRef dialog, DialogItemIndex item)
{
    Rect area;
    (void)item;
    TextArea(dialog, &area);
    if (gView.state == kProblem) {
        Rect icon;
        IconRef caution;
        /* The caution icon's art starts 3 pixels into its cell. */
        SetRect(&icon, MARGIN - 3, MARGIN, MARGIN - 3 + ICON_SIZE, MARGIN + ICON_SIZE);
        if (GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertCautionIcon, &caution) == noErr) {
            PlotIconRef(&icon, kAlignNone, kTransformNone, kIconServicesNormalUsageFlag, caution);
            ReleaseIconRef(caution);
        }
    }
    Layout(&area, 1);
    UseThemeFont(kThemeSystemFont, smSystemScript);
}

static void Redraw(DialogRef dialog)
{
    DialogItemType type;
    Handle h;
    Rect r;
    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(dialog));
    GetDialogItem(dialog, kText, &type, &h, &r);
    SetThemeBackground(kThemeBrushMovableModalBackground, (**(**GetGDevice()).gdPMap).pixelSize, true);
    EraseRect(&r);
    DrawText_(dialog, kText);
    SetPort(saved);
}

static ControlHandle Control(DialogRef dialog, DialogItemIndex item)
{
    ControlHandle c;
    return GetDialogItemAsControl(dialog, item, &c) == noErr ? c : NULL;
}

static void Title(DialogRef dialog, DialogItemIndex item, short string, const char *arg0)
{
    char s[64];
    Str255 p;
    ab_string(string, arg0, NULL, s, sizeof(s));
    ab_pstring(s, p);
    SetControlTitle(Control(dialog, item), p);
}

static void Visible(DialogRef dialog, DialogItemIndex item, int on)
{
    if (on) ShowDialogItem(dialog, item);
    else HideDialogItem(dialog, item);
}

/* Shows the state: wording, which buttons, their titles. */
static void Show(DialogRef dialog)
{
    char ms[8];
    Compose();
    Visible(dialog, kSource, gView.state == kReady);
    Visible(dialog, kBar, gView.state == kMeasuring);
    Visible(dialog, kLeft, gView.state == kResult);
    Visible(dialog, kCancel, gView.state != kMeasuring && !Final());
    switch (gView.state) {
    case kReady: Title(dialog, kMain, kStrMeasureButton, NULL); break;
    case kMeasuring: Title(dialog, kMain, kStrMeasureStop, NULL); break;
    case kResult:
        snprintf(ms, sizeof(ms), "%d", Ms(gView.result.delay_us));
        Title(dialog, kMain, kStrMeasureUse, ms);
        Title(dialog, kLeft, kStrMeasureAgain, NULL);
        break;
    default: Title(dialog, kMain, Final() ? kStrOK : kStrMeasureAgain, NULL); break;
    }
    SetDialogCancelItem(dialog, Final() ? kMain : gView.state == kMeasuring ? 0 : kCancel);
    if (gView.state == kMeasuring)
        SetControlValue(Control(dialog, kBar), gView.total_us ? (short)(gView.done_us * 100 / gView.total_us) : 0);
    Redraw(dialog);
}

static void FillSources(DialogRef dialog)
{
    MenuHandle menu = NewMenu(MENU_ID, (ConstStr255Param)"\p");
    ControlHandle source = Control(dialog, kSource);
    char s[64];
    Str255 p;
    short i, chosen;
    if (!menu || !source) return;
    for (i = 0; i < gView.sources.count; i++) {
        AppendMenu(menu, (ConstStr255Param)"\px");
        ab_pstring(gView.sources.names[i], p);
        SetMenuItemText(menu, (short)(i + 1), p);
    }
    SetControlData(source, 0, kControlPopupButtonMenuHandleTag, sizeof(menu), (Ptr)&menu);
    SetControlMaximum(source, gView.sources.count);
    chosen = gView.sources.line ? gView.sources.line : gView.sources.selected ? gView.sources.selected : 1;
    SetControlValue(source, chosen);
    ab_string(kStrMeasureListen, NULL, NULL, s, sizeof(s));
    ab_pstring(s, p);
    SetControlTitle(source, p);
}

DialogRef ab_measure_window_create(const ab_measure_sources *sources, const ab_measure_result *result, int measuring)
{
    DialogRef dialog = GetNewDialog(132, NULL, (WindowRef)-1);
    DialogItemType type;
    Handle h;
    Rect r;
    char s[64];
    Str255 title;
    if (!dialog) return NULL;
    memset(&gView, 0, sizeof(gView));
    gView.sources = *sources;
    if (measuring) {
        gView.state = kMeasuring;
        gView.total_us = 9287000;
        gView.done_us = gView.total_us / 2;
    } else if (result) {
        gView.result = *result;
        gView.state = result->status == AB_MEASURE_OK ? kResult : kProblem;
    } else if (!sources->count) {
        gView.result.status = AB_MEASURE_NO_INPUT;
        gView.state = kProblem;
    } else {
        gView.state = kReady;
    }
    ab_string(kStrTitleMeasure, NULL, NULL, s, sizeof(s));
    ab_pstring(s, title);
    SetWTitle(GetDialogWindow(dialog), title);
    if (!gDrawUPP) gDrawUPP = NewUserItemUPP(DrawText_);
    GetDialogItem(dialog, kText, &type, &h, &r);
    SetDialogItem(dialog, kText, type, (Handle)gDrawUPP, &r);
    FillSources(dialog);
    SetDialogDefaultItem(dialog, kMain);
    ShowWindow(GetDialogWindow(dialog));
    SetPort((GrafPtr)GetDialogPort(dialog));
    Show(dialog);
    return dialog;
}

void ab_measure_window_dispose(DialogRef dialog)
{
    DisposeDialog(dialog); /* the pop-up control disposes of its menu */
}

short ab_measure_window_spare(DialogRef dialog, char *paragraph, size_t cap)
{
    Rect area;
    short bottom, spare;
    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(dialog));
    TextArea(dialog, &area);
    bottom = Layout(&area, 0);
    SetPort(saved);
    spare = (short)(area.bottom - bottom);
    snprintf(paragraph, cap, "%s", gView.count ? gView.p[gView.count - 1].text : "");
    return spare;
}

/* While measuring: the bar, the time left, and Stop, Escape or
   ⌘. Polled ten times a second from measure.c's loop, so it
   reads the mouse and keys directly, without letting other applications run. */
static int Progress(long done_us, long total_us, void *context)
{
    DialogRef dialog = (DialogRef)context;
    ControlHandle stop = Control(dialog, kMain);
    long before = (gView.total_us - gView.done_us + 999999) / 1000000;
    EventRecord e;
    int stopping = 0;
    gView.done_us = done_us;
    gView.total_us = total_us;
    SetControlValue(Control(dialog, kBar), (short)(done_us * 100 / total_us));
    if ((total_us - done_us + 999999) / 1000000 != before) {
        Compose();
        Redraw(dialog);
    }
    while (GetOSEvent(keyDownMask | autoKeyMask, &e)) {
        char c = (char)(e.message & charCodeMask);
        if (c == 0x1B || ((e.modifiers & cmdKey) && c == '.')) stopping = 1;
    }
    if (stopping) {
        unsigned long until = TickCount() + 8; /* the button shows it was pressed */
        HiliteControl(stop, kControlButtonPart);
        while (TickCount() < until) {}
        HiliteControl(stop, 0);
    } else if (Button()) {
        Point p;
        Rect r = (**stop).contrlRect;
        GetMouse(&p);
        if (PtInRect(p, &r)) stopping = TrackControl(stop, p, NULL) != 0;
    }
    return stopping;
}

static void Measure(DialogRef dialog)
{
    ControlHandle source = Control(dialog, kSource);
    short chosen = source ? GetControlValue(source) : 0;
    gView.state = kMeasuring;
    gView.done_us = 0;
    gView.total_us = 0;
    Show(dialog);
    ab_measure_run(chosen, Progress, dialog, &gView.result);
    /* Clicks and keys during the measurement were for Stop, or for nothing. */
    FlushEvents(mDownMask | mUpMask | keyDownMask | autoKeyMask, 0);
    gView.state = gView.result.status == AB_MEASURE_OK ? kResult
        : gView.result.status == AB_MEASURE_STOPPED ? kReady : kProblem;
    Show(dialog);
}

int ab_measure_window_run(ab_modal_events events, void (*busy)(int on), short *delay_ms)
{
    ab_measure_sources sources;
    DialogRef dialog;
    DialogItemIndex item = 0;
    int use = 0;
    ab_measure_list_sources(&sources);
    dialog = ab_measure_window_create(&sources, NULL, 0);
    if (!dialog) return 0;
    if (busy) busy(1);
    for (;;) {
        ab_modal_dialog(events, 0, NULL, &item);
        if (item == kCancel || (item == kMain && Final())) break;
        if (item == kMain && gView.state == kResult) {
            *delay_ms = Ms(gView.result.delay_us);
            use = 1;
            break;
        }
        if (item == kMain || item == kLeft) Measure(dialog);
    }
    ab_measure_window_dispose(dialog);
    if (busy) busy(0);
    return use;
}
