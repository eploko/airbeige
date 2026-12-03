#include "rtsp_server.h"

#include <string.h>
#include <Files.h> /* Universal Interfaces 3.4: before OpenTransportProviders.h */
#include <OpenTransport.h>
#include <OpenTransportProviders.h>
#include <Sound.h>
#include "log.h"
#include "playback.h"
#include "rtp.h"
#include "volume.h"
#include "rtsp.h"
#include "session.h"

#define MAX_CONNECTIONS 4   /* macOS may keep its first OPTIONS connection open beside the session */
#define BUFFER_BYTES 8192
#define REPLY_BYTES 2048

typedef struct {
    EndpointRef ep;
    char buf[BUFFER_BYTES];
    size_t len;
    ab_session session;
    int number;
    uint8_t peer[4];             /* the sender's IPv4 address */
    int streaming;               /* this connection's session owns the UDP side */
    int changed_volume;          /* restore the system volume when this connection ends */
} Connection;

static EndpointRef gListener = kOTInvalidEndpointRef;
static Connection gConnections[MAX_CONNECTIONS];
static const ab_airport_key *gAirport;
static uint8_t gIpv4[4], gDeviceId[6];
static ab_ports gPorts;
static int gNextNumber = 1;
static int gBusy;

/* The system volume before AirBeige first changed it, to put back afterwards. */
static long gSavedVolume;
static int gVolumeSaved;

/* The last AirPlay volume any sender set, re-applied when a session starts:
   senders assume the receiver keeps it, and iOS ends the session on pause and
   starts a new one on resume without sending it again. shairport-sync does
   the same (player.c:3399-3401, 3823-3827). */
static int32_t gAirplayVolumeCdb;
static int gHaveAirplayVolume;

static const char *MethodName(ab_rtsp_method m)
{
    switch (m) {
    case AB_RTSP_OPTIONS: return "OPTIONS";
    case AB_RTSP_ANNOUNCE: return "ANNOUNCE";
    case AB_RTSP_SETUP: return "SETUP";
    case AB_RTSP_RECORD: return "RECORD";
    case AB_RTSP_SET_PARAMETER: return "SET_PARAMETER";
    case AB_RTSP_GET_PARAMETER: return "GET_PARAMETER";
    case AB_RTSP_FLUSH: return "FLUSH";
    case AB_RTSP_TEARDOWN: return "TEARDOWN";
    default: return "other";
    }
}

/* Length of the status text after "RTSP/1.0 ", up to the end of the line. */
static int StatusLength(const char *reply)
{
    int n = 0;
    while (reply[9 + n] && reply[9 + n] != '\r') n++;
    return n;
}

/* The UDP side and playback run for one connection's session at a time. */
static void StopStreaming(Connection *c)
{
    ab_playback_stop();
    ab_rtp_stop();
    c->streaming = 0;
}

static void SetVolume(Connection *c, int32_t cdb);

static void StartStreaming(Connection *c)
{
    ab_session *s = &c->session;
    int i;
    for (i = 0; i < MAX_CONNECTIONS; i++)
        if (gConnections[i].streaming) StopStreaming(&gConnections[i]);
    ab_rtp_start(c->peer, s->sender_control_port, s->sender_timing_port, &s->stream);
    ab_playback_start();
    c->streaming = 1;
    if (gHaveAirplayVolume) {
        ab_log("Volume: applying the last AirPlay volume");
        SetVolume(c, gAirplayVolumeCdb);
    }
}

static void SetVolume(Connection *c, int32_t cdb)
{
    uint16_t level = ab_volume_level(cdb);
    long abs_cdb = cdb < 0 ? -(long)cdb : (long)cdb;
    OSErr err;
    if (!gVolumeSaved && GetDefaultOutputVolume(&gSavedVolume) == noErr) {
        gVolumeSaved = 1;
        ab_log("Volume: saved the system volume, 0x%08lx, to restore later", gSavedVolume);
    }
    err = SetDefaultOutputVolume(((long)level << 16) | level);
    c->changed_volume = 1;
    gAirplayVolumeCdb = cdb;
    gHaveAirplayVolume = 1;
    ab_log("Volume: %s%ld.%02ld dB -> system volume %u/256%s", cdb < 0 ? "-" : "",
        abs_cdb / 100, abs_cdb % 100, level, err ? " (failed)" : "");
}

/* When a connection that changed the volume ends, put the saved volume back,
   unless another session is playing: then it takes over the restoring. */
static void RestoreVolume(Connection *c)
{
    int i;
    if (!c->changed_volume) return;
    c->changed_volume = 0;
    for (i = 0; i < MAX_CONNECTIONS; i++) {
        Connection *other = &gConnections[i];
        if (other != c && other->ep != kOTInvalidEndpointRef && other->streaming) {
            other->changed_volume = 1;
            return;
        }
    }
    if (gVolumeSaved) {
        OSErr err = SetDefaultOutputVolume(gSavedVolume);
        ab_log("Volume: restored the system volume to 0x%08lx%s", gSavedVolume, err ? " (failed)" : "");
        gVolumeSaved = 0;
    }
}

