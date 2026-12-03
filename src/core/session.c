#include "session.h"

#include <stdio.h>
#include <string.h>
#include "airplay_crypto.h"
#include "base64.h"
#include "timeline.h"
#include "volume.h"

static const char kPublic[] =
    "ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER";

/* The TXT entries a working classic receiver advertised to macOS 27 in our
   tests (shairport-sync's set), minus md. */
static const char *const kTxt[] = {
    "txtvers=1", "ch=2", "cn=0,1", "et=0,1", "ek=1", "sv=false", "da=true", "sr=44100",
    "ss=16", "vn=65537", "tp=TCP,UDP", "vs=105.1", "am=AirBeige", "fv=76400.10",
    "sf=0x4", "pw=false"
};

void ab_session_init(ab_session *session, const ab_airport_key *airport, const uint8_t ipv4[4],
    const uint8_t device_id[6], const ab_ports *ports)
{
    memset(session, 0, sizeof(*session));
    session->airport = airport;
    memcpy(session->ipv4, ipv4, 4);
    memcpy(session->device_id, device_id, 6);
    session->ports = *ports;
}

/* SETUP: the sender names its control and timing ports in Transport; we
   answer with ours. Needs an ANNOUNCE first (shairport-sync rtsp.c:3080-3215). */
static int Setup(ab_session *session, const ab_rtsp_request *req)
{
    ab_span transport;
    uint32_t control, timing;

    if (!session->stream.announced) return 451;
    if (!ab_rtsp_header(req, "Transport", &transport)
        || !ab_rtsp_uint_param(transport, "control_port=", &control)
        || !ab_rtsp_uint_param(transport, "timing_port=", &timing)
        || control == 0 || control > 65535 || timing == 0 || timing > 65535) return 451;
    session->sender_control_port = (uint16_t)control;
    session->sender_timing_port = (uint16_t)timing;
    session->setup = 1;
    return 200;
}

static void Flush(ab_session *session, const ab_rtsp_request *req)
{
    ab_span rtp_info;
    uint32_t rtptime = 0;
    if (ab_rtsp_header(req, "RTP-Info", &rtp_info)) ab_rtsp_uint_param(rtp_info, "rtptime=", &rtptime);
    session->flush_rtptime = rtptime;
    session->flush_pending = 1;
}

/* ANNOUNCE: describe the stream and hand over its key. Returns the status code. */
static int Announce(ab_session *session, const ab_rtsp_request *req)
{
    ab_sdp sdp;
    ab_stream stream;
    ab_span user_agent;

    if (!ab_sdp_parse(req->body, &sdp)) return 456;
    memset(&stream, 0, sizeof(stream));
    stream.codec = sdp.codec;
    memcpy(stream.fmtp, sdp.fmtp, sizeof(stream.fmtp));
    stream.encrypted = sdp.encrypted;
    stream.min_latency = sdp.min_latency;
    stream.max_latency = sdp.max_latency;
    if (sdp.encrypted) {
        if (!ab_decrypt_session_key(session->airport, sdp.rsaaeskey.ptr, sdp.rsaaeskey.len, stream.aes_key)) return 456;
        if (ab_base64_decode(sdp.aesiv.ptr, sdp.aesiv.len, stream.aes_iv, sizeof(stream.aes_iv)) != 16) return 456;
    }
    if (ab_rtsp_header(req, "User-Agent", &user_agent))
        stream.airplay_version = ab_airplay_version(user_agent.ptr, user_agent.len);
    stream.announced = 1;
    session->stream = stream;
    return 200;
}

