#include "modal.h"

#include <string.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Devices.h>
#include <Menus.h>
#include <Scrap.h>
#include <Sound.h>
#include <TextEdit.h>
#include <ToolUtils.h>
#include "menus.h"
#include "strings.h"

#define FIELD_MAX 255

/* The innermost loop running now: a loop can run inside another (an alert
   over a dialog), so ab_modal_dialog and ab_modal_alert restore what they
   replaced; ab_modal_nav leaves its handler in place, for the one Navigation
   Services call that follows. */
static ab_modal_events gEvents;
static DialogItemIndex gField;
static ab_modal_accepts gAccepts;
static ModalFilterUPP gFilter;
static NavEventUPP gNav;

static ControlHandle Field(DialogRef dialog)
{
    ControlHandle c;
    if (!dialog || !gField || GetDialogItemAsControl(dialog, gField, &c) != noErr) return NULL;
    return c;
}

static long FieldText(ControlHandle c, char *out, long cap)
{
    Size size = 0;
    if (GetControlDataSize(c, 0, kControlEditTextTextTag, &size) != noErr || size > cap) return -1;
    if (size && GetControlData(c, 0, kControlEditTextTextTag, size, out, &size) != noErr) return -1;
    return (long)size;
}

void ab_modal_field_text(DialogRef dialog, DialogItemIndex field, char *out, long cap)
{
    char text[FIELD_MAX + 1];
    ControlHandle c;
    long len = -1;
    if (GetDialogItemAsControl(dialog, field, &c) == noErr) len = FieldText(c, text, sizeof(text));
    if (len < 0) len = 0;
    if (len > cap - 1) len = cap - 1;
    memcpy(out, text, (size_t)len);
    out[len] = 0;
}

static int Selection(ControlHandle c, ControlEditTextSelectionRec *sel)
{
    Size size;
    return GetControlData(c, 0, kControlEditTextSelectionTag, sizeof(*sel), sel, &size) == noErr;
}

/* Whether putting insert in place of the field's selection leaves text the
   dialog accepts. */
static int Accepts(ControlHandle c, const char *insert, long n)
{
    char text[FIELD_MAX + 1], result[2 * FIELD_MAX + 2];
    ControlEditTextSelectionRec sel;
    long len;
    if (!gAccepts) return 1;
    len = FieldText(c, text, sizeof(text));
    if (len < 0 || !Selection(c, &sel) || sel.selStart < 0 || sel.selEnd > len || sel.selStart > sel.selEnd) return 0;
    if (len - (sel.selEnd - sel.selStart) + n > FIELD_MAX) return 0;
    memcpy(result, text, (size_t)sel.selStart);
    memcpy(result + sel.selStart, insert, (size_t)n);
    memcpy(result + sel.selStart + n, text + sel.selEnd, (size_t)(len - sel.selEnd));
    return gAccepts(result, len - (sel.selEnd - sel.selStart) + n);
}

static void Enable(MenuHandle m, short item, int on)
{
    if (!m) return;
    if (on) EnableItem(m, item);
    else DisableItem(m, item);
}

static int TitleOn(MenuHandle m)
{
    return m && ((**m).enableFlags & 1);
}

/* The menus while a dialog is in front: only what acts on the dialog. */
static void ModalMenus(DialogRef dialog)
{
    MenuHandle apple = GetMenuHandle(kAppleMenu), file = GetMenuHandle(kFileMenu);
    MenuHandle edit = GetMenuHandle(kEditMenu), window = GetMenuHandle(kWindowMenu);
    int titles = TitleOn(file) | TitleOn(edit) << 1 | TitleOn(window) << 2;
    ControlHandle c = Field(dialog);
    ControlEditTextSelectionRec sel;
    int selected = c && Selection(c, &sel) && sel.selStart < sel.selEnd;
    long offset;
    short i;
    Enable(apple, kAboutItem, 0);
    Enable(file, 0, 0);
    Enable(window, 0, 0);
    for (i = 1; i <= kPrefsItem; i++) Enable(edit, i, 0);
    Enable(edit, kCutItem, selected);
    Enable(edit, kCopyItem, selected);
    Enable(edit, kClearItem, selected);
    Enable(edit, kPasteItem, c && GetScrap(NULL, 'TEXT', &offset) > 0);
    Enable(edit, 0, gField != 0);
    if ((TitleOn(file) | TitleOn(edit) << 1 | TitleOn(window) << 2) != titles) DrawMenuBar();
}

/* Cut, Copy, Paste or Clear on the field, through its TextEdit record; the
   desk scrap is what other applications see. Returns 1 if the text changed. */
