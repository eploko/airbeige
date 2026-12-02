/* AirBeige's menus and wording.
   Written in UTF-8; the build converts it to Mac Roman escapes
   (tools/rez_macroman.py), so a character Mac Roman lacks stops the build.
   The string indices are named in strings.h; keep the two in step. */
#include "Menus.r"
#include "MacTypes.r"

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
	129, textMenuProc, 0x7FFFFFFB, enabled, "File",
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
		"AirPlay ^0"
	}
};
