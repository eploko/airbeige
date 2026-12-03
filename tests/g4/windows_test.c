/* Draws AirBeige's window, dialogs and alerts in each of their states on the
   G4's screen and sends back what the screen shows (tests/g4/snapshot.c), so
   the drawing can be checked without being in front of the G4. Also checks
   the window's sizes follow its states, margins and text fit, the menus'
   enabling, typing and pasting in Preferences, that dialogs pass idle time
   on, the built-in licences, and Balloon Help through the real Help Manager.
   Reports to "out". */
#include <stdio.h>
#include <string.h>
#include <Appearance.h>
#include <Balloons.h>
#include <ControlDefinitions.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <LowMem.h>
#include <Menus.h>
#include <Resources.h>
#include <Scrap.h>
#include <Timer.h>
#include "about.h"
#include "measure_window.h"
#include "menus.h"
#include "modal.h"
#include "prefs_window.h"
#include "snapshot.h"
#include "strings.h"
#include "window.h"

static FILE *gOut;
static int gFailures;

static void Check(int ok, const char *what)
{
    fprintf(gOut, "%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) gFailures++;
}

static void NoFile(const FSSpec *file)
{
    (void)file;
}

/* Lets the Window Manager and the window draw, then copies it. */
static void Show(const char *name, WindowRef w)
{
    EventRecord e;
    unsigned long start = TickCount();
    while (TickCount() - start < 30) {
        if (WaitNextEvent(everyEvent, &e, 1, NULL) && e.what == updateEvt && ab_window_is((WindowRef)e.message))
            ab_window_update();
    }
    Check(ab_snapshot(gOut, name, w), name);
}

static int Find(const char *text, long len, const char *what)
{
    long n = (long)strlen(what), i;
    for (i = 0; i + n <= len; i++)
        if (memcmp(text + i, what, (size_t)n) == 0) return 1;
    return 0;
}

/* Every titled control and every static text leaves room around its label:
   Platinum buttons draw their rounded ends inside the bounds, so a label
   needs about 12 pixels clear on each side or it touches them, and a static
   text needs room to grow in translation. Editable fields are left out:
   they are sized for what they take. */
static void LabelsFit(DialogRef dialog, const char *name)
{
    short i, n = CountDITL(dialog), worst = 999;
    char what[128], first[64] = "";
    GrafPtr saved;
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(dialog));
    UseThemeFont(kThemeSystemFont, smSystemScript);
    for (i = 1; i <= n; i++) {
        ControlHandle c;
        Str255 label;
        Size size = 0;
        short room;
        if (GetDialogItemAsControl(dialog, i, &c) != noErr) continue;
        memcpy(label, (**c).contrlTitle, (size_t)(**c).contrlTitle[0] + 1);
        if (!label[0] && GetControlDataSize(c, 0, kControlEditTextTEHandleTag, &size) != noErr
            && GetControlDataSize(c, 0, kControlStaticTextTextTag, &size) == noErr && size > 0 && size < 256)
            GetControlData(c, 0, kControlStaticTextTextTag, size, (Ptr)(label + 1), &size), label[0] = (unsigned char)size;
        if (!label[0]) continue;
        room = (short)((**c).contrlRect.right - (**c).contrlRect.left - StringWidth(label));
        if (room < worst) {
            worst = room;
            memcpy(first, label + 1, label[0]);
            first[label[0]] = 0;
        }
    }
    SetPort(saved);
    snprintf(what, sizeof(what), "%s: every label has 24 pixels to spare (tightest: \"%s\", %d)", name, first, worst);
    Check(worst >= 24, what);
}

/* In every menu, separators are disabled and every other item enabled in the
   resource; the application then dims items by state. */
static void MenusMatch(void)
{
    short id, i;
    char what[160];
    for (id = 128; id <= 131; id++) {
        MenuHandle m = GetMenu(id);
        int ok = m != NULL;
        what[0] = 0;
        for (i = 1; m && i <= CountMItems(m); i++) {
            Str255 text;
            int separator, enabled;
            GetMenuItemText(m, i, text);
            separator = text[0] == 1 && text[1] == '-';
            enabled = ((**m).enableFlags & (1L << i)) != 0;
            if (enabled == separator) {
                ok = 0;
                snprintf(what, sizeof(what), "item %d (\"%.*s\") is %s", i, text[0], text + 1, enabled ? "enabled" : "disabled");
                break;
            }
        }
        {
            char line[200];
            snprintf(line, sizeof(line), "menu %d enables every item but separators%s%s", id, what[0] ? ": " : "", what);
            Check(ok, line);
        }
    }
}

/* Stands in for the application while a dialog runs its own loop: counts
   the idle time the loop passes on, draws the window when asked, and after
   30 null events captures the front window, if asked to, and presses
   gKey: Escape for a dialog with Cancel, Return for an alert with only OK. */
#define KEY_ESCAPE 0x351B  /* key code 0x35, character 0x1B */
#define KEY_RETURN 0x240D  /* key code 0x24, character 0x0D */
static int gNulls, gUpdates;
static long gKey = KEY_ESCAPE;
static const char *gShot;
static volatile int gEscaped;

static void Escape(void)
{
    if (gEscaped) return;
    gEscaped = 1;
    PostEvent(keyDown, gKey);
}

