/* AirBeige's menus and wording.
   Written in UTF-8; the build converts it to Mac Roman escapes
   (tools/rez_macroman.py), so a character Mac Roman lacks stops the build.
   The string indices are named in strings.h; keep the two in step. */
#include "Menus.r"
#include "MacTypes.r"
#include "Dialogs.r"
#include "Controls.r"

/* A MENU's enable flags here are 31 bits for items 31 down to 1, so item n
   is bit n - 1: 0x7FFFFFFD clears bit 1, disabling item 2. */
resource 'MBAR' (128) {
	{ 128, 129, 130, 131 }
};

resource 'MENU' (128, "Apple") {
	128, textMenuProc, 0x7FFFFFFD, enabled, apple,
	{
		"About AirBeige…", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain
	}
};

resource 'MENU' (129, "File") {
	129, textMenuProc, 0x7FFFFFF5, enabled, "File",
	{
		"Open Key File…", noIcon, "O", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Close Window", noIcon, "W", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Quit", noIcon, "Q", noMark, plain
	}
};

resource 'MENU' (130, "Edit") {
	130, textMenuProc, 0x7FFFFFBD, enabled, "Edit",
	{
		"Undo", noIcon, "Z", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Cut", noIcon, "X", noMark, plain;
		"Copy", noIcon, "C", noMark, plain;
		"Paste", noIcon, "V", noMark, plain;
		"Clear", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Preferences…", noIcon, noKey, noMark, plain
	}
};

resource 'MENU' (131, "Window") {
	131, textMenuProc, allEnabled, enabled, "Window",
	{
		"AirBeige Status", noIcon, "1", noMark, plain
	}
};

resource 'STR#' (128, "Wording") {
	{
		/* 1-4: first start */
		"AirBeige needs the AirPort Express key before it can accept AirPlay streams.";
		"Drop the key file here";
		"a text file starting “BEGIN RSA PRIVATE KEY”";
		"Choose File…";
		/* 5-8: when the key file is wrong */
		"“^0” holds no RSA private key in PEM form. Try another file.";
		"“^0” holds an RSA key, but not the AirPort Express key. Try another file.";
		"AirBeige couldn’t read “^0” (error ^1).";
		"AirBeige couldn’t save the key in its preferences file (error ^1). It will ask for it again next time.";
		/* 9-13: status line */
		"Starting…";
		"Ready for AirPlay";
		"Connected to ^0";
		"Playing from ^0";
		"No network. Check the TCP/IP control panel.";
		/* 14-16: window titles */
		"AirBeige";
		"AirBeige Preferences";
		"Acknowledgements";
		/* 17-18: About box */
		"AirPlay capability for beige boxes";
		"© 2026 Andrey Subbotin";
		/* 19-22: Preferences */
		"Write a log file to:";
		"Choose…";
		"AirBeige Log";
		"Save the AirBeige log as:";
		/* 23-36: the status window's volume and Details */
		"Volume ^0 dB";
		"Details";
		"Address";
		"Packets";
		"^0, ^1 late, all recovered";
		"^0, ^1 lost";
		"Timing";
		"within ^0 ms of the sender";
		"Playing for";
		"^0 min ^1 s";
		"Decoding";
		"^0 µs a packet";
		"Sender";
		"AirPlay ^0";
		/* 37-41: About box */
		"Version ^0";
		"Written by Claude Code";
		"Directed by Andrey Subbotin";
		"Free software under the MIT licence";
		"http://subbotin.me/projects/airbeige"
	}
};

/* About AirBeige: the icon and wording are drawn into item 3; item 4 lies
   over the link, sized to it at run time, so a click on it opens the page. */
resource 'DLOG' (129, "About") {
	{ 0, 0, 230, 336 }, dBoxProc, invisible, noGoAway, 0, 129, "", centerMainScreen
};

resource 'DITL' (129, "About") {
	{
		{ 196, 250, 216, 320 }, Button { enabled, "OK" };
		{ 196, 70, 216, 236 }, Button { enabled, "Acknowledgements…" };
		{ 12, 12, 178, 324 }, UserItem { disabled };
		{ 157, 64, 173, 324 }, UserItem { enabled }
	}
};

/* Both dialogs draw with the Platinum background and an embedding control
   hierarchy, which the scrolling text box (it holds a scroll bar) needs. */
resource 'dlgx' (129) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

resource 'dlgx' (130) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

/* Acknowledgements: item 2 is Appearance's scrolling text box (procID 432,
   kControlScrollTextBoxProc), its value the 'TEXT' resource it shows. As a
   dialog item, ModalDialog tracks its scroll bar. */
resource 'CNTL' (130, "Licences") {
	{ 12, 12, 304, 450 }, 128, visible, 0, 0, 432, 0, ""
};

resource 'DLOG' (130, "Acknowledgements") {
	{ 0, 0, 352, 462 }, movableDBoxProc, invisible, noGoAway, 0, 130, "", centerMainScreen
};

resource 'DITL' (130, "Acknowledgements") {
	{
		{ 318, 378, 338, 448 }, Button { enabled, "OK" };
		{ 12, 12, 304, 450 }, Control { enabled, 130 }
	}
};

/* Preferences: the checkbox and Choose… take their titles from 'STR#' 128 at
   run time; item 4 draws the log file's location. */
resource 'dlgx' (131) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

resource 'DLOG' (131, "Preferences") {
	{ 0, 0, 150, 372 }, movableDBoxProc, invisible, noGoAway, 0, 131, "", centerMainScreen
};

resource 'DITL' (131, "Preferences") {
	{
		{ 116, 288, 136, 358 }, Button { enabled, "OK" };
		{ 116, 204, 136, 274 }, Button { enabled, "Cancel" };
		{ 14, 14, 32, 340 }, CheckBox { enabled, "" };
		{ 40, 32, 60, 358 }, UserItem { disabled };
		{ 70, 32, 90, 132 }, Button { enabled, "" }
	}
};
