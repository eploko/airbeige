#ifndef AIRBEIGE_NETINFO_H
#define AIRBEIGE_NETINFO_H

#include <stdint.h>

/* The default interface's IPv4 address (network byte order) and Ethernet
   hardware address, from Open Transport. Open Transport must be initialised.
   Returns 1 on success. */
int ab_netinfo(uint8_t ipv4[4], uint8_t mac[6]);

#endif