static void TestEvents(const EventRecord *e)
{
    if (e->what == nullEvent) gNulls++;
    else if (e->what == updateEvt && ab_window_is((WindowRef)e->message)) {
        gUpdates++;
        ab_window_update();
    }
    if (gNulls >= 30) {
        if (gShot) {
            Check(ab_snapshot(gOut, gShot, FrontWindow()), gShot);
            gShot = NULL;
        }
        Escape();
    }
}

/* A watchdog presses Escape 10 seconds after a dialog opens, even if the
   dialog passes nothing on, so a broken loop fails the checks instead of
   leaving the G4 waiting for a person. It runs at interrupt time, as the
   keyboard driver does when it posts a key. */
static TMTask gWatchdog;
static long gWatchdogMs = 10000;

static pascal void Watchdog(TMTaskPtr task)
{
    (void)task;
    Escape();
}

/* Readies TestEvents for one dialog, with w (if any) needing a redraw behind it. */
static void Expect(WindowRef w)
{
    static TimerUPP upp;
    GrafPtr saved;
    gNulls = gUpdates = gEscaped = 0;
    if (w) {
        GetPort(&saved);
        SetPort((GrafPtr)w);
        InvalRect(&w->portRect);
        SetPort(saved);
    }
    if (!upp) upp = NewTimerUPP(Watchdog);
    memset(&gWatchdog, 0, sizeof(gWatchdog));
    gWatchdog.tmAddr = upp;
    InsTime((QElemPtr)&gWatchdog);
    PrimeTime((QElemPtr)&gWatchdog, gWatchdogMs);
}

static void Done(void)
{
    RmvTime((QElemPtr)&gWatchdog);
}

/* Whether a key closes a dialog with OK, as ModalDialog would see it: every
   loop that runs a dialog hands keys to the standard filter. Key events
   carry btnState while the mouse button is up. */
static int ClosesWith(DialogRef dialog, unsigned char c, short key, EventModifiers modifiers)
{
    EventRecord e;
    DialogItemIndex item = 0;
    memset(&e, 0, sizeof(e));
    e.what = keyDown;
    e.message = ((long)key << 8) | c;
    e.modifiers = modifiers | btnState;
    e.when = TickCount();
    return StdFilterProc(dialog, &e, &item) && item == 1;
}

/* Escape and Command-period close a box that has only OK, which loses nothing.
   The period is the keypad's: the filter reads the character the key makes,
   and the main keyboard's period key is not "." in every layout. */
static void EscapeCloses(DialogRef dialog, const char *name)
{
    char what[96];
    snprintf(what, sizeof(what), "Escape closes %s", name);
    Check(ClosesWith(dialog, 0x1B, 0x35, 0), what);
    snprintf(what, sizeof(what), "Command-period closes %s", name);
    Check(ClosesWith(dialog, '.', 0x41, cmdKey), what);
}

/* Whether Preferences' Choose… can be clicked: it only picks where the log
   goes, so it is dimmed while logging is off, as the location is. */
static int ChooseActive(DialogRef prefs)
{
    ControlHandle choose;
    return GetDialogItemAsControl(prefs, 5, &choose) == noErr && (**choose).contrlHilite != 255;
}

/* The visible control showing a level out of 256, the volume meter: its
   value, or -1 if none is shown. */
static short Meter(WindowRef w)
{
    ControlHandle c;
    for (c = (ControlHandle)((WindowPeek)w)->controlList; c; c = (**c).nextControl)
        if ((**c).contrlVis && (**c).contrlMax == 256) return (**c).contrlValue;
    return -1;
}

/* Every line the window draws fits its space with room to grow, as button
   labels must: a line that is too long runs into the frame, or into the
   next column, unnoticed. */
static void WindowTextFits(const char *state)
{
    char line[128], what[200];
    short spare = ab_window_spare(line, sizeof(line));
    snprintf(what, sizeof(what), "%s: every line has 24 pixels to spare (tightest: \"%s\", %d)", state, line, spare);
    Check(spare >= 24, what);
}

/* The balloon the window shows at its local point h, v. */
static short HelpAt(WindowRef w, short h, short v)
{
    Point p;
    Rect hot;
    GrafPtr saved;
    p.h = h;
    p.v = v;
    GetPort(&saved);
    SetPort((GrafPtr)w);
    LocalToGlobal(&p);
    SetPort(saved);
    return ab_window_help(p, &hot);
}

/* A dialog finds its balloons through the help item at the end of its items. */
static void DialogHelp(DialogRef dialog, short id, const char *name)
{
    DialogItemType type;
    Handle h;
    Rect r;
    char what[96];
    GetDialogItem(dialog, CountDITL(dialog), &type, &h, &r);
    snprintf(what, sizeof(what), "%s has Balloon Help", name);
    Check((type & 0x7F) == kHelpDialogItem && GetResource('hdlg', id) != NULL, what);
}

/* Measure Output Delay in each of its states: drawn for a look, its labels
   and wording fitting with room to grow, and its balloons there. */
