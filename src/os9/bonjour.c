#include "bonjour.h"

#include <string.h>
#include <Events.h>
#include "mDNSEmbeddedAPI.h"
#include "mDNSMacOS9.h"
#include "log.h"
#include "mdns_log.h"
#include "session.h"

static mDNS gMDNS;
static mDNS_PlatformSupport gPlatform;
static ServiceRecordSet gService;
static int gRegistered;
static volatile mStatus gResult = 1; /* set at notifier time, logged at task time */
static mStatus gLoggedResult = 1;

mDNSlocal void ServiceCallback(mDNS *const m, ServiceRecordSet *const sr, mStatus result)
{
    gResult = result;
    if (result == mStatus_NameConflict) mDNS_RenameAndReregisterService(m, sr, mDNSNULL);
}

int ab_bonjour_start(void)
{
    mStatus err = mDNS_Init(&gMDNS, &gPlatform, mDNS_Init_NoCache, mDNS_Init_ZeroCacheSize,
        mDNS_Init_AdvertiseLocalAddresses, mDNS_Init_NoInitCallback, mDNS_Init_NoInitCallbackContext);
    if (err) ab_log("Bonjour: mDNS_Init failed: %ld", (long)err);
    return err == mStatus_NoError;
}

static void Register(const uint8_t device_id[6], uint16_t port)
{
    char computer[64], instance[96];
    uint8_t txt[264];
    size_t txt_len, n;
    domainlabel name;
    domainname type, domain;
    mStatus err;

    /* The File Sharing computer name, or "Macintosh" if it is empty. */
    n = gMDNS.nicelabel.c[0];
    if (n >= sizeof(computer)) n = sizeof(computer) - 1;
    memcpy(computer, gMDNS.nicelabel.c + 1, n);
    computer[n] = '\0';
    if (!ab_raop_instance_name(device_id, computer, instance, sizeof(instance))) {
        ab_log("Bonjour: name too long: %s", computer);
        return;
    }
    txt_len = ab_raop_txt_record(txt, sizeof(txt));
    if (!txt_len) {
        ab_log("Bonjour: TXT record too long");
        return;
    }
    MakeDomainLabelFromLiteralString(&name, instance);
    MakeDomainNameFromDNSNameString(&type, "_raop._tcp.");
    MakeDomainNameFromDNSNameString(&domain, "local.");
    err = mDNS_RegisterService(&gMDNS, &gService, &name, &type, &domain, mDNSNULL,
        mDNSOpaque16fromIntVal(port), txt, (mDNSu16)txt_len, mDNSNULL, 0,
        mDNSInterface_Any, ServiceCallback, mDNSNULL);
    if (err) {
        ab_log("Bonjour: mDNS_RegisterService failed: %ld", (long)err);
        return;
    }
    gRegistered = 1;
    ab_log("Bonjour: registering \"%s\" (_raop._tcp, port %u, %lu-byte TXT)", instance, port, (unsigned long)txt_len);
}

static void LogMdns(const char *message)
{
    ab_log("mDNS: %s", message);
}

void ab_bonjour_idle(const uint8_t device_id[6], uint16_t port)
{
    int dropped = ab_mdns_log_drain(LogMdns);
    if (dropped) ab_log("mDNS: %d more messages dropped", dropped);
    if (!gRegistered && gMDNS.mDNSPlatformStatus == mStatus_NoError) Register(device_id, port);
    if (gResult != gLoggedResult) {
        gLoggedResult = gResult;
        if (gLoggedResult == mStatus_NoError) ab_log("Bonjour: registered");
        else if (gLoggedResult == mStatus_NameConflict) ab_log("Bonjour: name conflict, renaming");
        else ab_log("Bonjour: registration status %ld", (long)gLoggedResult);
    }
}

void ab_bonjour_stop(void)
{
    unsigned long start = TickCount();
    EventRecord e;

    mDNS_StartExit(&gMDNS);
    while (!mDNS_ExitNow(&gMDNS, mDNS_TimeNow(&gMDNS)) && TickCount() - start < 10 * 60)
        WaitNextEvent(everyEvent, &e, 1, NULL);
    ab_log("Bonjour: goodbye sent after %lu ticks", TickCount() - start);
    mDNS_FinalExit(&gMDNS);
    ab_mdns_log_drain(LogMdns);
}
