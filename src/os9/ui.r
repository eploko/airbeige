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
		"“^0” holds no RSA private key in PEM form.";
		"“^0” holds an RSA key, but not the AirPort Express key.";
		"AirBeige couldn’t read “^0” (error ^1).";
		"AirBeige couldn’t save the key in its preferences file (error ^1).";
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
		"Code by Claude";
		"Design, direction and testing";
		"by Andrey Subbotin";
		"Free software under the MIT licence";
		/* 42-44: what to do, under the key alerts */
		"The AirPort Express key is a text file starting “BEGIN RSA PRIVATE KEY”. Try another file.";
		"Try another file.";
		"Check that the startup disk has free space and isn’t locked; until then AirBeige will ask for the key each time it starts."
	}
};

/* About AirBeige: the icon and wording are drawn into item 3. Every edge
   shows 16 pixels from the frame to the nearest ink: the icon's art starts
   8 pixels in and 5 down from its cell, which about.c draws 4 pixels into
   item 3, and the OK button's outline reaches 6 pixels past its bounds. */
resource 'DLOG' (129, "About") {
	{ 0, 0, 233, 336 }, dBoxProc, invisible, noGoAway, 0, 129, "", centerMainScreen
};

resource 'DITL' (129, "About") {
	{
		{ 191, 244, 211, 314 }, Button { enabled, "OK" };
		{ 191, 64, 211, 230 }, Button { enabled, "Acknowledgements…" };
		{ 7, 4, 173, 320 }, UserItem { disabled }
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
   dialog item, ModalDialog tracks its scroll bar. Every edge shows 16
   pixels from the frame to the nearest ink: the box draws 1 pixel inside
   its bounds at the top and left and its scroll bar 4 outside at the right. */
resource 'CNTL' (130, "Licences") {
	{ 15, 15, 296, 441 }, 128, visible, 0, 0, 432, 0, ""
};

resource 'DLOG' (130, "Acknowledgements") {
	{ 0, 0, 352, 462 }, movableDBoxProc, invisible, noGoAway, 0, 130, "", centerMainScreen
};

resource 'DITL' (130, "Acknowledgements") {
	{
		{ 310, 370, 330, 440 }, Button { enabled, "OK" };
		{ 15, 15, 296, 441 }, Control { enabled, 130 }
	}
};

/* Preferences: the checkbox and Choose… take their titles from 'STR#' 128 at
   run time; item 4 draws the log file's location as plain text, under the
   checkbox's title. Every edge shows 16 pixels from the frame to the nearest
   ink: the checkbox's box starts 5 pixels in and 3 down from its bounds. */
resource 'dlgx' (131) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

resource 'DLOG' (131, "Preferences") {
	{ 0, 0, 137, 372 }, movableDBoxProc, invisible, noGoAway, 0, 131, "", centerMainScreen
};

resource 'DITL' (131, "Preferences") {
	{
		{ 95, 280, 115, 350 }, Button { enabled, "OK" };
		{ 95, 196, 115, 266 }, Button { enabled, "Cancel" };
		{ 10, 11, 28, 356 }, CheckBox { enabled, "" };
		{ 33, 31, 49, 356 }, UserItem { disabled };
		{ 55, 28, 75, 128 }, Button { enabled, "" }
	}
};