static void MeasureWindowStates(void)
{
    static const struct { const char *name; ab_measure_status status; int32_t min, delay, max; short err; } kResults[] = {
        { "measure-result", AB_MEASURE_OK, 13264, 13268, 13272, 0 },
        { "measure-rough", AB_MEASURE_OK, 12100, 13268, 14500, 0 },
        { "measure-not-heard", AB_MEASURE_NOT_HEARD, 0, 0, 0, 0 },
        { "measure-no-format", AB_MEASURE_NO_FORMAT, 0, 0, 0, 0 },
        { "measure-no-memory", AB_MEASURE_NO_MEMORY, 0, 0, 0, 0 },
        { "measure-failed", AB_MEASURE_FAILED, 0, 0, 0, -227 } };
    ab_measure_sources sources, none;
    ab_measure_result result;
    DialogRef d;
    size_t i;
    char what[300], paragraph[256];
    memset(&sources, 0, sizeof(sources));
    sources.count = 2;
    sources.selected = 2;
    sources.line = 1;
    strcpy(sources.names[0], "Line In");
    strcpy(sources.names[1], "None");
    memset(&none, 0, sizeof(none));
    for (i = 0; i < 3 + sizeof(kResults) / sizeof(kResults[0]); i++) {
        const char *name;
        if (i == 0) { name = "measure-ready"; d = ab_measure_window_create(&sources, NULL, 0); }
        else if (i == 1) { name = "measure-measuring"; d = ab_measure_window_create(&sources, NULL, 1); }
        else if (i == 2) { name = "measure-no-input"; d = ab_measure_window_create(&none, NULL, 0); }
        else {
            memset(&result, 0, sizeof(result));
            result.status = kResults[i - 3].status;
            result.clicks = 18;
            result.heard = result.status == AB_MEASURE_OK ? 18 : 2;
            result.min_us = kResults[i - 3].min;
            result.delay_us = kResults[i - 3].delay;
            result.max_us = kResults[i - 3].max;
            result.err = kResults[i - 3].err;
            name = kResults[i - 3].name;
            d = ab_measure_window_create(&sources, &result, 0);
        }
        snprintf(what, sizeof(what), "%s: the dialog opens", name);
        Check(d != NULL, what);
        if (!d) continue;
        LabelsFit(d, name);
        {
            short spare = ab_measure_window_spare(d, paragraph, sizeof(paragraph));
            snprintf(what, sizeof(what), "%s: the wording leaves 16 pixels to grow (%d, under \"%.40s\")", name, spare, paragraph);
            Check(spare >= 16, what);
        }
        if (i == 0) DialogHelp(d, 132, "Measure Output Delay");
        DrawDialog(d);
        Show(name, GetDialogWindow(d));
        ab_measure_window_dispose(d);
    }
}

/* The output delay's field shows its widest value whole. */
static void DelayFieldFits(DialogRef prefs)
{
    DialogItemType type;
    Handle h;
    Rect r;
    GrafPtr saved;
    short width;
    GetDialogItem(prefs, 7, &type, &h, &r);
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(prefs));
    UseThemeFont(kThemeSystemFont, smSystemScript);
    width = StringWidth((ConstStr255Param)"\p999");
    SetPort(saved);
    Check(width + 4 <= r.right - r.left, "Preferences: the output delay's field shows 999 whole");
}

/* Typing in Preferences' output delay, through the dialog's own loop: keys
   are posted as the keyboard driver posts them, at set points in the idle
   time the dialog passes on, and the field is read in between. */
enum { kPrefsDelayField = 7 };
static char gTyped[4][8];
static int gStage, gOkDimmed, gFileDimmed, gEditOn, gStillOpen;
static char gCut[8];

static void PostKey(unsigned char c, short key, EventModifiers modifiers)
{
    EvQElPtr q = NULL;
    if (PPostEvent(keyDown, ((long)key << 8) | c, &q) == noErr && q) q->evtQModifiers = modifiers | btnState;
}

static void PutText(const char *s)
{
    ZeroScrap();
    PutScrap((long)strlen(s), 'TEXT', (Ptr)s);
}

static DialogRef FrontDialog(void)
{
    WindowRef w = FrontWindow();
    return w && GetWindowKind(w) == kDialogWindowKind ? GetDialogFromWindow(w) : NULL;
}

static void TypingEvents(const EventRecord *e)
{
    DialogRef d;
    if (e->what != nullEvent) return;
    gNulls++;
    d = FrontDialog();
    if (!d) return;
    if (gNulls == 10 && gStage == 0) {
        /* The whole value is selected when Preferences opens. */
        PostKey('a', 0x00, 0);
        PostKey('2', 0x13, 0);
        PostKey('5', 0x17, 0);
        PostKey('0', 0x1D, 0);
        PostKey('7', 0x1A, 0);
        PostKey(kBackspaceCharCode, 0x33, 0);
        gStage = 1;
    } else if (gNulls == 20 && gStage == 1) {
        ab_modal_field_text(d, kPrefsDelayField, gTyped[0], sizeof(gTyped[0]));
        PutText("x1");
        PostKey('v', 0x09, cmdKey);
        gStage = 2;
    } else if (gNulls == 30 && gStage == 2) {
        ab_modal_field_text(d, kPrefsDelayField, gTyped[1], sizeof(gTyped[1]));
        PutText("9");
        PostKey('v', 0x09, cmdKey);
        gStage = 3;
    } else if (gNulls == 40 && gStage == 3) {
        MenuHandle file = GetMenuHandle(kFileMenu), edit = GetMenuHandle(kEditMenu);
        ab_modal_field_text(d, kPrefsDelayField, gTyped[2], sizeof(gTyped[2]));
        gFileDimmed = file && !((**file).enableFlags & 1);
        gEditOn = edit && ((**edit).enableFlags & 1);
        SelectDialogItemText(d, kPrefsDelayField, 0, 32767);
        PostKey('x', 0x07, cmdKey);
        gStage = 4;
    } else if (gNulls == 50 && gStage == 4) {
        ControlHandle ok;
        long offset;
        Handle h = NewHandle(0);
        ab_modal_field_text(d, kPrefsDelayField, gTyped[3], sizeof(gTyped[3]));
        if (h) {
            long len = GetScrap(h, 'TEXT', &offset);
            if (len > 0 && len < (long)sizeof(gCut)) { memcpy(gCut, *h, (size_t)len); gCut[len] = 0; }
            DisposeHandle(h);
        }
        gOkDimmed = GetDialogItemAsControl(d, 1, &ok) == noErr && (**ok).contrlHilite == 255;
        PostKey(kReturnCharCode, 0x24, 0);
        gStage = 5;
    } else if (gNulls == 60 && gStage == 5) {
        gStillOpen = 1;
        gStage = 6;
        Escape();
    }
}

