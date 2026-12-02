/* What the Finder needs to show AirBeige's own icon: the owner resource for
   the creator code 'ABge', the bundle tying the application's file type to
   the icon family 128 (generated from src/os9/icons), and the version shown
   by Get Info. The file's "has bundle" flag is set after linking
   (tools/set_bundle_bit.py); without it the Finder ignores all of this. */
#include "Finder.r"
#include "MacTypes.r"

data 'ABge' (0, "Owner resource") {
	$"00"
};

resource 'BNDL' (128) {
	'ABge',
	0,
	{
		'ICN#', { 0, 128 },
		'FREF', { 0, 128 }
	}
};

resource 'FREF' (128) {
	'APPL',
	0,
	""
};

/* A placeholder until the release number is decided. */
resource 'vers' (1) {
	0x00, 0x10, development, 0x01,
	0,
	"0.1d1",
	"0.1d1, AirPlay for beige boxes"
};
