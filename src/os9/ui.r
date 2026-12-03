/* AirBeige's menus and wording.
   Written in UTF-8; the build converts it to Mac Roman escapes
   (tools/rez_macroman.py), so a character Mac Roman lacks stops the build.
   The string indices are named in strings.h; keep the two in step. */
#include "Menus.r"
#include "MacTypes.r"
#include "Dialogs.r"
#include "Controls.r"
#include "Balloons.r"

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
		/* 14-15: window titles */
		"AirBeige";
		"AirBeige Preferences";
		/* 16-17: About box */
		"AirPlay capability for beige boxes";
		"© 2026 Andrey Subbotin";
		/* 18-21: Preferences */
		"Write a log file to:";
		"Choose…";
		"AirBeige Log";
		"Save the AirBeige log as:";
		/* 22-35: the status window's volume and Details */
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
		/* 36-40: About box */
		"Version ^0";
		"Code by Claude";
		"Design, direction and testing";
		"by Andrey Subbotin";
		"Free software under the MIT licence";
		/* 41-43: what to do, under the key alerts */
		"The AirPort Express key is a text file starting “BEGIN RSA PRIVATE KEY”. Try another file.";
		"Try another file.";
		"Check that the startup disk has free space and isn’t locked; until then AirBeige will ask for the key each time it starts.";
		/* 44-46: Preferences' output delay */
		"Sound output delay:";
		"ms";
		"Measure…";
		/* 47-70: Measure Output Delay */
		"Measure Output Delay";
		"AirBeige can time how long this Mac takes to play a sound, by playing clicks and listening for them.";
		"1. Connect a cable from the sound output port to the sound input port.";
		"2. Turn down your speakers or amplifier: the clicks are loud.";
		"Listen through:";
		"Measure";
		"Measuring…";
		"Time left: ^0 s. Press Command-period to stop.";
		"Stop";
		"This Mac’s sound comes out ^0 ms after AirBeige sends it.";
		"AirBeige heard ^0 of ^1 clicks, all within ^2 µs of each other.";
		"That spread makes this result rough. Measure again to check it.";
		"Use ^0 ms";
		"Measure Again";
		"AirBeige didn’t hear the clicks.";
		"Check that the cable runs from the sound output port to the sound input port, and that Listen through names that input. You can also type the delay in Preferences.";
		"This Mac has no sound input, so AirBeige can’t measure the delay.";
		"You can type the delay in Preferences instead.";
		"This Mac’s sound input can’t record at CD quality, which measuring needs.";
		"There isn’t enough memory to record the clicks.";
		"Quit another application, then measure again.";
		"AirBeige couldn’t play or record sound (error ^0).";
		"Quit any other application that plays or records sound, then measure again.";
		"OK"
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
		{ 7, 4, 173, 320 }, UserItem { disabled };
		{ 0, 0, 0, 0 }, HelpItem { disabled, HMScanhdlg { 129 } }
	}
};

/* The dialogs draw with the Platinum background and Appearance's controls. */
resource 'dlgx' (129) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

/* Preferences: the checkbox, Choose… and the output delay's label and unit
   take their text from 'STR#' 128 at run time; item 4 draws the log file's
   location as plain text, under the checkbox's title. Every edge shows 16
   pixels from the frame to the nearest ink: the checkbox's box starts 5
   pixels in and 3 down from its bounds. The delay's field takes three digits;
   its frame is drawn 3 pixels outside its bounds. */
resource 'dlgx' (131) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

resource 'DLOG' (131, "Preferences") {
	{ 0, 0, 173, 372 }, movableDBoxProc, invisible, noGoAway, 0, 131, "", centerMainScreen
};

resource 'DITL' (131, "Preferences") {
	{
		{ 131, 280, 151, 350 }, Button { enabled, "OK" };
		{ 131, 196, 151, 266 }, Button { enabled, "Cancel" };
		{ 10, 11, 28, 356 }, CheckBox { enabled, "" };
		{ 33, 31, 49, 356 }, UserItem { disabled };
		{ 55, 28, 75, 128 }, Button { enabled, "" };
		{ 93, 11, 109, 162 }, StaticText { disabled, "" };
		{ 93, 173, 109, 205 }, EditText { enabled, "" };
		{ 93, 213, 109, 257 }, StaticText { disabled, "" };
		{ 91, 260, 111, 350 }, Button { enabled, "" };
		{ 0, 0, 0, 0 }, HelpItem { disabled, HMScanhdlg { 131 } }
	}
};

