#include "about.h"

#include <string.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Icons.h>
#include <InternetConfig.h>
#include <Resources.h>
#include "strings.h"

enum { kOK = 1, kAcknowledgements = 2, kAboutArea = 3, kLink = 4, kLicenceArea = 2 };

/* Baselines below the text area's top: name, tagline and version; the
   credits; the link on its own; the copyright and licence. */
#define LINE 18
#define PARAGRAPH 26
#define CREDITS_BASELINE (16 + 2 * LINE + PARAGRAPH)
#define LINK_BASELINE (CREDITS_BASELINE + LINE + PARAGRAPH)
#define LEGAL_BASELINE (LINK_BASELINE + PARAGRAPH)

static UserItemUPP gDrawUPP;

static void Text(const char *s, short left, short baseline)
{
	MoveTo(left, baseline);
	DrawText(s, 0, (short)strlen(s));
}

/* The short version string of 'vers' 1, after its fixed 6-byte header. */
static void Version(char *out, size_t cap)
{
	Handle h = GetResource('vers', 1);
	out[0] = 0;
	if (h && GetHandleSize(h) > 7) {
		const unsigned char *p = (const unsigned char *)*h + 6;
		size_t n = p[0] < cap - 1 ? p[0] : cap - 1;
		memcpy(out, p + 1, n);
		out[n] = 0;
	}
}

static pascal void DrawAbout(DialogRef dialog, DialogItemIndex item)
{
	DialogItemType type;
	Handle h;
	Rect area, icon;
	char s[128], version[16];
	short x;
	GetDialogItem(dialog, item, &type, &h, &area);
	SetRect(&icon, area.left + 4, area.top + 4, area.left + 36, area.top + 36);
	PlotIconID(&icon, kAlignNone, kTransformNone, 128);
	x = (short)(area.left + 52);
	UseThemeFont(kThemeEmphasizedSystemFont, smSystemScript);
	ab_string(kStrTitleMain, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + 16));
	UseThemeFont(kThemeSystemFont, smSystemScript);
	ab_string(kStrAboutTag, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + 34));
	Version(version, sizeof(version));
	ab_string(kStrVersion, version, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + 52));
	ab_string(kStrWrittenBy, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + CREDITS_BASELINE));
	ab_string(kStrDirectedBy, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + CREDITS_BASELINE + LINE));
	ab_string(kStrAboutCopyright, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + LEGAL_BASELINE));
	ab_string(kStrLicence, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + LEGAL_BASELINE + LINE));
	{
		/* The link, blue and underlined as on the web of the time. */
		RGBColor blue = { 0x0000, 0x0000, 0xCCCC }, black = { 0, 0, 0 };
		ab_string(kStrProjectUrl, NULL, NULL, s, sizeof(s));
		RGBForeColor(&blue);
		TextFace(underline);
		Text(s, x, (short)(area.top + LINK_BASELINE));
		TextFace(normal);
		RGBForeColor(&black);
	}
}

/* The link's item covers exactly the drawn address. */
static void PlaceLink(DialogRef dialog)
{
	DialogItemType type;
	Handle h;
	Rect area, link;
	char s[128];
	GrafPtr saved;
	GetDialogItem(dialog, kAboutArea, &type, &h, &area);
	GetPort(&saved);
	SetPort((GrafPtr)GetDialogPort(dialog));
	UseThemeFont(kThemeSystemFont, smSystemScript);
	ab_string(kStrProjectUrl, NULL, NULL, s, sizeof(s));
	link.left = (short)(area.left + 52);
	link.right = (short)(link.left + TextWidth(s, 0, (short)strlen(s)));
	link.bottom = (short)(area.top + LINK_BASELINE + 4);
	link.top = (short)(link.bottom - 16);
	SetPort(saved);
	GetDialogItem(dialog, kLink, &type, &h, &area);
	SetDialogItem(dialog, kLink, type, h, &link);
}

/* Opens the project page in the browser chosen in the Internet control panel. */
static void OpenLink(void)
{
	ICInstance ic;
	char url[128];
	long start = 0, end;
	ab_string(kStrProjectUrl, NULL, NULL, url, sizeof(url));
	end = (long)strlen(url);
	if (ICStart(&ic, 'ABge') != noErr) return;
	ICFindConfigFile(ic, 0, NULL);
	ICLaunchURL(ic, (ConstStr255Param)"\p", url, end, &start, &end);
	ICStop(ic);
}

