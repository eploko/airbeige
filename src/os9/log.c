#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <Events.h>
#include <Script.h>

static short gRef;          /* the open log file, or 0 */
static char gEol;
static unsigned long gStartTicks;

/* Opens spec for writing, creating it if missing; emptied or appended to. */
/* The clock starts with the first log of the run and keeps going when the
   log is reopened (logging turned on or off in Preferences). */
static void StartClock(void)
{
    if (!gStartTicks) gStartTicks = TickCount();
}

static void Open(const FSSpec *spec, int empty, char eol)
{
    OSErr err;
    StartClock();
    gRef = 0;
    gEol = eol;
    err = FSpCreate(spec, 'ttxt', 'TEXT', smSystemScript);
    if (err && err != dupFNErr) return;
    if (FSpOpenDF(spec, fsRdWrPerm, &gRef) != noErr) {
        gRef = 0;
        return;
    }
    if (empty) SetEOF(gRef, 0);
    else SetFPos(gRef, fsFromLEOF, 0);
}

void ab_log_open(const char *file_name)
{
    FSSpec spec;
    Str255 name;
    OSErr err;
    if (!file_name) {
        StartClock();
        gRef = 0;
        return;
    }
    name[0] = (unsigned char)strlen(file_name);
    memcpy(name + 1, file_name, name[0]);
    err = FSMakeFSSpec(0, 0, name, &spec);
    if (err && err != fnfErr) {
        StartClock();
        gRef = 0;
        return;
    }
    Open(&spec, 1, '\n');
}

void ab_log_open_file(const FSSpec *spec)
{
    Open(spec, 0, '\r');
}

void ab_log(const char *format, ...)
{
    unsigned long ticks = TickCount() - gStartTicks;
    char line[512];
    int n;
    long count;
    va_list ap;

    n = snprintf(line, sizeof(line), "%5lu.%02lu ", ticks / 60, (ticks % 60) * 100 / 60);
    va_start(ap, format);
    vsnprintf(line + n, sizeof(line) - (size_t)n - 1, format, ap);
    va_end(ap);
    if (gRef) {
        n = (int)strlen(line);
        line[n++] = gEol;
        count = n;
        FSWrite(gRef, &count, line);
    }
}

void ab_log_close(void)
{
    if (gRef) FSClose(gRef);
    gRef = 0;
}