static void TypingInPreferences(void)
{
    Handle saved = NewHandle(0);
    long offset, saved_len = saved ? GetScrap(saved, 'TEXT', &offset) : 0;
    int result;
    SetMenuBar(GetNewMBar(128));
    DrawMenuBar();
    gStage = 0;
    gKey = KEY_ESCAPE;
    Expect(NULL);
    result = ab_prefs_window_run(TypingEvents, NULL, NULL);
    Done();
    fprintf(gOut, "typed: \"%s\", \"%s\", \"%s\", \"%s\"; cut \"%s\"\n", gTyped[0], gTyped[1], gTyped[2], gTyped[3], gCut);
    Check(strcmp(gTyped[0], "25") == 0, "the output delay takes digits in place of the selection, refusing a letter and a fourth digit");
    Check(strcmp(gTyped[1], "25") == 0, "pasting text that is not digits changes nothing");
    Check(strcmp(gTyped[2], "259") == 0, "pasting digits inserts them");
    Check(gFileDimmed && gEditOn, "while Preferences is open, the File menu is dimmed and the Edit menu is not");
    Check(gTyped[3][0] == 0 && strcmp(gCut, "259") == 0, "Command-X cuts the delay to the clipboard");
    Check(gOkDimmed, "with the delay empty, OK is dimmed");
    Check(gStillOpen && result == 0, "and Return does not close Preferences");
    ZeroScrap();
    if (saved_len > 0) {
        HLock(saved);
        PutScrap(saved_len, 'TEXT', *saved);
    }
    if (saved) DisposeHandle(saved);
}

/* Balloon Help in the dialogs as the Help Manager itself shows it from their
   'hdlg' resources: with balloons on, the cursor is put over each visible
   item in turn while the dialog runs, and the balloon that appears must
   touch the item it explains. Each is captured with its dialog. */
static struct {
    const char *name;
    short items[16], count, index;
    int waited;
    int report_only;      /* the system's own dialogs: note what shows, check nothing */
} gTour;

/* CrsrCouple, the low-memory flag for whether the cursor follows the mouse. */
static volatile unsigned long gCrsrCouple = 0x08CF;

static void MoveCursor(Point global)
{
    LMSetMouseTemp(global);
    LMSetRawMouseLocation(global);
    LMSetCursorNew((Boolean)*(volatile unsigned char *)gCrsrCouple);
}

static void ItemRect(DialogRef d, short item, Rect *r)
{
    DialogItemType type;
    Handle h;
    GetDialogItem(d, item, &type, &h, r);
}

static void TourItem(DialogRef d)
{
    Rect r;
    Point p;
    GrafPtr saved;
    ItemRect(d, gTour.items[gTour.index], &r);
    p.h = (short)((r.left + r.right) / 2);
    p.v = (short)((r.top + r.bottom) / 2);
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(d));
    LocalToGlobal(&p);
    SetPort(saved);
    MoveCursor(p);
    gTour.waited = 0;
}

