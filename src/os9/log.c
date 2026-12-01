#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <Events.h>

static FILE *gFile;
static unsigned long gStartTicks;

void ab_log_open(const char *file_name)
{
	gStartTicks = TickCount();
	gFile = fopen(file_name, "w");
}

void ab_log(const char *format, ...)
{
	unsigned long ticks = TickCount() - gStartTicks;
	unsigned long seconds = ticks / 60, hundredths = (ticks % 60) * 100 / 60;
	va_list ap;

	printf("%5lu.%02lu ", seconds, hundredths);
	va_start(ap, format); vprintf(format, ap); va_end(ap);
	printf("\n");
	if (gFile) {
		fprintf(gFile, "%5lu.%02lu ", seconds, hundredths);
		va_start(ap, format); vfprintf(gFile, format, ap); va_end(ap);
		fprintf(gFile, "\n");
		fflush(gFile);
	}
}

void ab_log_close(void)
{
	if (gFile) fclose(gFile);
	gFile = NULL;
}