size_t ab_session_handle(ab_session *session, const ab_rtsp_request *req, char *out, size_t cap)
{
    char apple_response[400];
    const char *response = NULL;
    ab_span challenge;
    ab_rtsp_response resp;
    int code;

    if (ab_rtsp_header(req, "Apple-Challenge", &challenge)
        && ab_apple_response(session->airport, challenge.ptr, challenge.len, session->ipv4, session->device_id,
            apple_response, sizeof(apple_response)))
        response = apple_response;

    switch (req->method) {
    case AB_RTSP_OPTIONS:
        ab_rtsp_response_begin(&resp, out, cap, 200, req, response);
        ab_rtsp_response_header(&resp, "Public", kPublic);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_ANNOUNCE:
        code = Announce(session, req);
        ab_rtsp_response_begin(&resp, out, cap, code, req, response);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_SETUP:
        code = Setup(session, req);
        ab_rtsp_response_begin(&resp, out, cap, code, req, response);
        if (code == 200) {
            char transport[160];
            snprintf(transport, sizeof(transport),
                "RTP/AVP/UDP;unicast;interleaved=0-1;mode=record;control_port=%u;timing_port=%u;server_port=%u",
                session->ports.control, session->ports.timing, session->ports.audio);
            ab_rtsp_response_header(&resp, "Transport", transport);
            ab_rtsp_response_header(&resp, "Session", "1");
        }
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_RECORD:
        code = session->stream.announced ? 200 : 451;
        if (code == 200) session->recording = 1;
        ab_rtsp_response_begin(&resp, out, cap, code, req, response);
        /* shairport-sync's figure; the sender adds its own latency to it. */
        if (code == 200) ab_rtsp_response_header(&resp, "Audio-Latency", "11025");
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_SET_PARAMETER:
        if (ab_volume_parse(req->body, &session->volume_cdb)) session->volume_set = 1;
        ab_rtsp_response_begin(&resp, out, cap, 200, req, response);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_GET_PARAMETER:
        ab_rtsp_response_begin(&resp, out, cap, 200, req, response);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_FLUSH:
        code = session->stream.announced ? 200 : 451;
        if (code == 200) Flush(session, req);
        ab_rtsp_response_begin(&resp, out, cap, code, req, response);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    case AB_RTSP_TEARDOWN:
        session->stream.announced = 0;
        session->setup = 0;
        session->recording = 0;
        session->close_after_reply = 1;
        ab_rtsp_response_begin(&resp, out, cap, 200, req, response);
        ab_rtsp_response_header(&resp, "Connection", "close");
        return ab_rtsp_response_finish(&resp, NULL, 0);
    default:
        ab_rtsp_response_begin(&resp, out, cap, 501, req, response);
        return ab_rtsp_response_finish(&resp, NULL, 0);
    }
}

size_t ab_session_bad_request(char *out, size_t cap)
{
    ab_rtsp_response resp;
    ab_rtsp_response_begin(&resp, out, cap, 400, NULL, NULL);
    return ab_rtsp_response_finish(&resp, NULL, 0);
}

int ab_session_refused_while_busy(ab_rtsp_method method)
{
    return method == AB_RTSP_ANNOUNCE || method == AB_RTSP_SETUP || method == AB_RTSP_RECORD;
}

size_t ab_session_busy_reply(const ab_rtsp_request *req, char *out, size_t cap)
{
    ab_rtsp_response resp;
    ab_rtsp_response_begin(&resp, out, cap, 453, req, NULL);
    return ab_rtsp_response_finish(&resp, NULL, 0);
}

size_t ab_raop_instance_name(const uint8_t device_id[6], const char *name, char *out, size_t cap)
{
    static const char kHex[] = "0123456789ABCDEF";
    size_t name_len = strlen(name), i;

    if (cap < 12 + 1 + name_len + 1) return 0;
    for (i = 0; i < 6; i++) {
        out[2 * i] = kHex[device_id[i] >> 4];
        out[2 * i + 1] = kHex[device_id[i] & 15];
    }
    out[12] = '@';
    memcpy(out + 13, name, name_len + 1);
    return 13 + name_len;
}

size_t ab_raop_txt_record(uint8_t *out, size_t cap)
{
    size_t len = 0, i;
    for (i = 0; i < sizeof(kTxt) / sizeof(kTxt[0]); i++) {
        size_t n = strlen(kTxt[i]);
        if (len + 1 + n > cap) return 0;
        out[len++] = (uint8_t)n;
        memcpy(out + len, kTxt[i], n);
        len += n;
    }
    return len;
}