static void Close(Connection *c, const char *why)
{
    if (c->ep == kOTInvalidEndpointRef) return;
    ab_log("RTSP %d: closed (%s)", c->number, why);
    if (c->streaming) StopStreaming(c);
    RestoreVolume(c);
    OTCloseProvider(c->ep);
    c->ep = kOTInvalidEndpointRef;
    c->len = 0;
}

/* Replies are small; send them in blocking mode so a short write cannot
   leave half a reply behind. */
static int Send(Connection *c, const char *data, size_t len)
{
    OTResult r;
    OTSetBlocking(c->ep);
    r = OTSnd(c->ep, (void *)data, len, 0);
    OTSetNonBlocking(c->ep);
    if (r != (OTResult)len) ab_log("RTSP %d: OTSnd returned %ld for %lu bytes", c->number, (long)r, (unsigned long)len);
    return r == (OTResult)len;
}

static void LogStream(const ab_stream *s)
{
    ab_log("  stream: %s, %lu frames per packet, %lu-bit, %lu channels, %lu Hz, %s, latency %lu..%lu, AirPlay %d",
        s->codec == AB_CODEC_ALAC ? "ALAC" : "L16", (unsigned long)s->fmtp[1], (unsigned long)s->fmtp[3],
        (unsigned long)s->fmtp[7], (unsigned long)s->fmtp[11],
        s->encrypted ? "encrypted, 16-byte AES key recovered" : "unencrypted",
        (unsigned long)s->min_latency, (unsigned long)s->max_latency, s->airplay_version);
}

/* Acts on what the request changed in the session. */
static void AfterRequest(Connection *c, const ab_rtsp_request *req)
{
    ab_session *s = &c->session;
    if (req->method == AB_RTSP_RECORD && s->recording && s->setup && !c->streaming) StartStreaming(c);
    if (req->method == AB_RTSP_TEARDOWN && c->streaming) StopStreaming(c);
    if (s->volume_set) {
        SetVolume(c, s->volume_cdb);
        s->volume_set = 0;
    }
    if (s->flush_pending) {
        if (c->streaming) {
            ab_rtp_flush();
            ab_playback_restart();
        }
        ab_log("Flush: to RTP time %lu%s", (unsigned long)s->flush_rtptime, c->streaming ? "" : " (not streaming)");
        s->flush_pending = 0;
    }
}

static void Process(Connection *c)
{
    for (;;) {
        long n = ab_rtsp_request_length(c->buf, c->len, sizeof(c->buf));
        ab_rtsp_request req;
        static char reply[REPLY_BYTES];
        size_t reply_len;
        ab_span challenge;

        if (n == 0) return;
        if (n < 0 || !ab_rtsp_parse(c->buf, (size_t)n, &req)) {
            reply_len = ab_session_bad_request(reply, sizeof(reply));
            Send(c, reply, reply_len);
            Close(c, "bad request");
            return;
        }
        if (gBusy && ab_session_refused_while_busy(req.method))
            reply_len = ab_session_busy_reply(&req, reply, sizeof(reply));
        else
            reply_len = ab_session_handle(&c->session, &req, reply, sizeof(reply));
        ab_log("RTSP %d: %s%s -> %.*s", c->number, MethodName(req.method),
            ab_rtsp_header(&req, "Apple-Challenge", &challenge) ? " (challenge)" : "",
            reply_len ? StatusLength(reply) : 16, reply_len ? reply + 9 : "(reply too long)");
        if (req.method == AB_RTSP_ANNOUNCE && c->session.stream.announced) LogStream(&c->session.stream);
        AfterRequest(c, &req);
        if (!reply_len || !Send(c, reply, reply_len)) {
            Close(c, "send failed");
            return;
        }
        memmove(c->buf, c->buf + n, c->len - (size_t)n);
        c->len -= (size_t)n;
        if (c->session.close_after_reply) {
            Close(c, "teardown");
            return;
        }
    }
}

static void Accept(void)
{
    TCall call;
    InetAddress peer;
    OSStatus err;
    EndpointRef ep;
    Connection *c = NULL;
    int i;

    memset(&call, 0, sizeof(call));
    call.addr.maxlen = sizeof(peer);
    call.addr.buf = (UInt8 *)&peer;
    err = OTListen(gListener, &call);
    if (err) return;
    for (i = 0; i < MAX_CONNECTIONS; i++)
        if (gConnections[i].ep == kOTInvalidEndpointRef) { c = &gConnections[i]; break; }
    if (!c) {
        OTSndDisconnect(gListener, &call);
        ab_log("RTSP: refused a connection, all %d in use", MAX_CONNECTIONS);
        return;
    }
    ep = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &err);
    if (err) {
        OTSndDisconnect(gListener, &call);
        ab_log("RTSP: could not open an endpoint: %ld", (long)err);
        return;
    }
    OTSetSynchronous(ep);
    err = OTAccept(gListener, ep, &call);
    if (err) {
        OTCloseProvider(ep);
        ab_log("RTSP: accept failed: %ld", (long)err);
        return;
    }
    OTSetNonBlocking(ep);
    c->ep = ep;
    c->len = 0;
    c->number = gNextNumber++;
    c->streaming = 0;
    c->changed_volume = 0;
    c->peer[0] = (uint8_t)(peer.fHost >> 24);
    c->peer[1] = (uint8_t)(peer.fHost >> 16);
    c->peer[2] = (uint8_t)(peer.fHost >> 8);
    c->peer[3] = (uint8_t)peer.fHost;
    ab_session_init(&c->session, gAirport, gIpv4, gDeviceId, &gPorts);
    ab_log("RTSP %d: connection from %d.%d.%d.%d", c->number,
        (int)(peer.fHost >> 24) & 255, (int)(peer.fHost >> 16) & 255, (int)(peer.fHost >> 8) & 255, (int)peer.fHost & 255);
}

