#include "drift.h"

#include <string.h>

void ab_drift_init(ab_drift *drift)
{
    memset(drift, 0, sizeof(*drift));
}

ab_drift_action ab_drift_update(ab_drift *drift, int32_t error_us, uint32_t frames)
{
    int32_t lowest = INT32_MAX, second_lowest = INT32_MAX;
    int32_t highest = INT32_MIN, second_highest = INT32_MIN;
    int32_t centred;
    int i;

    drift->errors_us[drift->next] = error_us;
    drift->next = (drift->next + 1) % AB_DRIFT_HISTORY;
    if (drift->count < AB_DRIFT_HISTORY) drift->count++;
    drift->frames_played += frames;

    for (i = 0; i < drift->count; i++) {
        int32_t e = drift->errors_us[i];
        if (e < lowest) { second_lowest = lowest; lowest = e; }
        else if (e < second_lowest) second_lowest = e;
        if (e > highest) { second_highest = highest; highest = e; }
        else if (e > second_highest) second_highest = e;
    }
    if (drift->count < 2) {
        second_lowest = lowest;
        second_highest = highest;
    }
    centred = (int32_t)(((int64_t)second_lowest + second_highest) / 2);
    drift->centred_us = centred;

    /* Big errors act only on a full, one-sided history: a single delayed
       callback must not throw audio away. */
    if (drift->count == AB_DRIFT_HISTORY && (lowest > 0 || highest < 0)) {
        if (centred > AB_DRIFT_RESYNC_US) return AB_DRIFT_SKIP_AHEAD;
        if (centred < -AB_DRIFT_RESYNC_US) return AB_DRIFT_WAIT;
    }
    if (drift->frames_played < AB_DRIFT_SETTLE_FRAMES) return AB_DRIFT_NONE;
    if (centred > AB_DRIFT_TOLERANCE_US) return AB_DRIFT_DROP_FRAME;
    if (centred < -AB_DRIFT_TOLERANCE_US) return AB_DRIFT_INSERT_FRAME;
    return AB_DRIFT_NONE;
}