static int EditCommand(DialogRef dialog, short item)
{
    ControlHandle c = Field(dialog);
    TEHandle te = NULL;
    Size size;
    if (!c || GetControlData(c, 0, kControlEditTextTEHandleTag, sizeof(te), &te, &size) != noErr || !te) return 0;
    SetPort((GrafPtr)GetDialogPort(dialog)); /* TextEdit draws the change at once, in the current port */
    switch (item) {
    case kCutItem:
    case kCopyItem:
        TECopy(te);
        ZeroScrap();
        TEToScrap();
        if (item == kCopyItem) return 0;
        TEDelete(te);
        return 1;
    case kClearItem:
        TEDelete(te);
        return 1;
    case kPasteItem: {
        Handle h = NewHandle(0);
        long offset, len = h ? GetScrap(h, 'TEXT', &offset) : 0;
        int ok = len > 0 && len <= FIELD_MAX;
        if (ok) {
            HLock(h);
            ok = Accepts(c, *h, len);
            if (ok) {
                TEDelete(te);
                TEInsert(*h, len, te);
            }
        }
        if (h) DisposeHandle(h);
        if (!ok) SysBeep(1);
        return ok;
    }
    }
    return 0;
}

/* A menu command chosen while a dialog is in front. Returns 1 if the
   field's text changed. */
static int DoModalMenu(DialogRef dialog, long choice)
{
    short menu = HiWord(choice), item = LoWord(choice);
    int changed = 0;
    if (menu == kEditMenu) changed = EditCommand(dialog, item);
    else if (menu == kAppleMenu && item > kAboutItem + 1) {
        Str255 name;
        GetMenuItemText(GetMenuHandle(kAppleMenu), item, name);
        OpenDeskAcc(name);
    }
    HiliteMenu(0);
    return changed;
}

static int DefaultDimmed(DialogRef dialog)
{
    ControlHandle c;
    short item = GetDialogDefaultItem(dialog);
    return item > 0 && GetDialogItemAsControl(dialog, item, &c) == noErr && (**c).contrlHilite == 255;
}

static pascal Boolean Filter(DialogRef dialog, EventRecord *e, DialogItemIndex *item)
{
    WindowRef w;
    short part;
    gEvents(e);
    if (e->what == mouseDown) {
        part = FindWindow(e->where, &w);
        /* A movable modal dialog moves by its title bar, anywhere on the
           desktop; the click is then spent, so the dialog's loop sees nothing. */
        if (part == inDrag && w == GetDialogWindow(dialog)) {
            DragWindow(w, e->where, &(**GetGrayRgn()).rgnBBox);
            e->what = nullEvent;
            return false;
        }
        if (part == inMenuBar) {
            int changed;
            ModalMenus(dialog);
            changed = DoModalMenu(dialog, MenuSelect(e->where));
            e->what = nullEvent;
            if (changed) { *item = gField; return true; }
            return false;
        }
    } else if (e->what == keyDown || e->what == autoKey) {
        char c = (char)(e->message & charCodeMask);
        if ((e->modifiers & cmdKey) && c != '.') {
            int changed;
            ModalMenus(dialog);
            changed = DoModalMenu(dialog, MenuKey(c));
            e->what = nullEvent;
            if (changed) { *item = gField; return true; }
            return false;
        }
        if ((c == kReturnCharCode || c == kEnterCharCode) && DefaultDimmed(dialog)) {
            e->what = nullEvent;
            return false;
        }
        if (!(e->modifiers & cmdKey) && (unsigned char)c >= 0x20 && c != 0x7F && Field(dialog)
            && !Accepts(Field(dialog), &c, 1)) {
            SysBeep(1);
            e->what = nullEvent;
            return false;
        }
    }
    return StdFilterProc(dialog, e, item);
}

static pascal void Nav(NavEventCallbackMessage message, NavCBRecPtr params, void *context)
{
    (void)context;
    if (message == kNavCBEvent) gEvents(params->eventData.eventDataParms.event);
}

void ab_modal_dialog(ab_modal_events events, DialogItemIndex field, ab_modal_accepts accepts, DialogItemIndex *item)
{
    ab_modal_events outer = gEvents;
    DialogItemIndex outer_field = gField;
    ab_modal_accepts outer_accepts = gAccepts;
    if (!gFilter) gFilter = NewModalFilterUPP(Filter);
    gEvents = events;
    gField = field;
    gAccepts = accepts;
    ModalMenus(NULL);
    ModalDialog(gFilter, item);
    gEvents = outer;
    gField = outer_field;
    gAccepts = outer_accepts;
}

void ab_modal_alert(AlertType type, const char *error, const char *explanation, ab_modal_events events)
{
    AlertStdAlertParamRec params;
    Str255 e, x;
    DialogItemIndex item;
    ab_modal_events outer = gEvents;
    DialogItemIndex outer_field = gField;
    ab_modal_accepts outer_accepts = gAccepts;
    if (!gFilter) gFilter = NewModalFilterUPP(Filter);
    ab_pstring(error, e);
    ab_pstring(explanation, x);
    memset(&params, 0, sizeof(params));
    params.filterProc = gFilter;
    params.defaultText = (ConstStringPtr)kAlertDefaultOKText;
    params.defaultButton = kAlertStdAlertOKButton;
    params.position = kWindowDefaultPosition;
    gEvents = events;
    gField = 0;
    gAccepts = NULL;
    ModalMenus(NULL);
    StandardAlert(type, e, x[0] ? x : NULL, &params, &item);
    gEvents = outer;
    gField = outer_field;
    gAccepts = outer_accepts;
}

NavEventUPP ab_modal_nav(ab_modal_events events)
{
    if (!gNav) gNav = NewNavEventUPP(Nav);
    gEvents = events;
    return gNav;
}