static void Poll(Connection *c)
{
    for (;;) {
        OTResult event = OTLook(c->ep);
        if (event == T_DATA) {
            OTFlags flags;
            OTResult r;
            if (c->len == sizeof(c->buf)) {
                Close(c, "request too large");
                return;
            }
            r = OTRcv(c->ep, c->buf + c->len, sizeof(c->buf) - c->len, &flags);
            if (r > 0) {
                c->len += (size_t)r;
                Process(c);
                if (c->ep == kOTInvalidEndpointRef) return;
            } else if (r != kOTNoDataErr) {
                Close(c, "receive error");
                return;
            }
        } else if (event == T_DISCONNECT) {
            OTRcvDisconnect(c->ep, NULL);
            Close(c, "sender disconnected");
            return;
        } else if (event == T_ORDREL) {
            OTRcvOrderlyDisconnect(c->ep);
            OTSndOrderlyDisconnect(c->ep);
            Close(c, "sender closed");
            return;
        } else {
            return;
        }
    }
}

int ab_rtsp_server_start(uint16_t port, const ab_airport_key *airport, const uint8_t ipv4[4],
    const uint8_t device_id[6], const ab_ports *udp_ports)
{
    InetAddress addr;
    TBind req;
    OSStatus err;
    int i;

    gAirport = airport;
    memcpy(gIpv4, ipv4, 4);
    memcpy(gDeviceId, device_id, 6);
    gPorts = *udp_ports;
    for (i = 0; i < MAX_CONNECTIONS; i++) gConnections[i].ep = kOTInvalidEndpointRef;

    /* tilisten queues incoming connections so they can be accepted one at a time. */
    gListener = OTOpenEndpoint(OTCreateConfiguration("tilisten," kTCPName), 0, NULL, &err);
    if (err) {
        ab_log("RTSP: could not open the listener: %ld", (long)err);
        return 0;
    }
    OTSetSynchronous(gListener);
    OTInitInetAddress(&addr, port, 0);
    memset(&req, 0, sizeof(req));
    req.addr.len = sizeof(addr);
    req.addr.buf = (UInt8 *)&addr;
    req.qlen = MAX_CONNECTIONS;
    err = OTBind(gListener, &req, NULL);
    if (err) {
        ab_log("RTSP: could not bind port %u: %ld", port, (long)err);
        OTCloseProvider(gListener);
        gListener = kOTInvalidEndpointRef;
        return 0;
    }
    OTSetNonBlocking(gListener);
    ab_log("RTSP: listening on port %u", port);
    return 1;
}

void ab_rtsp_server_idle(void)
{
    int i;
    if (gListener == kOTInvalidEndpointRef) return;
    if (OTLook(gListener) == T_LISTEN) Accept();
    for (i = 0; i < MAX_CONNECTIONS; i++)
        if (gConnections[i].ep != kOTInvalidEndpointRef) Poll(&gConnections[i]);
}

void ab_rtsp_server_state(ab_server_state *state)
{
    int i;
    memset(state, 0, sizeof(*state));
    for (i = 0; i < MAX_CONNECTIONS; i++) {
        Connection *c = &gConnections[i];
        if (c->ep == kOTInvalidEndpointRef) continue;
        if (!state->connected || c->streaming) memcpy(state->peer, c->peer, 4);
        state->connected = 1;
        if (c->streaming) {
            state->streaming = 1;
            state->airplay_version = c->session.stream.airplay_version;
        }
    }
    state->have_volume = gHaveAirplayVolume;
    state->volume_cdb = gAirplayVolumeCdb;
}

void ab_rtsp_server_set_busy(int busy)
{
    if (busy == gBusy) return;
    gBusy = busy;
    ab_log("RTSP: %s", busy ? "busy measuring, turning streams away" : "taking streams again");
}

void ab_rtsp_server_stop(void)
{
    int i;
    for (i = 0; i < MAX_CONNECTIONS; i++) Close(&gConnections[i], "shutting down");
    if (gListener != kOTInvalidEndpointRef) {
        OTUnbind(gListener);
        OTCloseProvider(gListener);
        gListener = kOTInvalidEndpointRef;
    }
}
