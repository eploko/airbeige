#ifndef AIRBEIGE_RTSP_SERVER_H
#define AIRBEIGE_RTSP_SERVER_H

#include <stdint.h>

/* The RTSP server: Open Transport TCP on the given port, polled from the event
   loop (task time). Each connection has its own receive buffer and session;
   requests are answered by ab_session_handle. Open Transport must be
   initialised. */

#include "session.h"

/* airport is the loaded AirPort Express key, which must stay in place while
   the server runs. udp_ports are the receiver's audio, control and timing
   ports, offered in SETUP. */
int ab_rtsp_server_start(uint16_t port, const ab_airport_key *airport, const uint8_t ipv4[4],
	const uint8_t device_id[6], const ab_ports *udp_ports);
void ab_rtsp_server_idle(void);

/* What the status line shows: whether a sender is connected, whether its
   session is streaming, and the sender's address. */
typedef struct {
	int connected;
	int streaming;
	uint8_t peer[4];
} ab_server_state;
void ab_rtsp_server_state(ab_server_state *state);
void ab_rtsp_server_stop(void);

#endif