/* Balloon Help. Each menu's 'hmnu' starts with the balloon for items it
   does not list, then the menu's title, then one entry per item: its
   balloon when enabled, dimmed, checked and otherwise. Each dialog's 'hdlg'
   has one entry per item (tip, hot rectangle, then the same four), and the
   dialog finds it through the help item at the end of its 'DITL'. The
   window draws its own parts, so the application shows their balloons,
   from 'STR#' 129; the indices are named in strings.h. */
resource 'hmnu' (128, "Apple") {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMSkipItem { };
		HMStringItem { "Shows AirBeige’s version, credits and licence.", "", "", "" };
		HMSkipItem { }
	}
};

resource 'hmnu' (129, "File") {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { "Use this menu to give AirBeige its key, to close its window or to quit.", "", "", "" };
		HMStringItem { "Opens the file that holds the AirPort Express key, which AirBeige needs before it can accept AirPlay streams.",
			"Opens the file that holds the AirPort Express key. Not available because AirBeige already has the key.", "", "" };
		HMSkipItem { };
		HMStringItem { "Closes the AirBeige window. AirBeige keeps playing; choose AirBeige Status from the Window menu to see the window again.",
			"Closes the AirBeige window. Not available because the window is already closed.", "", "" };
		HMSkipItem { };
		HMStringItem { "Quits AirBeige. Anything playing to it stops.", "", "", "" }
	}
};

resource 'hmnu' (130, "Edit") {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { "Use this menu to open AirBeige’s preferences. AirBeige has nothing to edit.", "", "", "" };
		HMStringItem { "Undoes your last change.", "Undoes your last change. Not available because nothing in AirBeige can be changed here.", "", "" };
		HMSkipItem { };
		HMStringItem { "Removes the selection and puts it on the Clipboard.", "Removes the selection and puts it on the Clipboard. Not available because nothing in AirBeige can be edited.", "", "" };
		HMStringItem { "Copies the selection to the Clipboard.", "Copies the selection to the Clipboard. Not available because nothing in AirBeige can be selected.", "", "" };
		HMStringItem { "Puts the Clipboard’s contents at the insertion point.", "Puts the Clipboard’s contents at the insertion point. Not available because nothing in AirBeige can be edited.", "", "" };
		HMStringItem { "Removes the selection.", "Removes the selection. Not available because nothing in AirBeige can be edited.", "", "" };
		HMSkipItem { };
		HMStringItem { "Sets whether AirBeige writes a log file, and where.", "", "", "" }
	}
};

resource 'hmnu' (131, "Window") {
	HelpMgrVersion, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { "Use this menu to bring back AirBeige’s window.", "", "", "" };
		HMStringItem { "Shows the AirBeige window, with what AirBeige is playing.", "", "", "" }
	}
};

resource 'hdlg' (129, "About") {
	HelpMgrVersion, 0, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { { 201, 306 }, { 191, 244, 211, 314 }, "Closes this box.", "", "", "" };
		HMStringItem { { 40, 200 }, { 7, 4, 173, 320 }, "AirBeige’s name, version, credits and licence.", "AirBeige’s name, version, credits and licence.", "", "" }
	}
};

resource 'hdlg' (131, "Preferences") {
	HelpMgrVersion, 0, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { { 141, 342 }, { 131, 280, 151, 350 }, "Keeps these settings.", "Not available while the output delay is empty. Type a number of milliseconds first.", "", "" };
		HMStringItem { { 141, 258 }, { 131, 196, 151, 266 }, "Closes Preferences without changing anything.", "", "", "" };
		HMStringItem { { 19, 20 }, { 10, 11, 28, 356 }, "Turns on the log file: AirBeige writes what it does to the file shown below, which helps find problems.", "",
			"Turns off the log file.", "" };
		HMStringItem { { 41, 200 }, { 33, 31, 49, 356 }, "Where the log file goes.", "Where the log file goes.", "", "" };
		HMStringItem { { 65, 120 }, { 55, 28, 75, 128 }, "Picks where the log file goes.", "Picks where the log file goes. Not available while the log file is off.", "", "" };
		HMStringItem { { 101, 150 }, { 93, 11, 109, 162 }, "How long this Mac takes to play a sound once AirBeige hands it over. AirBeige plays that much earlier, so the sound keeps in step with the sender’s picture.",
			"How long this Mac takes to play a sound once AirBeige hands it over. AirBeige plays that much earlier, so the sound keeps in step with the sender’s picture.", "", "" };
		HMStringItem { { 101, 196 }, { 93, 173, 109, 205 }, "Type the output delay in milliseconds, from 0 to 999. It takes effect when you click OK, even while a sender is playing.", "", "", "" };
		HMStringItem { { 101, 236 }, { 93, 213, 109, 257 }, "Milliseconds: thousandths of a second.", "Milliseconds: thousandths of a second.", "", "" };
		HMStringItem { { 101, 342 }, { 91, 260, 111, 350 }, "Measures the output delay by playing clicks through a cable from the sound output to the sound input.",
			"Not available while a sender is connected.", "", "" }
	}
};

