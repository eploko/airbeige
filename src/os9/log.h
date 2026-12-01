#ifndef AIRBEIGE_LOG_H
#define AIRBEIGE_LOG_H

/* Timestamped lines to the console window and the log file. Task time only:
   it uses stdio and the File Manager. */
void ab_log_open(const char *file_name);
void ab_log(const char *format, ...);
void ab_log_close(void);

#endif
