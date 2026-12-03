#include "netinfo.h"

#include <string.h>
#include <Files.h> /* Universal Interfaces 3.4: before OpenTransportProviders.h */
#include <OpenTransport.h>
#include <OpenTransportProviders.h>

int ab_netinfo(uint8_t ipv4[4], uint8_t mac[6])
{
    InetInterfaceInfo info;

    memset(&info, 0, sizeof(info));
    if (OTInetGetInterfaceInfo(&info, kDefaultInetInterface) != noErr) return 0;
    ipv4[0] = (uint8_t)(info.fAddress >> 24);
    ipv4[1] = (uint8_t)(info.fAddress >> 16);
    ipv4[2] = (uint8_t)(info.fAddress >> 8);
    ipv4[3] = (uint8_t)info.fAddress;
    if (!info.fHWAddr || info.fHWAddrLen != 6) return 0;
    memcpy(mac, info.fHWAddr, 6);
    return 1;
}