/* Measure Output Delay, over Preferences. Item 4 draws the wording, wrapped,
   and a caution icon for problems; the pop-up and the progress bar take
   turns under it. The buttons change their titles with the dialog's state
   (measure_window.c). Every edge shows 16 pixels from the frame to the
   nearest ink, as in Preferences. */
resource 'dlgx' (132) {
	versionZero { kDialogFlagsUseThemeBackground + kDialogFlagsUseControlHierarchy + kDialogFlagsUseThemeControls }
};

resource 'DLOG' (132, "Measure Output Delay") {
	{ 0, 0, 242, 372 }, movableDBoxProc, invisible, noGoAway, 0, 132, "", centerMainScreen
};

/* The pop-up of the sound input's sources (kControlPopupButtonProc with a
   fixed width): its menu is made at run time (-12345: none yet), its title,
   116 pixels wide, comes from 'STR#' 128. The title's ink starts 8 pixels
   into the bounds. */
resource 'CNTL' (132, "Listen through") {
	{ 160, 8, 180, 292 }, 0, visible, 116, -12345, 401, 0, ""
};

/* The progress bar (kControlProgressBarProc), under "Measuring…"; shown only
   while measuring. measure_window.c's BAR_TOP must match its top. Its frame
   reaches 3 pixels past the right of its bounds. */
resource 'CNTL' (133, "Progress") {
	{ 40, 16, 52, 353 }, 0, visible, 100, 0, 80, 0, ""
};

resource 'DITL' (132, "Measure Output Delay") {
	{
		{ 200, 230, 220, 350 }, Button { enabled, "" };
		{ 200, 148, 220, 218 }, Button { enabled, "Cancel" };
		{ 200, 13, 220, 133 }, Button { enabled, "" };
		{ 10, 13, 180, 356 }, UserItem { disabled };
		{ 160, 8, 180, 292 }, Control { enabled, 132 };
		{ 40, 16, 52, 353 }, Control { disabled, 133 };
		{ 0, 0, 0, 0 }, HelpItem { disabled, HMScanhdlg { 132 } }
	}
};

resource 'hdlg' (132, "Measure Output Delay") {
	HelpMgrVersion, 0, hmDefaultOptions, 0, 0,
	HMSkipItem { },
	{
		HMStringItem { { 210, 342 }, { 200, 230, 220, 350 }, "Does what it says: Measure plays the clicks, Stop ends the measuring, Use puts the result in Preferences, and OK closes this box.", "", "", "" };
		HMStringItem { { 210, 210 }, { 200, 148, 220, 218 }, "Closes this box without changing Preferences.", "", "", "" };
		HMStringItem { { 210, 125 }, { 200, 13, 220, 133 }, "Measures the output delay again.", "", "", "" };
		HMStringItem { { 40, 200 }, { 10, 13, 148, 356 }, "What to do, or what AirBeige measured.", "What to do, or what AirBeige measured.", "", "" };
		HMStringItem { { 170, 284 }, { 160, 8, 180, 292 }, "Picks the sound input the cable goes into.", "", "", "" };
		HMStringItem { { 46, 200 }, { 40, 16, 52, 353 }, "How much of the measuring is done.", "How much of the measuring is done.", "", "" }
	}
};

resource 'STR#' (129, "Balloons") {
	{
		"Drop the AirPort Express key file here. AirBeige needs the key before it can accept AirPlay streams.";
		"Finds the AirPort Express key file in an Open dialog.";
		"The name senders see in their AirPlay lists, and what AirBeige is doing. The light is green while audio plays.";
		"The volume the sender has set, which AirBeige applies to this Mac’s sound.";
		"Click to show details about the connection and the audio.";
		"Click to hide the details.";
		"This Mac’s address, the audio received, how closely playing follows the sender, how long it has played, the time to decode each packet and the sender’s AirPlay version."
	}
};

