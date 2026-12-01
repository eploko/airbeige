#ifndef AIRBEIGE_SESSION_H
#define AIRBEIGE_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "rtsp.h"
#include "sdp.h"

/* The receiver's side of an RTSP conversation, independent of how bytes
   travel. The OS 9 layer feeds it parsed requests and sends back the replies;
   this file decides what to answer, following shairport-sync 5.6.3
   (rtsp.c:3739-3809, 3449-3712, 2281-2310). Uses RSA: task time on the G4. */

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

typedef struct {
	uint8_t ipv4[4];             /* this receiver's address, as signed in Apple-Response */
	uint8_t device_id[6];        /* the prefix of its Bonjour name */
	ab_stream stream;
	int close_after_reply;       /* set by TEARDOWN */
} ab_session;

void ab_session_init(ab_session *session, const uint8_t ipv4[4], const uint8_t device_id[6]);

/* Answers one request into out. Returns the reply length, or 0 if the reply
   did not fit (the caller should then drop the connection). Any request
   carrying Apple-Challenge gets an Apple-Response. */
size_t ab_session_handle(ab_session *session, const ab_rtsp_request *req, char *out, size_t cap);

/* The reply for a request that could not be parsed. */
size_t ab_session_bad_request(char *out, size_t cap);

/* The Bonjour instance name: the device ID as 12 upper-case hex digits, '@',
   then the receiver's name. Returns the length, or 0 if out is too small. */
size_t ab_raop_instance_name(const uint8_t device_id[6], const char *name, char *out, size_t cap);

/* The _raop._tcp TXT record as DNS rdata (length-prefixed strings). It offers
   encryption and ALAC (et=0,1 cn=0,1), without which macOS will not stream,
   and leaves out metadata (md), so no cover art is sent. Returns the length,
   or 0 if out is too small. */
size_t ab_raop_txt_record(uint8_t *out, size_t cap);

#endif
