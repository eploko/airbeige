/* The preferences file on the G4, through its own test file, never the real
   "AirBeige Preferences". Checks what AirBeige relies on: the key and
   settings survive a relaunch, the log file is still found after it is
   renamed (why it is kept as an alias), and a damaged file is replaced
   rather than leaving AirBeige unable to keep the key. Reports to "out". */
#include <string.h>
#include <Files.h>
#include <Folders.h>
#include <Script.h>
#include "log.h"
#include "prefs.h"

#define TEST_PREFS "AirBeige Test Preferences"

static int gFailures;

#define CHECK(cond, what) do { \
		if (cond) ab_log("PASS %s", what); \
		else { ab_log("FAIL %s (line %d)", what, __LINE__); gFailures++; } \
	} while (0)

static OSErr Spec(const char *name, FSSpec *spec)
{
	short vref;
	long dir;
	Str255 p;
	OSErr err = FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vref, &dir);
	if (err) return err;
	p[0] = (unsigned char)strlen(name);
	memcpy(p + 1, name, p[0]);
	return FSMakeFSSpec(vref, dir, p, spec);
}

static int SameName(const FSSpec *spec, const char *name)
{
	return spec->name[0] == strlen(name) && memcmp(spec->name + 1, name, spec->name[0]) == 0;
}

int main(void)
{
	FSSpec test, real, log1, found;
	CInfoPBRec before, after;
	int real_exists;
	uint8_t key[1193], back[1400];
	ab_settings s, t;
	size_t i;
	short ref;
	long n;
	const char junk[] = "This is not a resource fork. It never was one, and it will not become one now.";

	ab_log_open("out");
	ab_log("Preferences test on \"%s\"", TEST_PREFS);

	/* The user's own preferences must come through untouched. */
	real_exists = Spec("AirBeige Preferences", &real) == noErr;
	memset(&before, 0, sizeof(before));
	if (real_exists) {
		before.hFileInfo.ioNamePtr = real.name;
		before.hFileInfo.ioVRefNum = real.vRefNum;
		before.hFileInfo.ioDirID = real.parID;
		PBGetCatInfoSync(&before);
	}

	if (Spec(TEST_PREFS, &test) == noErr) FSpDelete(&test);

	/* A first launch: no file yet. */
	CHECK(ab_prefs_init(TEST_PREFS) == noErr, "a missing preferences file is created");
	CHECK(Spec(TEST_PREFS, &test) == noErr, "the file is in the Preferences folder");
	CHECK(ab_prefs_key(back, sizeof(back)) == 0, "a new file holds no key");
	ab_prefs_settings(&s);
	CHECK(!s.log_enabled && !s.details_open && !s.window_top && !s.window_left, "a new file gives the defaults: no log, details closed");

	/* The key, as the drop window stores it, comes back after a relaunch. */
	for (i = 0; i < sizeof(key); i++) key[i] = (uint8_t)(i * 31 + 7);
	CHECK(ab_prefs_set_key(key, sizeof(key)) == noErr, "the key is stored");
	CHECK(ab_prefs_init(TEST_PREFS) == noErr, "a second launch opens the same file");
	CHECK(ab_prefs_key(back, sizeof(back)) == sizeof(key) && memcmp(back, key, sizeof(key)) == 0,
		"the key comes back byte for byte after a relaunch");
	CHECK(ab_prefs_key(back, 100) == 0, "a key that does not fit the caller's buffer is not returned");
	CHECK(ab_prefs_set_key(key, 600) == noErr && ab_prefs_key(back, sizeof(back)) == 600,
		"storing a key again replaces it");

	/* Settings, including a window above or left of the main screen. */
	s.log_enabled = 1; s.details_open = 1; s.window_top = -20; s.window_left = 1700;
	CHECK(ab_prefs_set_settings(&s) == noErr, "settings are stored");
	ab_prefs_settings(&t);
	CHECK(t.log_enabled && t.details_open && t.window_top == -20 && t.window_left == 1700, "settings come back as stored");
	s.log_enabled = 0;
	ab_prefs_set_settings(&s);
	ab_prefs_settings(&t);
	CHECK(!t.log_enabled && t.details_open, "turning logging off sticks, and leaves the rest");

	/* The log file is found after it is renamed. */
	Spec("AirBeige Test Log", &log1);
	FSpDelete(&log1);
	CHECK(FSpCreate(&log1, 'ttxt', 'TEXT', smSystemScript) == noErr, "a log file is made");
	CHECK(ab_prefs_set_log_file(&log1) == noErr, "its alias is stored");
	CHECK(ab_prefs_log_file(&found) && SameName(&found, "AirBeige Test Log"), "the alias finds the log file");
	CHECK(FSpRename(&log1, (ConstStr255Param)"\pAirBeige Test Log 2") == noErr, "the log file is renamed");
	CHECK(ab_prefs_log_file(&found) && SameName(&found, "AirBeige Test Log 2"), "the alias finds it under its new name");
	FSpDelete(&found);
	CHECK(!ab_prefs_log_file(&found), "a deleted log file is reported as missing");

	/* A damaged file is replaced, and works again. */
	ref = 0;
	CHECK(FSpOpenRF(&test, fsRdWrPerm, &ref) == noErr, "the test file's resource fork opens for damaging");
	n = sizeof(junk);
	SetEOF(ref, 0);
	FSWrite(ref, &n, junk);
	FSClose(ref);
	CHECK(ab_prefs_init(TEST_PREFS) == noErr, "a damaged file is replaced at launch");
	CHECK(ab_prefs_key(back, sizeof(back)) == 0, "the replacement holds no key, so AirBeige asks again");
	ab_prefs_settings(&t);
	CHECK(!t.log_enabled && !t.details_open, "the replacement gives the defaults");
	CHECK(ab_prefs_set_key(key, sizeof(key)) == noErr && ab_prefs_key(back, sizeof(back)) == sizeof(key),
		"the replacement takes a key again");

	CHECK(FSpDelete(&test) == noErr, "the test file is removed");

	if (real_exists) {
		memset(&after, 0, sizeof(after));
		after.hFileInfo.ioNamePtr = real.name;
		after.hFileInfo.ioVRefNum = real.vRefNum;
		after.hFileInfo.ioDirID = real.parID;
		PBGetCatInfoSync(&after);
		CHECK(after.hFileInfo.ioFlMdDat == before.hFileInfo.ioFlMdDat, "the real AirBeige Preferences were not touched");
	} else {
		CHECK(Spec("AirBeige Preferences", &real) == fnfErr, "no real AirBeige Preferences were created");
	}

	ab_log(gFailures ? "FAILED: %d failures" : "PASSED: %d failures", gFailures);
	ab_log_close();
	return 0;
}
