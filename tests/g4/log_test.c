/* The log writer on the G4. The user's log must read properly in SimpleText
   (a TEXT file, CR line ends) and keep earlier sessions (appended, never
   emptied); the test builds' "out" must start empty each run, or LaunchAPPL
   would return stale results. Reports through its own stdio file, not the
   writer under test. */
#include <stdio.h>
#include <string.h>
#include <Files.h>
#include "log.h"

static FILE *gOut;
static int gFailures;

#define CHECK(cond, what) do { \
        if (cond) fprintf(gOut, "PASS %s\n", what); \
        else { fprintf(gOut, "FAIL %s (line %d)\n", what, __LINE__); gFailures++; } \
    } while (0)

static long ReadAll(const FSSpec *spec, char *buf, long cap)
{
    short ref;
    long n = cap;
    if (FSpOpenDF(spec, fsRdPerm, &ref) != noErr) return -1;
    FSRead(ref, &n, buf);
    FSClose(ref);
    return n;
}

static int Count(const char *buf, long n, char c)
{
    int k = 0;
    long i;
    for (i = 0; i < n; i++) k += buf[i] == c;
    return k;
}

int main(void)
{
    FSSpec spec, fresh;
    FInfo info;
    char buf[2048];
    long n;

    gOut = fopen("out", "w");
    if (!gOut) return 1;
    FSMakeFSSpec(0, 0, (ConstStr255Param)"\pAirBeige Test Log", &spec);
    FSpDelete(&spec);

    ab_log_open_file(&spec);
    ab_log("first session, line %d", 1);
    ab_log("first session, line %d", 2);
    ab_log_close();
    CHECK(FSpGetFInfo(&spec, &info) == noErr && info.fdType == 'TEXT' && info.fdCreator == 'ttxt',
        "the user's log is a SimpleText text file");
    ab_log_open_file(&spec);
    ab_log("second session");
    ab_log_close();
    n = ReadAll(&spec, buf, sizeof(buf));
    CHECK(n > 0 && Count(buf, n, '\r') == 3 && Count(buf, n, '\n') == 0, "three lines, each ending in CR, none in LF");
    CHECK(n > 0 && strstr(buf, "first session, line 1") && strstr(buf, "second session"), "a new session is appended, the old one kept");
    FSpDelete(&spec);

    FSMakeFSSpec(0, 0, (ConstStr255Param)"\pAirBeige Test Out", &fresh);
    ab_log_open("AirBeige Test Out");
    ab_log("a long line from an earlier run, which must not survive the next one");
    ab_log_close();
    ab_log_open("AirBeige Test Out");
    ab_log("new");
    ab_log_close();
    n = ReadAll(&fresh, buf, sizeof(buf));
    CHECK(n > 0 && n < 20 && Count(buf, n, '\n') == 1 && !strstr(buf, "earlier"), "a named test log starts empty, with LF line ends");
    FSpDelete(&fresh);

    /* Logging with no file open must be harmless: if it crashed, the
       summary below would never be written. */
    ab_log_open(NULL);
    ab_log("no file open");
    ab_log_close();

    fprintf(gOut, gFailures ? "FAILED: %d failures\n" : "PASSED: %d failures\n", gFailures);
    fclose(gOut);
    return 0;
}