static void CheckBalloon(DialogRef d)
{
    WindowRef balloon = NULL;
    short item = gTour.items[gTour.index];
    Rect r, b, both, hit;
    Point corner;
    GrafPtr saved;
    char what[200], name[64];
    ItemRect(d, item, &r);
    GetPort(&saved);
    SetPort((GrafPtr)GetDialogPort(d));
    corner.h = r.left; corner.v = r.top;
    LocalToGlobal(&corner);
    SetPort(saved);
    OffsetRect(&r, (short)(corner.h - r.left), (short)(corner.v - r.top));
    if (!HMIsBalloon() || HMGetBalloonWindow(&balloon) != noErr || !balloon) {
        snprintf(what, sizeof(what), "%s: item %d shows a balloon", gTour.name, item);
        if (gTour.report_only) fprintf(gOut, "NOTE %s: no\n", what);
        else Check(0, what);
        return;
    }
    b = (**((WindowPeek)balloon)->strucRgn).rgnBBox;
    fprintf(gOut, "balloon %s item %d: item (%d,%d)-(%d,%d), balloon (%d,%d)-(%d,%d)\n", gTour.name, item,
        r.left, r.top, r.right, r.bottom, b.left, b.top, b.right, b.bottom);
    InsetRect(&r, -3, -3);
    snprintf(what, sizeof(what), "%s: item %d's balloon touches the item", gTour.name, item);
    Check(SectRect(&r, &b, &hit), what);
    {
        /* "When a balloon appears, is it positioned so that it does not
           obstruct any interface elements being referred to by the
           balloon?" (Balloon Help). A checkbox or label is its box and
           text, not its whole rectangle; anything else, its middle. */
        DialogItemType type;
        Handle h;
        Rect ink;
        Str255 text;
        ControlHandle c;
        Size size = 0;
        GetDialogItem(d, item, &type, &h, &ink);
        OffsetRect(&ink, (short)(corner.h - ink.left), (short)(corner.v - ink.top));
        text[0] = 0;
        if (GetDialogItemAsControl(d, item, &c) == noErr) {
            if ((type & 0x7F) == kCheckBoxDialogItem) memcpy(text, (**c).contrlTitle, (size_t)(**c).contrlTitle[0] + 1);
            else if ((type & 0x7F) == kStaticTextDialogItem
                && GetControlDataSize(c, 0, kControlStaticTextTextTag, &size) == noErr && size > 0 && size < 256) {
                GetControlData(c, 0, kControlStaticTextTextTag, size, (Ptr)(text + 1), &size);
                text[0] = (unsigned char)size;
            }
        }
        if (text[0]) {
            GetPort(&saved);
            SetPort((GrafPtr)GetDialogPort(d));
            UseThemeFont(kThemeSystemFont, smSystemScript);
            ink.right = (short)(ink.left + ((type & 0x7F) == kCheckBoxDialogItem ? 21 : 0) + StringWidth(text) + 2);
            SetPort(saved);
            snprintf(what, sizeof(what), "%s: item %d's balloon leaves its text clear", gTour.name, item);
            Check(!SectRect(&ink, &b, &hit), what);
        } else {
            Point middle;
            middle.h = (short)((ink.left + ink.right) / 2);
            middle.v = (short)((ink.top + ink.bottom) / 2);
            snprintf(what, sizeof(what), "%s: item %d's balloon leaves the item's middle clear", gTour.name, item);
            Check(!PtInRect(middle, &b), what);
        }
    }
    UnionRect(&(**((WindowPeek)GetDialogWindow(d))->strucRgn).rgnBBox, &b, &both);
    SectRect(&both, &qd.screenBits.bounds, &both);
    snprintf(name, sizeof(name), "balloon-%s-%d", gTour.name, item);
    ab_snapshot_rect(gOut, name, &both);
}

static void BalloonEvents(const EventRecord *e)
{
    DialogRef d = FrontDialog();
    if (e->what != nullEvent || !d) return;
    if (gTour.count == 0) {
        short i, n = CountDITL(d);
        for (i = 1; i <= n && gTour.count < 16; i++) {
            DialogItemType type;
            Handle h;
            Rect r;
            GetDialogItem(d, i, &type, &h, &r);
            if ((type & 0x7F) == kHelpDialogItem || EmptyRect(&r) || r.left >= 8192) continue; /* hidden: moved by 16384 */
            gTour.items[gTour.count++] = i;
        }
        gTour.index = 0;
        TourItem(d);
        return;
    }
    if (gTour.index >= gTour.count) return;
    if (++gTour.waited < 40) return;
    CheckBalloon(d);
    if (++gTour.index < gTour.count) TourItem(d);
    else {
        Point away = { 5, 5 };
        MoveCursor(away);
        PostEvent(keyDown, gKey);
    }
}

static void Tour(const char *name)
{
    memset(&gTour, 0, sizeof(gTour));
    gTour.name = name;
    gKey = KEY_ESCAPE;
    gWatchdogMs = 60000;
    Expect(NULL);
}

/* The window's own parts, whose balloons the application shows. Each part
   is found by asking the window what is under points across it. */
static void WindowBalloons(const char *mode, WindowRef w)
{
    short seen[16], n = 0, i, x, y;
    Rect hot, b, hit, inner;
    Point p, away = { 5, 5 };
    WindowRef balloon;
    char what[200], name[64];
    Rect frame = (**((WindowPeek)w)->strucRgn).rgnBBox;
    inner = (**((WindowPeek)w)->contRgn).rgnBBox;
    for (y = (short)(inner.top + 2); y < inner.bottom; y += 4)
        for (x = (short)(inner.left + 2); x < inner.right; x += 8) {
            short help;
            p.h = x; p.v = y;
            help = ab_window_help(p, &hot);
            if (!help) continue;
            for (i = 0; i < n && seen[i] != help; i++) {}
            if (i < n || n == 16) continue;
            seen[n++] = help;
            ab_window_balloon(away);
            MoveCursor(p);
            { unsigned long t = TickCount(); EventRecord e; while (TickCount() - t < 20) WaitNextEvent(0, &e, 1, NULL); }
            ab_window_balloon(p);
            balloon = NULL;
            snprintf(what, sizeof(what), "%s window: part %d shows a balloon", mode, help);
            if (!HMIsBalloon() || HMGetBalloonWindow(&balloon) != noErr || !balloon) { Check(0, what); continue; }
            b = (**((WindowPeek)balloon)->strucRgn).rgnBBox;
            fprintf(gOut, "balloon %s window part %d: part (%d,%d)-(%d,%d), balloon (%d,%d)-(%d,%d)\n", mode, help,
                hot.left, hot.top, hot.right, hot.bottom, b.left, b.top, b.right, b.bottom);
            {
                Rect near = hot;
                Point middle;
                InsetRect(&near, -3, -3);
                snprintf(what, sizeof(what), "%s window: part %d's balloon touches the part", mode, help);
                Check(SectRect(&near, &b, &hit), what);
                middle.h = (short)((hot.left + hot.right) / 2);
                middle.v = (short)((hot.top + hot.bottom) / 2);
                snprintf(what, sizeof(what), "%s window: part %d's balloon leaves the part's middle clear", mode, help);
                Check(!PtInRect(middle, &b), what);
            }
            UnionRect(&frame, &b, &hit);
            SectRect(&hit, &qd.screenBits.bounds, &hit);
            snprintf(name, sizeof(name), "balloon-%s-%d", mode, help);
            ab_snapshot_rect(gOut, name, &hit);
        }
    ab_window_balloon(away);
    MoveCursor(away);
    if (HMIsBalloon()) HMRemoveBalloon();
}

