/* AirBeige's memory partition and process flags, replacing Retro68's default
   (1 MB, cannot run in the background). AirBeige must keep running while
   other applications are in front, and holds a 4-second playback ring. */
#include "Processes.r"

resource 'SIZE' (-1) {
    reserved,
    acceptSuspendResumeEvents,
    reserved,
    canBackground,
    multiFinderAware,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    isHighLevelEventAware,
    onlyLocalHLEvents,
    notStationeryAware,
    dontUseTextEditServices,
    reserved,
    reserved,
    reserved,
    4 * 1024 * 1024,
    3 * 1024 * 1024
};
