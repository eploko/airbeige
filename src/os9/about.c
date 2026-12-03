#include "about.h"

#include <string.h>
#include <Appearance.h>
#include <ControlDefinitions.h>
#include <Controls.h>
#include <Icons.h>
#include <Resources.h>
#include "strings.h"

enum { kOK = 1, kAcknowledgements = 2, kAboutArea = 3, kLicenceArea = 2 };

/* Baselines below the text area's top: name, tagline and version; the
   credits; the copyright and licence. */
#define LINE 18
#define PARAGRAPH 26
#define CREDITS_BASELINE (16 + 2 * LINE + PARAGRAPH)
#define LEGAL_BASELINE (CREDITS_BASELINE + LINE + PARAGRAPH)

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
	ab_string(kStrCreditCode, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + CREDITS_BASELINE));
	ab_string(kStrCreditDesign, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + CREDITS_BASELINE + LINE));
	ab_string(kStrAboutCopyright, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + LEGAL_BASELINE));
	ab_string(kStrLicence, NULL, NULL, s, sizeof(s));
	Text(s, x, (short)(area.top + LEGAL_BASELINE + LINE));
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

static void Run(DialogRef dialog, int about)
{
	DialogItemIndex item = 0;
	if (!dialog) return;
	while (item != kOK) {
		ModalDialog(NULL, &item);
		if (about && item == kAcknowledgements) {
			DialogRef licences = ab_acknowledgements_create();
			Run(licences, 0);
		}
	}
	DisposeDialog(dialog);
}

void ab_about_run(void)
{
	Run(ab_about_create(), 1);
}
