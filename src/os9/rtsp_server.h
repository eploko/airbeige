#ifndef AIRBEIGE_RTSP_SERVER_H
#define AIRBEIGE_RTSP_SERVER_H

#include <stdint.h>

/* The RTSP server: Open Transport TCP on the given port, polled from the event
   loop (task time). Each connection has its own receive buffer and session;
   requests are answered by ab_session_handle. Open Transport must be
   initialised. */

int ab_rtsp_server_start(uint16_t port, const uint8_t ipv4[4], const uint8_t device_id[6]);
void ab_rtsp_server_idle(void);
void ab_rtsp_server_stop(void);

#endif
