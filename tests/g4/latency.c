/* Measures the sound output delay with the G4's line out cabled to its own
   line in, through measure.c, the code behind Preferences' Measure…, and
   logs every click and the result. It listens through the input named
   "line" if there is one.

   It plays short clicks through the G4's speaker and line out at a fixed
   system volume (AB_MEASURE_VOLUME), and puts the volume back afterwards. */
#include "log.h"
#include "measure.h"
#include "playback.h"

int main(void)
{
	ab_measure_sources sources;
	ab_measure_result result;

	ab_log_open("out");
	ab_measure_list_sources(&sources);
	if (!sources.line) ab_log("Input: no source named \"line\"; recording from the selected one");
	ab_measure_run(sources.line, NULL, NULL, &result);
	if (result.status == AB_MEASURE_OK) {
		ab_log("PASS output delay %ld us (%d of %d clicks, %ld..%ld us); AB_PLAYBACK_OUTPUT_LATENCY_US is %ld",
			(long)result.delay_us, result.heard, result.clicks, (long)result.min_us, (long)result.max_us,
			(long)AB_PLAYBACK_OUTPUT_LATENCY_US);
	} else if (result.status == AB_MEASURE_NOT_HEARD) {
		ab_log("FAIL found %d of %d clicks: is the cable in line out and line in?", result.heard, result.clicks);
	} else {
		ab_log("FAIL status %d, error %d", (int)result.status, result.err);
	}
	ab_log("Done");
	ab_log_close();
	return 0;
}