DialogRef ab_about_create(void)
{
	DialogRef dialog = GetNewDialog(129, NULL, (WindowRef)-1);
	DialogItemType type;
	Handle h;
	Rect r;
	if (!dialog) return NULL;
	if (!gDrawUPP) gDrawUPP = NewUserItemUPP(DrawAbout);
	GetDialogItem(dialog, kAboutArea, &type, &h, &r);
	SetDialogItem(dialog, kAboutArea, type, (Handle)gDrawUPP, &r);
	PlaceLink(dialog);
	SetDialogDefaultItem(dialog, kOK);
	ShowWindow(GetDialogWindow(dialog));
	return dialog;
}

DialogRef ab_acknowledgements_create(void)
{
	DialogRef dialog = GetNewDialog(130, NULL, (WindowRef)-1);
	Str255 title;
	char s[64];
	SInt16 text_id = 128;
	ControlHandle box;
	if (!dialog) return NULL;
	ab_string(kStrTitleAck, NULL, NULL, s, sizeof(s));
	ab_pstring(s, title);
	SetWTitle(GetDialogWindow(dialog), title);
	if (GetDialogItemAsControl(dialog, kLicenceArea, &box) == noErr)
		SetControlData(box, kControlEntireControl, kControlScrollTextBoxContentsTag, sizeof(text_id), &text_id);
	SetDialogDefaultItem(dialog, kOK);
	ShowWindow(GetDialogWindow(dialog));
	return dialog;
}

/* The About box's events pass through here before the Dialog Manager. Under
   a control hierarchy an enabled user item becomes a user pane that reports
   no hit, so ModalDialog never answers a click on the link; the filter does.
   It also shows the pointing hand while the mouse is over the link. Anything
   else goes to the standard filter (Return and Enter for OK). */
static ModalFilterUPP gFilterUPP;
static int gOverLink;

static void LinkRect(DialogRef dialog, Rect *r)
{
	DialogItemType type;
	Handle h;
	GetDialogItem(dialog, kLink, &type, &h, r);
}

static void TrackCursor(DialogRef dialog)
{
	Point p;
	Rect link;
	int over;
	GetMouse(&p);
	LinkRect(dialog, &link);
	over = PtInRect(p, &link);
	if (over != gOverLink) {
		SetThemeCursor(over ? kThemePointingHandCursor : kThemeArrowCursor);
		gOverLink = over;
	}
}

static pascal Boolean AboutFilter(DialogRef dialog, EventRecord *e, DialogItemIndex *item)
{
	ModalFilterUPP standard;
	GrafPtr saved;
	Point p;
	Rect link;
	Boolean handled = false;
	GetPort(&saved);
	SetPort((GrafPtr)GetDialogPort(dialog));
	TrackCursor(dialog);
	if (e->what == mouseDown) {
		p = e->where;
		GlobalToLocal(&p);
		LinkRect(dialog, &link);
		if (PtInRect(p, &link)) {
			*item = kLink;
			handled = true;
		}
	}
	SetPort(saved);
	if (handled) return true;
	return GetStdFilterProc(&standard) == noErr && InvokeModalFilterUPP(dialog, e, item, standard);
}

DialogItemIndex ab_about_next_item(DialogRef about)
{
	DialogItemIndex item = 0;
	(void)about;
	if (!gFilterUPP) gFilterUPP = NewModalFilterUPP(AboutFilter);
	ModalDialog(gFilterUPP, &item);
	return item;
}

static void Run(DialogRef dialog, int about)
{
	DialogItemIndex item = 0;
	if (!dialog) return;
	while (item != kOK) {
		if (about) item = ab_about_next_item(dialog);
		else ModalDialog(NULL, &item);
		if (about && item == kLink) OpenLink();
		if (about && item == kAcknowledgements) {
			DialogRef licences = ab_acknowledgements_create();
			Run(licences, 0);
		}
	}
	if (about && gOverLink) {
		SetThemeCursor(kThemeArrowCursor);
		gOverLink = 0;
	}
	DisposeDialog(dialog);
}

void ab_about_run(void)
{
	Run(ab_about_create(), 1);
}
