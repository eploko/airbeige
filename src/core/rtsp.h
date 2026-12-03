#ifndef AIRBEIGE_RTSP_H
#define AIRBEIGE_RTSP_H

#include <stddef.h>
#include <stdint.h>

/* RTSP as classic AirPlay senders use it, following shairport-sync 5.6.3
   (rtsp.c, utilities/rtsp_message_utilities.c). Requests are parsed in place:
   every string is a span into the caller's buffer, and nothing allocates. */

typedef struct {
    const char *ptr;
    size_t len;
} ab_span;

typedef enum {
    AB_RTSP_OTHER = 0,
    AB_RTSP_OPTIONS,
    AB_RTSP_ANNOUNCE,
    AB_RTSP_SETUP,
    AB_RTSP_RECORD,
    AB_RTSP_SET_PARAMETER,
    AB_RTSP_GET_PARAMETER,
    AB_RTSP_FLUSH,
    AB_RTSP_TEARDOWN
} ab_rtsp_method;

#define AB_RTSP_MAX_HEADERS 16 /* as shairport-sync; further headers are ignored */

typedef struct {
    ab_rtsp_method method;
    ab_span method_name;
    ab_span uri;
    ab_span names[AB_RTSP_MAX_HEADERS];
    ab_span values[AB_RTSP_MAX_HEADERS];
    int header_count;
    ab_span body;
} ab_rtsp_request;

/* Framing for a TCP byte stream. Returns the length of the first complete
   request in buf (headers, blank line and Content-Length bytes of body),
   0 if more bytes are needed, or -1 if the request cannot fit in capacity
   bytes or its Content-Length is malformed. Lines may end in CR, LF or CRLF. */
long ab_rtsp_request_length(const char *buf, size_t len, size_t capacity);

/* Parses one complete request (as measured by ab_rtsp_request_length).
   Returns 1 on success, 0 if the request is malformed: a request line that is
   not "METHOD URI VERSION" with version RTSP/1.0 or HTTP/1.1, or a header
   line without ": ". */
int ab_rtsp_parse(const char *buf, size_t len, ab_rtsp_request *req);

/* Case-insensitive header lookup. Returns 1 and sets *value if present. */
int ab_rtsp_header(const ab_rtsp_request *req, const char *name, ab_span *value);

/* Finds "key=<unsigned decimal>" in a ';'-separated list such as the
   Transport or RTP-Info headers. key includes the '='. Returns 1 if found. */
int ab_rtsp_uint_param(ab_span list, const char *key, uint32_t *out);

/* Builds a response into a fixed buffer, in shairport-sync's header order:
   status line, Apple-Response (if any), CSeq (echoed if the request had one),
   Server, the method's headers, then Content-Length (always, even 0) and the
   body. All lines end in CRLF. */
typedef struct {
    char *buf;
    size_t cap;
    size_t len;
    int overflow;
} ab_rtsp_response;

void ab_rtsp_response_begin(ab_rtsp_response *resp, char *buf, size_t cap, int code,
    const ab_rtsp_request *req, const char *apple_response);
void ab_rtsp_response_header(ab_rtsp_response *resp, const char *name, const char *value);
/* Returns the total length, or 0 if anything overflowed the buffer. */
size_t ab_rtsp_response_finish(ab_rtsp_response *resp, const char *body, size_t body_len);

#endif
