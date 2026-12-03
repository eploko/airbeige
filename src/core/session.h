#ifndef AIRBEIGE_SESSION_H
#define AIRBEIGE_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "airport_key.h"
#include "rtsp.h"
#include "sdp.h"

/* The receiver's side of an RTSP conversation, independent of how bytes
   travel. The OS 9 layer feeds it parsed requests and sends back the replies;
   this file decides what to answer, following shairport-sync 5.6.3
   (rtsp.c:3739-3809, 3449-3712, 3080-3215, 993-1030, 3356-3447, 2281-2403).
   Afterwards the OS layer reads the session's fields to act on what changed.
   Uses RSA: task time on the G4. */

typedef struct {
    int announced;               /* a stream has been described and its key recovered */
    ab_codec codec;
    uint32_t fmtp[AB_FMTP_COUNT];
    int encrypted;
    uint8_t aes_key[16];
    uint8_t aes_iv[16];
    uint32_t min_latency;
    uint32_t max_latency;
    int airplay_version;         /* from the ANNOUNCE User-Agent; 0 if unknown */
} ab_stream;

/* The receiver's UDP ports, offered to the sender in the SETUP reply. */
typedef struct {
    uint16_t audio;
    uint16_t control;
    uint16_t timing;
} ab_ports;

typedef struct {
    const ab_airport_key *airport; /* signs Apple-Response and recovers stream keys */
    uint8_t ipv4[4];             /* this receiver's address, as signed in Apple-Response */
    uint8_t device_id[6];        /* the prefix of its Bonjour name */
    ab_ports ports;
    ab_stream stream;
    /* Set by SETUP: where the sender listens for control and timing packets. */
    int setup;
    uint16_t sender_control_port;
    uint16_t sender_timing_port;
    int recording;               /* set by RECORD */
    int volume_set;              /* a SET_PARAMETER volume arrived; the OS layer applies and clears it */
    int32_t volume_cdb;          /* hundredths of a decibel, as sent */
    int flush_pending;           /* a FLUSH arrived; the OS layer acts and clears it */
    uint32_t flush_rtptime;      /* from its RTP-Info, if any */
    int close_after_reply;       /* set by TEARDOWN */
} ab_session;

void ab_session_init(ab_session *session, const ab_airport_key *airport, const uint8_t ipv4[4],
    const uint8_t device_id[6], const ab_ports *ports);

/* Answers one request into out. Returns the reply length, or 0 if the reply
   did not fit (the caller should then drop the connection). Any request
   carrying Apple-Challenge gets an Apple-Response. */
size_t ab_session_handle(ab_session *session, const ab_rtsp_request *req, char *out, size_t cap);

/* The reply for a request that could not be parsed. */
size_t ab_session_bad_request(char *out, size_t cap);

/* While the receiver cannot play (it is measuring its own output), requests
   that would start a stream are turned away as shairport-sync turns them
   away when another sender is playing: 453, which it words "Unauthorized"
   (shairport-sync 5.6.3, rtsp.c: handle_announce and handle_setup, and its
   reason table). Other requests are answered as usual. */
int ab_session_refused_while_busy(ab_rtsp_method method);
size_t ab_session_busy_reply(const ab_rtsp_request *req, char *out, size_t cap);

/* The Bonjour instance name: the device ID as 12 upper-case hex digits, '@',
   then the receiver's name. Returns the length, or 0 if out is too small. */
size_t ab_raop_instance_name(const uint8_t device_id[6], const char *name, char *out, size_t cap);

/* The _raop._tcp TXT record as DNS rdata (length-prefixed strings). It offers
   encryption and ALAC (et=0,1 cn=0,1), without which macOS will not stream,
   and leaves out metadata (md), so no cover art is sent. Returns the length,
   or 0 if out is too small. */
size_t ab_raop_txt_record(uint8_t *out, size_t cap);

#endif
