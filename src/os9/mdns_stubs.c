/* Platform hooks that mDNSCore 170 expects but its Mac OS 9 layer (last
   changed in 2007) never implemented. All serve wide-area (unicast) DNS, which
   AirBeige does not use; the bodies mirror Apple's own fall-backs in
   mDNSPosix and mDNSShared/PlatformCommon.c. mDNSDebug.c is not built (it
   needs syslog), so its log level variable lives here too. */
#include "mDNSEmbeddedAPI.h"

mDNSexport LogLevel_t mDNS_LogLevel = MDNS_LOG_INITIAL_LEVEL;

mDNSexport void mDNSPlatformSourceAddrForDest(mDNSAddr *const src, const mDNSAddr *const dst)
{ (void)dst; src->type = mDNSAddrType_None; }

mDNSexport void mDNSPlatformSetDNSConfig(mDNS *const m, mDNSBool setservers, mDNSBool setsearch,
    domainname *const fqdn, DNameListElem **RegDomains, DNameListElem **BrowseDomains)
{ (void)m; (void)setservers; (void)setsearch; (void)fqdn; (void)RegDomains; (void)BrowseDomains; }

mDNSexport mStatus mDNSPlatformGetPrimaryInterface(mDNS *const m, mDNSAddr *v4, mDNSAddr *v6, mDNSAddr *router)
{ (void)m; (void)v4; (void)v6; (void)router; return mStatus_UnsupportedErr; }

mDNSexport void mDNSPlatformDynDNSHostNameStatusChanged(const domainname *const dname, const mStatus status)
{ (void)dname; (void)status; }