/* The menus' balloons, read back through the Help Manager as it reads them:
   one component for the title, then one per item (as counted on the G4: the
   missing-items component is not among them), and a message for every
   state each can be in. Dialogs dim the File and Window
   menus and About, and Edit's items follow the selection, so dimmed
   messages are needed throughout. */
static void MenuBalloons(void)
{
    short id;
    for (id = 128; id <= 131; id++) {
        MenuHandle m = GetMenuHandle(id);
        short items = m ? CountMItems(m) : 0, count = 0, i, state;
        UInt32 options;
        Point tip;
        Rect hot;
        SInt16 proc, total = 0;
        BalloonVariant variant;
        HMMessageRecord msg;
        int ok = 1;
        char what[160];
        HMGetIndHelpMsg('hmnu', id, 1, kHMEnabledItem, &options, &tip, &hot, &proc, &variant, &msg, &total);
        snprintf(what, sizeof(what), "menu %d's balloons: %d components for its title and %d items", id, total, items);
        Check(total == items + 1, what);
        for (i = 1; i <= total; i++) {
            Str255 text;
            if (i >= 2) GetMenuItemText(m, (short)(i - 1), text);
            else text[0] = 0;
            if (text[0] == 1 && text[1] == '-') continue;          /* a separator */
            if (id == 128 && i == 1) continue;                       /* the Apple menu's title is the system's */
            for (state = kHMEnabledItem; state <= kHMDisabledItem; state++) {
                OSErr err;
                msg.hmmHelpType = 0;
                err = HMGetIndHelpMsg('hmnu', id, i, state, &options, &tip, &hot, &proc, &variant, &msg, &count);
                /* Mac OS 9.2.2 gives these strings the type -1, not khmmString
                   (seen on the G4), with the text where hmmString puts it. */
                if (err != noErr || msg.u.hmmString[0] == 0) {
                    fprintf(gOut, "menu %d component %d (%.*s) has no %s message (error %d, type %d)\n", id, i, text[0], text + 1,
                        state == kHMEnabledItem ? "enabled" : "dimmed", err, msg.hmmHelpType);
                    ok = 0;
                } else {
                    fprintf(gOut, "menu %d component %d (%.*s) %s: %.*s\n", id, i, text[0], text + 1,
                        state == kHMEnabledItem ? "enabled" : "dimmed", msg.u.hmmString[0], msg.u.hmmString + 1);
                }
            }
        }
        snprintf(what, sizeof(what), "menu %d has an enabled and a dimmed balloon for its title and every item", id);
        Check(ok, what);
    }
}

static void BalloonTours(void)
{
    short ms;
    int was = HMGetBalloons();
    HMSetBalloons(true);
    MenuBalloons();
    {
        ab_view view;
        WindowRef w;
        memset(&view, 0, sizeof(view));
        view.mode = AB_VIEW_KEY;
        w = ab_window_open(80, 60, &view, NoFile);
        if (w) {
            SelectWindow(w);
            Show("key-again", w);
            WindowBalloons("key", w);
            view.mode = AB_VIEW_STATUS;
            strcpy(view.name, "Media G4");
            ab_string(kStrPlaying, "192.0.2.220", NULL, view.status, sizeof(view.status));
            view.lamp = AB_LAMP_PLAYING;
            strcpy(view.volume, "Volume \xD0" "22.5 dB");
            view.volume_level = 120;
            view.details_open = 1;
            view.rows = 2;
            strcpy(view.label[0], "Address");
            strcpy(view.value[0], "192.0.2.149");
            strcpy(view.label[1], "Sender");
            strcpy(view.value[1], "AirPlay 1005");
            ab_window_set_view(&view);
            Show("status-again", w);
            WindowBalloons("status", w);
            ab_window_close();
        }
    }
    /* Standard alerts are built by the system, out of reach of an 'hdlg'
       of AirBeige's: what they show is noted, not checked. */
    Tour("alert");
    gTour.report_only = 1;
    gKey = KEY_RETURN;
    ab_modal_alert(kAlertStopAlert, "\xD2notes.txt\xD3 holds no RSA private key in PEM form.", "Try another file.", BalloonEvents);
    Done();
    Tour("about");
    ab_about_run(BalloonEvents);
    Done();
    Tour("preferences");
    ab_prefs_window_run(BalloonEvents, NULL, NULL);
    Done();
    Tour("measure");
    ab_measure_window_run(BalloonEvents, NULL, &ms);
    Done();
    gWatchdogMs = 10000;
    HMSetBalloons(was);
}

static short Height(WindowRef w)
{
    return (short)(w->portRect.bottom - w->portRect.top);
}

