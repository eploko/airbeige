#ifndef AIRBEIGE_VOLUME_H
#define AIRBEIGE_VOLUME_H

#include <stdint.h>
#include "rtsp.h"

/* AirPlay volume to the G4's system volume. Senders send decibels in a
   SET_PARAMETER body ("volume: -20.000000"): 0 is loudest, -30 quietest, and
   -144 means mute (shairport-sync common.c:1626-1657). The Sound Manager's
   default output volume runs from 0 to 0x0100 per channel. AirPlay's 0 dB is
   full volume, and the scale is treated as linear in amplitude. */

#define AB_VOLUME_MUTE_CDB (-14400)
#define AB_VOLUME_MIN_CDB (-3000)
#define AB_VOLUME_FULL_LEVEL 0x0100

/* Finds a "volume: <decimal>" line in a text/parameters body and returns it in
   hundredths of a decibel. Returns 1 if found and well-formed. */
int ab_volume_parse(ab_span body, int32_t *centi_db);

/* Maps hundredths of a decibel to a Sound Manager level: 0 for mute, otherwise
   256 * 10^(dB/20) rounded, at least 1. Values above 0 dB count as 0 dB and
   values below -30 dB (other than mute) as -30 dB. Uses floating point: call
   at task time on the G4. */
uint16_t ab_volume_level(int32_t centi_db);

#endif
