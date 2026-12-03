#ifndef AIRBEIGE_PREFS_H
#define AIRBEIGE_PREFS_H

#include <stddef.h>
#include <stdint.h>
#include <Files.h>

/* AirBeige's preferences: a resource file in the System Folder's Preferences
   folder (type 'pref', creator 'ABge') holding the AirPort Express key in DER
   form ('AKey' 128), the settings ('ABpf' 128) and an alias to the log file
   ('alis' 128). Each call opens the file, reads or writes, and closes it, so
   nothing is left half-written if AirBeige stops. A file that cannot be
   opened as a resource file is replaced with an empty one. Task time only. */

typedef struct {
    int log_enabled;
    int details_open;
    short window_top, window_left;   /* 0, 0: not placed yet */
    short output_delay_ms;           /* 0..AB_PREFS_MAX_OUTPUT_DELAY_MS */
} ab_settings;

#define AB_PREFS_MAX_OUTPUT_DELAY_MS 999

/* Names the preferences file and creates it if missing. Returns noErr, or the
   error that left AirBeige without one (it then keeps defaults in memory). */
OSErr ab_prefs_init(const char *file_name);

/* The stored key's DER bytes. Returns its length, or 0 if none is stored or
   it is longer than cap. */
size_t ab_prefs_key(uint8_t *der, size_t cap);
OSErr ab_prefs_set_key(const uint8_t *der, size_t len);

/* Settings missing or unreadable come back as defaults: logging off, details
   closed, window not placed, output delay AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS.
   Settings stored before the output delay existed keep their values and get
   the default delay. */
void ab_prefs_settings(ab_settings *settings);
OSErr ab_prefs_set_settings(const ab_settings *settings);

/* The log file, found through its alias even after it or its folders were
   renamed or moved. Returns 1 and fills spec if the alias resolves. */
int ab_prefs_log_file(FSSpec *spec);
/* spec must name an existing file: an alias cannot point at nothing. */
OSErr ab_prefs_set_log_file(const FSSpec *spec);

#endif