int main(void)
{
    ab_view view;
    WindowRef w;
    short key_height;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    RegisterAppearanceClient();
    gOut = fopen("out", "w");
    if (!gOut) return 1;

    memset(&view, 0, sizeof(view));
    view.mode = AB_VIEW_KEY;
    w = ab_window_open(80, 60, &view, NoFile);
    Check(w != NULL, "the window opens");
    if (!w) return 0;
    SelectWindow(w);
    Show("key", w);
    WindowTextFits("key");
    Check(HelpAt(w, 188, 106) == kHelpDrop && HelpAt(w, 306, 180) == kHelpChoose && HelpAt(w, 100, 20) == 0,
        "the key window's drop well and Choose File\xC9 have their own balloons");
    key_height = Height(w);

    {
        /* A refused file gets a stop alert, as the application words it. */
        char error[256], explanation[256];
        ab_string(kStrErrNotPem, "notes.txt", NULL, error, sizeof(error));
        ab_string(kStrErrNotPemHint, NULL, NULL, explanation, sizeof(explanation));
        Expect(w);
        gKey = KEY_RETURN;
        gShot = "alert-refused";
        ab_modal_alert(kAlertStopAlert, error, explanation, TestEvents);
        Done();
        gKey = KEY_ESCAPE;
        Check(gNulls >= 30, "idle time reaches the application while an alert is open");
        Check(gUpdates > 0, "and so does the window's redraw");
        Check(Height(w) == key_height, "the key window keeps its size");

        /* A key that could not be kept: a caution, and what to do about it. */
        ab_string(kStrErrSave, NULL, "-34", error, sizeof(error));
        ab_string(kStrErrSaveHint, NULL, NULL, explanation, sizeof(explanation));
        Check(strstr(explanation, "free space") != NULL, "the key-saving alert says what to check");
        Expect(w);
        gKey = KEY_RETURN;
        gShot = "alert-save";
        ab_modal_alert(kAlertCautionAlert, error, explanation, TestEvents);
        Done();
        gKey = KEY_ESCAPE;
    }

    memset(&view, 0, sizeof(view));
    view.mode = AB_VIEW_STATUS;
    strcpy(view.name, "Media G4");
    ab_string(kStrReady, NULL, NULL, view.status, sizeof(view.status));
    view.lamp = AB_LAMP_IDLE;
    ab_window_set_view(&view);
    Show("status-ready", w);
    WindowTextFits("status-ready");
    Check(Height(w) < key_height, "the status window is smaller than the key window");

    ab_string(kStrPlaying, "192.0.2.220", NULL, view.status, sizeof(view.status));
    view.lamp = AB_LAMP_PLAYING;
    ab_window_set_view(&view);
    Show("status-playing", w);
    WindowTextFits("status-playing");
    Check(Meter(w) == -1, "no volume meter before the sender sets a volume");

    /* The close box hides AirBeige's only window; the Window menu must bring it back. */
    ab_window_hide();
    Check(!((WindowPeek)w)->visible, "closing hides the window");
    ab_window_show();
    Check(((WindowPeek)w)->visible && FrontWindow() == w, "Window \xC4 AirBeige Status shows it again, in front");

    /* The receiver's idle work runs from these events, so a dialog must pass
       them on for as long as it is open, and the window's redraw with them. */
    Expect(w);
    ab_window_choose_file(TestEvents);
    Done();
    Check(gNulls >= 30, "idle time reaches the application while the Open dialog is open");
    Check(gUpdates > 0, "and so does the window's redraw");
    Expect(w);
    {
        int result = ab_prefs_window_run(TestEvents, NULL, NULL);
        Done();
        Check(result == 0, "Escape cancels Preferences");
    }
    Check(gNulls >= 30, "idle time reaches the application while Preferences is open");
    Check(gUpdates > 0, "and so does the window's redraw");

    {
        /* Today's real figures, as the application formats them. */
        static const char *const values[AB_VIEW_ROWS] = {
            "192.0.2.149", "24,778, 2 late, all recovered", "within 3 ms of the sender",
            "3 min 19 s", "112 \xB5s a packet", "AirPlay 1005" };
        static const short labels[AB_VIEW_ROWS] = {
            kStrAddress, kStrPackets, kStrTiming, kStrPlayingFor, kStrDecoding, kStrSender };
        short closed_height, i;
        ab_string(kStrVolume, "\xD0" "20", NULL, view.volume, sizeof(view.volume));
        view.volume_level = 26;
        for (i = 0; i < AB_VIEW_ROWS; i++) {
            ab_string(labels[i], NULL, NULL, view.label[i], sizeof(view.label[0]));
            strcpy(view.value[i], values[i]);
        }
        view.rows = AB_VIEW_ROWS;
        ab_window_set_view(&view);
        Show("status-volume", w);
        Check(Meter(w) == 26, "the volume meter shows the sender's level");
        closed_height = Height(w);
        view.details_open = 1;
        ab_window_set_view(&view);
        Show("status-details", w);
        WindowTextFits("status-details");
        Check(HelpAt(w, 70, 30) == kHelpStatus && HelpAt(w, 200, 75) == kHelpVolume
            && HelpAt(w, 40, 96) == kHelpDetailsHide && HelpAt(w, 150, 140) == kHelpDetails,
            "each part of the status window has its own balloon");
        Check(Height(w) > closed_height + AB_VIEW_ROWS * 14, "opening Details makes room for every line");
        view.details_open = 0;
        ab_window_set_view(&view);
        Check(Height(w) == closed_height, "closing Details gives the room back");

        /* The longest each line gets in use: a File Sharing name of 30
           characters (31 is the most), the status with no network, and the
           Details of a three-hour session with losses. */
        strcpy(view.name, "Andrey Subbotin\xD5s Power Mac G4");
        ab_string(kStrNoNetwork, NULL, NULL, view.status, sizeof(view.status));
        view.lamp = AB_LAMP_NONE;
        ab_string(kStrPacketsLate, "1,350,000", "1,250", view.value[1], sizeof(view.value[0]));
        strcpy(view.value[2], "within 15 ms of the sender");
        strcpy(view.value[3], "180 min 59 s");
        strcpy(view.value[4], "1250 \xB5s a packet");
        view.details_open = 1;
        ab_window_set_view(&view);
        Show("status-longest", w);
        WindowTextFits("status at its longest");
        ab_string(kStrPacketsLost, "1,350,000", "1,250", view.value[1], sizeof(view.value[0]));
        ab_window_set_view(&view);
        WindowTextFits("status with losses");
    }

    ab_window_close();
    MenusMatch();
    {
        short id, i, empty = 0;
        Str255 s;
        for (id = 128; id <= 131; id++)
            Check(GetResource('hmnu', id) != NULL, id == 128 ? "the Apple menu has Balloon Help" : id == 129 ? "the File menu has Balloon Help"
                : id == 130 ? "the Edit menu has Balloon Help" : "the Window menu has Balloon Help");
        for (i = kHelpDrop; i <= kHelpDetails; i++) {
            GetIndString(s, 129, i);
            if (!s[0]) empty++;
        }
        Check(empty == 0, "every window balloon has its text");
    }

    {
        DialogRef about = ab_about_create();
        Handle text = GetResource('TEXT', 128);
        Check(about != NULL, "the About box opens");
        if (about) {
            DialogItemType type;
            Handle h;
            Rect ok, text;
            GetDialogItem(about, 2, &type, &h, &text);
            GetDialogItem(about, 1, &type, &h, &ok);
            Check(ok.top - text.bottom >= 16, "the text keeps at least 16 pixels clear of the buttons");
            LabelsFit(about, "About");
            EscapeCloses(about, "About");
            DialogHelp(about, 129, "About");
            {
                /* Each line drawn beside the icon must fit its text area with
                   room to grow, as button labels must: nothing stops an
                   overlong line at the area's edge, only at the window's. */
                char line[128], what[200];
                short spare = ab_about_spare(about, line, sizeof(line));
                snprintf(what, sizeof(what), "About: every line has 24 pixels to spare (tightest: \"%s\", %d)", line, spare);
                Check(spare >= 24, what);
            }
            DrawDialog(about);
            Show("about", GetDialogWindow(about));
            DisposeDialog(about);
        }
        /* The licences travel inside every copy of the application, as the MIT
           licence asks of its notice, besides the document shipped with it. */
        Check(text && GetHandleSize(text) > 9000 && memcmp(*text, "AirBeige", 8) == 0,
            "the licences are built in, starting with AirBeige's own");
        if (text) {
            HLock(text);
            Check(Find(*text, GetHandleSize(text), "BearSSL") && Find(*text, GetHandleSize(text), "Apple Lossless Audio Codec")
                && Find(*text, GetHandleSize(text), "mDNSResponder"), "and include BearSSL's, ALAC's and mDNSResponder's");
            /* mDNSResponder's MD5 code is in the application, and its OpenSSL
               and SSLeay licences ask for their notices with every binary. */
            Check(Find(*text, GetHandleSize(text), "The OpenSSL Project") && Find(*text, GetHandleSize(text), "Eric Young"),
                "and the OpenSSL and SSLeay notices for mDNSResponder's MD5 code");
            HUnlock(text);
        }
    }

    {
        FSSpec file;
        char path[256];
        DialogRef prefs;
        FSMakeFSSpec(0, 0, (ConstStr255Param)"\pout", &file);
        ab_full_path(&file, 0, path, sizeof(path));
        fprintf(gOut, "path %s\n", path);
        Check(strlen(path) > 4 && strcmp(path + strlen(path) - 4, ":out") == 0 && strchr(path, ':') != strrchr(path, ':'),
            "a full path runs from the volume to the file");
        TextFont(systemFont);
        ab_full_path(&file, 60, path, sizeof(path));
        fprintf(gOut, "short path %s\n", path);
        Check(strchr(path, (char)0xC9) != NULL && TextWidth(path, 0, (short)strlen(path)) <= 60,
            "a long path is shortened in the middle to fit");
        prefs = ab_prefs_window_create(1, &file, 13, 1);
        Check(prefs != NULL, "the Preferences dialog opens");
        if (prefs) {
            LabelsFit(prefs, "Preferences");
            DelayFieldFits(prefs);
            DialogHelp(prefs, 131, "Preferences");
            Check(ChooseActive(prefs), "with logging on, Choose\xC9 can be clicked");
            DrawDialog(prefs);
            Show("preferences", GetDialogWindow(prefs));
            DisposeDialog(prefs);
        }
        prefs = ab_prefs_window_create(0, NULL, 250, 0);
        if (prefs) {
            ControlHandle measure;
            Check(!ChooseActive(prefs), "with logging off, Choose\xC9 is dimmed");
            Check(GetDialogItemAsControl(prefs, 9, &measure) == noErr && (**measure).contrlHilite == 255,
                "while a sender is connected, Measure\xC9 is dimmed");
            DrawDialog(prefs);
            Show("preferences-off", GetDialogWindow(prefs));
            DisposeDialog(prefs);
        }
    }

    MeasureWindowStates();
    TypingInPreferences();
    BalloonTours();

    fprintf(gOut, gFailures ? "FAILED: %d failures\n" : "PASSED: %d failures\n", gFailures);
    fclose(gOut);
    return 0;
}
