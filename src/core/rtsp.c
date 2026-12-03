#include "rtsp.h"

#include <stdio.h>
#include <string.h>

/* Returns the length of the line starting at buf (excluding its ending) and
   sets *next past the ending, or returns -1 if no line ending is present.
   A CR as the last byte could be the first half of a CRLF still in flight, so
   it only ends a line when the buffer is known to hold a complete request. */
static long LineEnd(const char *buf, size_t len, size_t *next, int complete)
{
    size_t i;
    for (i = 0; i < len; i++) {
        if (buf[i] == '\r') {
            if (i + 1 >= len) {
                if (!complete) return -1;
                *next = i + 1;
                return (long)i;
            }
            *next = i + (buf[i + 1] == '\n' ? 2 : 1);
            return (long)i;
        }
        if (buf[i] == '\n') {
            *next = i + 1;
            return (long)i;
        }
    }
    return -1;
}

static int SpanIs(ab_span s, const char *text)
{
    size_t n = strlen(text);
    return s.len == n && memcmp(s.ptr, text, n) == 0;
}

static int SpanIsCaseless(ab_span s, const char *text)
{
    size_t i, n = strlen(text);
    if (s.len != n) return 0;
    for (i = 0; i < n; i++) {
        char a = s.ptr[i], b = text[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static int ParseUint(const char *p, size_t len, uint32_t *out)
{
    uint32_t v = 0;
    size_t i;
    if (len == 0 || len > 10) return 0;
    for (i = 0; i < len; i++) {
        if (p[i] < '0' || p[i] > '9') return 0;
        if (v > (0xFFFFFFFFu - (uint32_t)(p[i] - '0')) / 10) return 0;
        v = v * 10 + (uint32_t)(p[i] - '0');
    }
    *out = v;
    return 1;
}

long ab_rtsp_request_length(const char *buf, size_t len, size_t capacity)
{
    size_t pos = 0, next = 0;
    uint32_t content_length = 0;

    for (;;) {
        long line = LineEnd(buf + pos, len - pos, &next, 0);
        if (line < 0) return len >= capacity ? -1 : 0;
        if (line == 0) { pos += next; break; } /* blank line: end of headers */
        if ((size_t)line > 16) {
            ab_span start = { buf + pos, 16 };
            if (SpanIsCaseless(start, "Content-Length: ")
                && !ParseUint(buf + pos + 16, (size_t)line - 16, &content_length)) return -1;
        }
        pos += next;
    }
    if (pos + content_length > capacity) return -1;
    if (pos + content_length > len) return 0;
    return (long)(pos + content_length);
}

static ab_rtsp_method MethodFor(ab_span name)
{
    if (SpanIs(name, "OPTIONS")) return AB_RTSP_OPTIONS;
    if (SpanIs(name, "ANNOUNCE")) return AB_RTSP_ANNOUNCE;
    if (SpanIs(name, "SETUP")) return AB_RTSP_SETUP;
    if (SpanIs(name, "RECORD")) return AB_RTSP_RECORD;
    if (SpanIs(name, "SET_PARAMETER")) return AB_RTSP_SET_PARAMETER;
    if (SpanIs(name, "GET_PARAMETER")) return AB_RTSP_GET_PARAMETER;
    if (SpanIs(name, "FLUSH")) return AB_RTSP_FLUSH;
    if (SpanIs(name, "TEARDOWN")) return AB_RTSP_TEARDOWN;
    return AB_RTSP_OTHER;
}

int ab_rtsp_parse(const char *buf, size_t len, ab_rtsp_request *req)
{
    size_t pos = 0, next = 0;
    long line;
    const char *sp1, *sp2;
    ab_span version;

    memset(req, 0, sizeof(*req));
    line = LineEnd(buf, len, &next, 1);
    if (line <= 0) return 0;
    sp1 = memchr(buf, ' ', (size_t)line);
    if (!sp1) return 0;
    sp2 = memchr(sp1 + 1, ' ', (size_t)(buf + line - (sp1 + 1)));
    if (!sp2) return 0;
    req->method_name.ptr = buf;
    req->method_name.len = (size_t)(sp1 - buf);
    req->uri.ptr = sp1 + 1;
    req->uri.len = (size_t)(sp2 - (sp1 + 1));
    version.ptr = sp2 + 1;
    version.len = (size_t)(buf + line - (sp2 + 1));
    if (!SpanIs(version, "RTSP/1.0") && !SpanIs(version, "HTTP/1.1")) return 0;
    req->method = MethodFor(req->method_name);
    pos = next;

    for (;;) {
        const char *colon;
        line = LineEnd(buf + pos, len - pos, &next, 1);
        if (line < 0) return 0;
        if (line == 0) { pos += next; break; }
        colon = NULL;
        {
            size_t i;
            for (i = 0; i + 1 < (size_t)line; i++)
                if (buf[pos + i] == ':' && buf[pos + i + 1] == ' ') { colon = buf + pos + i; break; }
        }
        if (!colon) return 0;
        if (req->header_count < AB_RTSP_MAX_HEADERS) {
            int h = req->header_count++;
            req->names[h].ptr = buf + pos;
            req->names[h].len = (size_t)(colon - (buf + pos));
            req->values[h].ptr = colon + 2;
            req->values[h].len = (size_t)(buf + pos + line - (colon + 2));
        }
        pos += next;
    }
    req->body.ptr = buf + pos;
    req->body.len = len - pos;
    return 1;
}

int ab_rtsp_header(const ab_rtsp_request *req, const char *name, ab_span *value)
{
    int i;
    for (i = 0; i < req->header_count; i++) {
        if (SpanIsCaseless(req->names[i], name)) {
            *value = req->values[i];
            return 1;
        }
    }
    return 0;
}

int ab_rtsp_uint_param(ab_span list, const char *key, uint32_t *out)
{
    size_t key_len = strlen(key), start = 0, i;
    for (i = 0; i <= list.len; i++) {
        if (i == list.len || list.ptr[i] == ';') {
            size_t item_len = i - start;
            if (item_len > key_len && memcmp(list.ptr + start, key, key_len) == 0)
                return ParseUint(list.ptr + start + key_len, item_len - key_len, out);
            start = i + 1;
        }
    }
    return 0;
}

static const char *ReasonFor(int code)
{
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 451: return "Unavailable";
    case 456: return "Header Field Not Valid for Resource";
    case 470: return "Connection Authorization Required";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    }
    return "Unauthorized"; /* shairport-sync's fallback text (rtsp.c:870-881) */
}

static void Append(ab_rtsp_response *resp, const char *text, size_t n)
{
    if (resp->overflow || resp->len + n > resp->cap) {
        resp->overflow = 1;
        return;
    }
    memcpy(resp->buf + resp->len, text, n);
    resp->len += n;
}

static void AppendText(ab_rtsp_response *resp, const char *text)
{
    Append(resp, text, strlen(text));
}

static void AppendLine(ab_rtsp_response *resp, const char *name, const char *value, size_t value_len)
{
    AppendText(resp, name);
    AppendText(resp, ": ");
    Append(resp, value, value_len);
    AppendText(resp, "\r\n");
}

void ab_rtsp_response_begin(ab_rtsp_response *resp, char *buf, size_t cap, int code,
    const ab_rtsp_request *req, const char *apple_response)
{
    char status[64];
    ab_span cseq;

    resp->buf = buf;
    resp->cap = cap;
    resp->len = 0;
    resp->overflow = 0;
    snprintf(status, sizeof(status), "RTSP/1.0 %d %s\r\n", code, ReasonFor(code));
    AppendText(resp, status);
    if (apple_response) AppendLine(resp, "Apple-Response", apple_response, strlen(apple_response));
    if (req && ab_rtsp_header(req, "CSeq", &cseq)) AppendLine(resp, "CSeq", cseq.ptr, cseq.len);
    AppendText(resp, "Server: AirTunes/105.1\r\n");
}

void ab_rtsp_response_header(ab_rtsp_response *resp, const char *name, const char *value)
{
    AppendLine(resp, name, value, strlen(value));
}

size_t ab_rtsp_response_finish(ab_rtsp_response *resp, const char *body, size_t body_len)
{
    char length[32];
    snprintf(length, sizeof(length), "Content-Length: %lu\r\n\r\n", (unsigned long)body_len);
    AppendText(resp, length);
    if (body_len) Append(resp, body, body_len);
    return resp->overflow ? 0 : resp->len;
}
