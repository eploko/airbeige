#ifndef AIRBEIGE_LOG_H
#define AIRBEIGE_LOG_H

#include <Files.h>

/* Timestamped lines to a log file, when one is open.
   Task time only: it uses stdio and the File Manager. */

/* For tests and development builds: a fresh file of that name in the
   application's folder, emptied first, with LF line ends (what LaunchAPPL
   reads back as "out"). NULL: no log file, and lines go nowhere. */
void ab_log_open(const char *file_name);

/* The user's log, chosen in Preferences: created if missing as a SimpleText
   file, appended to, with Mac line ends (CR). */
void ab_log_open_file(const FSSpec *spec);

void ab_log(const char *format, ...);
void ab_log_close(void);

#endif
