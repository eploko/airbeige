#include "prefs.h"

#include <string.h>
#include <Aliases.h>
#include <Folders.h>
#include <Memory.h>
#include <Resources.h>
#include <Script.h>
#include "log.h"
#include "playback.h"

#define CREATOR 'ABge'
#define KEY_TYPE 'AKey'
#define SETTINGS_TYPE 'ABpf'
#define ALIAS_TYPE 'alis'
#define RES_ID 128
/* Version, flags, window top, window left, and from version 2 the output
   delay in milliseconds: 16-bit big-endian each. */
#define SETTINGS_VERSION 2
#define SETTINGS_BYTES 10
#define SETTINGS_V1_BYTES 8

static FSSpec gSpec;
static int gHaveSpec;
static const unsigned char kNoName[1] = { 0 };

static OSErr CreateFile(void)
{
    FSpCreateResFile(&gSpec, CREATOR, 'pref', smSystemScript);
    return ResError();
}

/* Opens the preferences as the current resource file; Close puts back the
   one that was current. Returns -1 if it cannot be opened, with the reason
   in *err (taken before UseResFile, which clears ResError). */
static short Open(SInt8 permission, short *saved, OSErr *err)
{
    short ref;
    *saved = CurResFile();
    *err = fnfErr;
    if (!gHaveSpec) return -1;
    ref = FSpOpenResFile(&gSpec, permission);
    *err = ResError();
    if (ref == -1) {
        UseResFile(*saved);
        return -1;
    }
    UseResFile(ref);
    return ref;
}

static void Close(short ref, short saved)
{
    CloseResFile(ref);
    UseResFile(saved);
}

OSErr ab_prefs_init(const char *file_name)
{
    short vref, ref, saved;
    long dir;
    Str255 name;
    size_t n = strlen(file_name);
    OSErr err;

    gHaveSpec = 0;
    err = FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &vref, &dir);
    if (err) return err;
    if (n > 31) n = 31;
    name[0] = (unsigned char)n;
    memcpy(name + 1, file_name, n);
    err = FSMakeFSSpec(vref, dir, name, &gSpec);
    if (err == fnfErr) err = CreateFile();
    if (err) return err;
    gHaveSpec = 1;
    ref = Open(fsRdPerm, &saved, &err);
    if (ref == -1) {
        ab_log("Preferences: \"%s\" could not be read (%d); replacing it", file_name, err);
        FSpDelete(&gSpec);
        err = CreateFile();
        if (err) {
            gHaveSpec = 0;
            return err;
        }
    } else {
        Close(ref, saved);
    }
    return noErr;
}

/* Copies resource type's data into a new handle, or returns NULL. */
static Handle Read(ResType type)
{
    short saved, ref;
    OSErr err;
    Handle h, copy = NULL;
    ref = Open(fsRdPerm, &saved, &err);
    if (ref == -1) return NULL;
    h = Get1Resource(type, RES_ID);
    if (h) {
        copy = h;
        if (HandToHand(&copy) != noErr) copy = NULL;
    }
    Close(ref, saved);
    return copy;
}

static OSErr Write(ResType type, const void *data, size_t len)
{
    short saved, ref;
    Handle h;
    OSErr err;
    ref = Open(fsRdWrPerm, &saved, &err);
    if (ref == -1) return err;
    h = Get1Resource(type, RES_ID);
    if (h) {
        RemoveResource(h);
        DisposeHandle(h);
    }
    err = PtrToHand(data, &h, (long)len);
    if (!err) {
        AddResource(h, type, RES_ID, kNoName);
        err = ResError();
        if (err) DisposeHandle(h);
    }
    if (!err) {
        UpdateResFile(ref);
        err = ResError();
    }
    Close(ref, saved);
    return err;
}

size_t ab_prefs_key(uint8_t *der, size_t cap)
{
    Handle h = Read(KEY_TYPE);
    size_t len = 0;
    if (!h) return 0;
    if ((size_t)GetHandleSize(h) <= cap) {
        len = (size_t)GetHandleSize(h);
        memcpy(der, *h, len);
    }
    DisposeHandle(h);
    return len;
}

OSErr ab_prefs_set_key(const uint8_t *der, size_t len)
{
    return Write(KEY_TYPE, der, len);
}

void ab_prefs_settings(ab_settings *settings)
{
    Handle h = Read(SETTINGS_TYPE);
    const uint8_t *b;
    Size size;
    int version;
    memset(settings, 0, sizeof(*settings));
    settings->output_delay_ms = AB_PLAYBACK_DEFAULT_OUTPUT_DELAY_MS;
    if (!h) return;
    b = (const uint8_t *)*h;
    size = GetHandleSize(h);
    version = size >= 2 ? (b[0] << 8 | b[1]) : 0;
    if ((version == 1 && size == SETTINGS_V1_BYTES) || (version == SETTINGS_VERSION && size == SETTINGS_BYTES)) {
        settings->log_enabled = (b[3] & 1) != 0;
        settings->details_open = (b[3] & 2) != 0;
        settings->window_top = (short)(b[4] << 8 | b[5]);
        settings->window_left = (short)(b[6] << 8 | b[7]);
    }
    if (version == SETTINGS_VERSION && size == SETTINGS_BYTES) {
        int delay = b[8] << 8 | b[9];
        if (delay <= AB_PREFS_MAX_OUTPUT_DELAY_MS) settings->output_delay_ms = (short)delay;
    }
    DisposeHandle(h);
}

OSErr ab_prefs_set_settings(const ab_settings *settings)
{
    uint8_t b[SETTINGS_BYTES];
    b[0] = 0;
    b[1] = SETTINGS_VERSION;
    b[2] = 0;
    b[3] = (uint8_t)((settings->log_enabled ? 1 : 0) | (settings->details_open ? 2 : 0));
    b[4] = (uint8_t)((uint16_t)settings->window_top >> 8);
    b[5] = (uint8_t)settings->window_top;
    b[6] = (uint8_t)((uint16_t)settings->window_left >> 8);
    b[7] = (uint8_t)settings->window_left;
    b[8] = (uint8_t)((uint16_t)settings->output_delay_ms >> 8);
    b[9] = (uint8_t)settings->output_delay_ms;
    return Write(SETTINGS_TYPE, b, sizeof(b));
}

int ab_prefs_log_file(FSSpec *spec)
{
    Handle h = Read(ALIAS_TYPE);
    Boolean changed = false;
    OSErr err;
    if (!h) return 0;
    err = ResolveAlias(NULL, (AliasHandle)h, spec, &changed);
    if (!err && changed) {
        /* Keep the updated record, so the next lookup is direct. */
        HLock(h);
        Write(ALIAS_TYPE, *h, (size_t)GetHandleSize(h));
        HUnlock(h);
    }
    DisposeHandle(h);
    return err == noErr;
}

OSErr ab_prefs_set_log_file(const FSSpec *spec)
{
    AliasHandle alias = NULL;
    OSErr err = NewAlias(NULL, spec, &alias);
    if (err) return err;
    HLock((Handle)alias);
    err = Write(ALIAS_TYPE, *alias, (size_t)GetHandleSize((Handle)alias));
    HUnlock((Handle)alias);
    DisposeHandle((Handle)alias);
    return err;
}
