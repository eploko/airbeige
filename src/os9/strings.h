#ifndef AIRBEIGE_STRINGS_H
#define AIRBEIGE_STRINGS_H

#include <stddef.h>

/* AirBeige's wording: the 'STR#' 128 list in ui.r, in Mac Roman. */
enum {
    kStrFirstIntro = 1, kStrFirstDrop, kStrFirstHint, kStrFirstButton,
    kStrErrNotPem, kStrErrWrongKey, kStrErrRead, kStrErrSave,
    kStrStarting, kStrReady, kStrConnected, kStrPlaying, kStrNoNetwork,
    kStrTitleMain, kStrTitlePrefs,
    kStrAboutTag, kStrAboutCopyright,
    kStrPrefsLog, kStrPrefsChoose, kStrPrefsDefaultName, kStrPrefsSavePrompt,
    kStrVolume, kStrDetails, kStrAddress, kStrPackets, kStrPacketsLate, kStrPacketsLost,
    kStrTiming, kStrTimingWithin, kStrPlayingFor, kStrMinutes, kStrDecoding, kStrDecodingTime,
    kStrSender, kStrAirPlayVersion,
    kStrVersion, kStrCreditCode, kStrCreditDesign, kStrCreditDesignBy, kStrLicence,
    kStrErrNotPemHint, kStrErrTryAnother, kStrErrSaveHint,
    kStrPrefsDelay, kStrPrefsMs,
    kStrPrefsMeasure, kStrTitleMeasure,
    kStrMeasureIntro, kStrMeasureCable, kStrMeasureLoud, kStrMeasureListen, kStrMeasureButton,
    kStrMeasuring, kStrMeasureTimeLeft, kStrMeasureStop,
    kStrMeasureResult, kStrMeasureHeard, kStrMeasureRough, kStrMeasureUse, kStrMeasureAgain,
    kStrMeasureNotHeard, kStrMeasureNotHeardHint, kStrMeasureNoInput, kStrMeasureTypeIt, kStrMeasureNoFormat,
    kStrMeasureNoMemory, kStrMeasureNoMemoryHint, kStrMeasureFailed, kStrMeasureFailedHint, kStrOK,
    kStrPrefsFileName
};

/* The window's balloons: the 'STR#' 129 list in ui.r. */
enum {
    kHelpDrop = 1, kHelpChoose, kHelpStatus, kHelpVolume, kHelpDetailsShow, kHelpDetailsHide, kHelpDetails
};

/* The string at index, with each ^0 and ^1 replaced by arg0 and arg1 (which
   may be NULL when unused). Always NUL-terminated; cut short if out is. */
void ab_string(short index, const char *arg0, const char *arg1, char *out, size_t cap);

/* A C string as a Pascal string, cut at 255 characters. */
void ab_pstring(const char *s, unsigned char *out);

#endif
