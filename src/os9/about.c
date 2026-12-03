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
   three lines of credits; the copyright and licence. */
#define LINE 18
#define PARAGRAPH 26
#define CREDITS_BASELINE (16 + 2 * LINE + PARAGRAPH)
#define LEGAL_BASELINE (CREDITS_BASELINE + 2 * LINE + PARAGRAPH)

/* The text starts this far into the area, clear of the icon. */
#define TEXT_LEFT 52

/* Every line of the About box, as DrawAbout draws it and ab_about_spare
   measures it. Only the version's string has a ^0, the version itself. */
static const struct {
	ThemeFontID font;
	short string;
	short baseline;
} kLines[] = {
	{ kThemeEmphasizedSystemFont, kStrTitleMain, 16 },
	{ kThemeSystemFont, kStrAboutTag, 16 + LINE },
	{ kThemeSystemFont, kStrVersion, 16 + 2 * LINE },
	{ kThemeSystemFont, kStrCreditCode, CREDITS_BASELINE },
	{ kThemeSystemFont, kStrCreditDesign, CREDITS_BASELINE + LINE },
	{ kThemeSystemFont, kStrCreditDesignBy, CREDITS_BASELINE + 2 * LINE },
	{ kThemeSystemFont, kStrAboutCopyright, LEGAL_BASELINE },
	{ kThemeSystemFont, kStrLicence, LEGAL_BASELINE + LINE }
};
#define LINES (sizeof(kLines) / sizeof(kLines[0]))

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
	size_t i;
	GetDialogItem(dialog, item, &type, &h, &area);
	SetRect(&icon, area.left + 4, area.top + 4, area.left + 36, area.top + 36);
	PlotIconID(&icon, kAlignNone, kTransformNone, 128);
	Version(version, sizeof(version));
	for (i = 0; i < LINES; i++) {
		UseThemeFont(kLines[i].font, smSystemScript);
		ab_string(kLines[i].string, version, NULL, s, sizeof(s));
		Text(s, (short)(area.left + TEXT_LEFT), (short)(area.top + kLines[i].baseline));
	}
	UseThemeFont(kThemeSystemFont, smSystemScript);
}

short ab_about_spare(DialogRef dialog, char *tightest, size_t cap)
{
	DialogItemType type;
	Handle h;
	Rect area;
	char s[128], version[16];
	short worst = 32767;
	size_t i;
	GrafPtr saved;
	GetDialogItem(dialog, kAboutArea, &type, &h, &area);
	Version(version, sizeof(version));
	GetPort(&saved);
	SetPort((GrafPtr)GetDialogPort(dialog));
	tightest[0] = 0;
	for (i = 0; i < LINES; i++) {
		short room;
		UseThemeFont(kLines[i].font, smSystemScript);
		ab_string(kLines[i].string, version, NULL, s, sizeof(s));
		room = (short)(area.right - area.left - TEXT_LEFT - TextWidth(s, 0, (short)strlen(s)));
		if (room < worst) {
			worst = room;
			strncpy(tightest, s, cap - 1);
			tightest[cap - 1] = 0;
		}
	}
	UseThemeFont(kThemeSystemFont, smSystemScript);
	SetPort(saved);
	return worst;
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
	SetDialogCancelItem(dialog, kOK); /* Escape and Command-period too: OK loses nothing */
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
	SetDialogCancelItem(dialog, kOK);
	ShowWindow(GetDialogWindow(dialog));
	return dialog;
}

static void Run(DialogRef dialog, int about, ab_modal_events events)
{
	DialogItemIndex item = 0;
	if (!dialog) return;
	while (item != kOK) {
		ab_modal_dialog(events, &item);
		if (about && item == kAcknowledgements) {
			DialogRef licences = ab_acknowledgements_create();
			Run(licences, 0, events);
		}
	}
	DisposeDialog(dialog);
}

void ab_about_run(ab_modal_events events)
{
	Run(ab_about_create(), 1, events);
}
