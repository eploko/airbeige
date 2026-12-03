/* The sound output delay with the G4's line out cabled to its own line in:
   through measure.c, then through the Measure Output Delay dialog as a user
   drives it. Needs the cable; plays short clicks through the speaker and
   line out at a fixed system volume (AB_MEASURE_VOLUME). Reports to "out".

   1. A measurement stopped after 2 seconds puts back the system volume, the
      input source and playthrough, as the dialog's Stop relies on.
   2. A whole measurement: every click and the delay are logged.
   3. The dialog: Measure, then Use, gives the same delay to within a millisecond,
      and senders are turned away (busy) only while it is open.
   4. The dialog: Measure, then Escape 3 seconds in, stops early and leaves
      the dialog open, with the volume and input put back. */
#include <stdio.h>
#include <string.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <Sound.h>
#include <SoundInput.h>
#include <TextEdit.h>
#include <Timer.h>
#include <Appearance.h>
#include "log.h"
#include "measure.h"
#include "measure_window.h"
#include "playback.h"

#define KEY_RETURN 0x240D  /* key code 0x24, character 0x0D */
#define KEY_ESCAPE 0x351B  /* key code 0x35, character 0x1B */

static int gFailures;

static void Check(int ok, const char *what)
{
    ab_log("%s %s", ok ? "PASS" : "FAIL", what);
    if (!ok) gFailures++;
}

typedef struct {
    long volume;
    short source, playthru;
} SoundState;

static void GetSoundState(SoundState *s)
{
    long ref = 0;
    memset(s, 0, sizeof(*s));
    GetDefaultOutputVolume(&s->volume);
    if (SPBOpenDevice(NULL, siReadPermission, &ref) == noErr) {
        SPBGetDeviceInfo(ref, siInputSource, &s->source);
        SPBGetDeviceInfo(ref, siPlayThruOnOff, &s->playthru);
        SPBCloseDevice(ref);
    }
}

static int SameSoundState(const SoundState *a, const SoundState *b)
{
    return a->volume == b->volume && a->source == b->source && a->playthru == b->playthru;
}

static int StopAfterTwoSeconds(long done_us, long total_us, void *context)
{
    (void)total_us;
    (void)context;
    return done_us >= 2000000;
}

/* Time Manager tasks post keys at interrupt time, as the keyboard driver
   does: one presses Escape partway through a measurement, another is the
   watchdog that ends a dialog left waiting. They run independently of the
   dialog, so a loop that stops passing events on still ends. */
static TMTask gKeyTask, gWatchdog;
static TimerUPP gKeyUPP;
static volatile long gTaskKey;

static pascal void PostTaskKey(TMTaskPtr task)
{
    (void)task;
    PostEvent(keyDown, gTaskKey);
}

static void PostKeyIn(TMTask *task, long key, long ms)
{
    if (!gKeyUPP) gKeyUPP = NewTimerUPP(PostTaskKey);
    memset(task, 0, sizeof(*task));
    task->tmAddr = gKeyUPP;
    gTaskKey = key;
    InsTime((QElemPtr)task);
    PrimeTime((QElemPtr)task, ms);
}

/* Stands in for the user: after 10 idle moments presses Return (Measure);
   after 10 more, which come only once the measurement has ended, presses
   gSecondKey. */
static int gNulls, gStage;
static long gSecondKey;
static int gStopIn;                /* ms after Measure to press Escape; 0: never */
static int gBusyCalls, gBusyOn, gBusyOff;
static unsigned long gMeasureStart, gMeasureEnd;

static void UserEvents(const EventRecord *e)
{
    if (e->what != nullEvent) return;
    gNulls++;
    if (gStage == 0 && gNulls >= 10) {
        gStage = 1;
        gMeasureStart = TickCount();
        if (gStopIn) PostKeyIn(&gKeyTask, KEY_ESCAPE, gStopIn);
        PostEvent(keyDown, KEY_RETURN);
    } else if (gStage == 1 && gNulls >= 20) {
        gStage = 2;
        gMeasureEnd = TickCount();
        PostEvent(keyDown, gSecondKey);
    }
}

static void Busy(int on)
{
    gBusyCalls++;
    if (on) gBusyOn = gBusyCalls;
    else gBusyOff = gBusyCalls;
}

static int RunDialog(long second_key, int stop_in, short *ms)
{
    int use;
    gNulls = gStage = 0;
    gSecondKey = second_key;
    gStopIn = stop_in;
    gBusyCalls = gBusyOn = gBusyOff = 0;
    PostKeyIn(&gWatchdog, KEY_ESCAPE, 60000);
    use = ab_measure_window_run(UserEvents, Busy, ms);
    RmvTime((QElemPtr)&gWatchdog);
    if (stop_in) RmvTime((QElemPtr)&gKeyTask);
    return use;
}

int main(void)
{
    ab_measure_sources sources;
    ab_measure_result result;
    SoundState before, after;
    char line[200];
    short ms = -1;
    int use;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    RegisterAppearanceClient();
    ab_log_open("out");

    ab_measure_list_sources(&sources);
    if (!sources.line) ab_log("Input: no source named \"line\"; recording from the selected one");

    GetSoundState(&before);
    ab_measure_run(sources.line, StopAfterTwoSeconds, NULL, &result);
    GetSoundState(&after);
    Check(result.status == AB_MEASURE_STOPPED, "a measurement stops when asked");
    snprintf(line, sizeof(line), "and puts back the system volume (0x%08lx), input source (%d) and playthrough (%d)",
        before.volume, before.source, before.playthru);
    Check(SameSoundState(&before, &after), line);

    ab_measure_run(sources.line, NULL, NULL, &result);
    if (result.status == AB_MEASURE_OK) {
        snprintf(line, sizeof(line), "output delay %ld us (%d of %d clicks, %ld..%ld us); the default is %d ms",
            (long)result.delay_us, result.heard, result.clicks, (long)result.min_us, (long)result.max_us,
            AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS);
        Check(1, line);
    } else if (result.status == AB_MEASURE_NOT_HEARD) {
        snprintf(line, sizeof(line), "found %d of %d clicks: is the cable in line out and line in?", result.heard, result.clicks);
        Check(0, line);
    } else {
        snprintf(line, sizeof(line), "measured: status %d, error %d", (int)result.status, result.err);
        Check(0, line);
    }

    use = RunDialog(KEY_RETURN, 0, &ms);
    snprintf(line, sizeof(line), "the dialog's Measure then Use gives %d ms (measured directly: %ld us)", ms, (long)result.delay_us);
    Check(use && result.status == AB_MEASURE_OK && ms >= (result.delay_us + 500) / 1000 - 1
        && ms <= (result.delay_us + 500) / 1000 + 1, line);
    Check(gBusyCalls == 2 && gBusyOn == 1 && gBusyOff == 2, "senders are turned away while the dialog is open, and taken again after");

    GetSoundState(&before);
    use = RunDialog(KEY_ESCAPE, 3000, &ms);
    GetSoundState(&after);
    snprintf(line, sizeof(line), "Escape 3 s into measuring stops it (%lu ticks from Measure to the dialog's next idle)",
        gMeasureEnd - gMeasureStart);
    Check(!use && gStage == 2 && gMeasureEnd - gMeasureStart < 6 * 60, line);
    Check(SameSoundState(&before, &after), "and the volume, input source and playthrough are put back");

    ab_log(gFailures ? "FAILED: %d failures" : "PASSED: %d failures", gFailures);
    ab_log_close();
    return 0;
}
