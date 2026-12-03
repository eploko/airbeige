#include "session.h"
#include "base64.h"
#include "check.h"
#include "test_key.h"
#include "rsa_check.h"
#include "vectors_macos27.h"

static const uint8_t kIp[4] = { 192, 0, 2, 149 };
static const uint8_t kId[6] = { 0x00, 0x03, 0x93, 0x12, 0x34, 0x56 };
static const ab_ports kPorts = { 6000, 6001, 6002 };

static int Handle(ab_session *s, const char *text, char *out, size_t cap)
{
    ab_rtsp_request req;
    size_t n;
    if (!ab_rtsp_parse(text, strlen(text), &req)) return -1;
    n = ab_session_handle(s, &req, out, cap - 1);
    out[n] = '\0';
    return (int)n;
}

/* Finds a header's value in a reply; returns its length or 0. */
static size_t ReplyHeader(const char *reply, const char *name, const char **value)
{
    const char *p = strstr(reply, name);
    const char *end;
    if (!p) return 0;
    p += strlen(name);
    if (p[0] != ':' || p[1] != ' ') return 0;
    p += 2;
    end = strstr(p, "\r\n");
    *value = p;
    return end ? (size_t)(end - p) : 0;
}

/* The step that decides whether macOS accepts this receiver: its challenge
   OPTIONS must get a 200 whose Apple-Response is a valid signature over the
   challenge, this receiver's IPv4 address and its Bonjour device ID. */
static void answers_the_macos_challenge(void)
{
    static const char kOptions[] =
        "OPTIONS * RTSP/1.0\r\nApple-Challenge: XBWKSVnWOKe0hMjWtfYQfQ==\r\nCSeq: 3\r\n"
        "DACP-ID: 908989CD41437BB0\r\nActive-Remote: 3315071233\r\nUser-Agent: AirPlay/1005.13.5\r\n\r\n";
    ab_session s;
    char reply[1024], text[400];
    const char *value = NULL;
    size_t len;
    uint8_t sig[AB_RSA_BYTES], data[AB_RSA_BYTES], challenge[16];

    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    CHECK(Handle(&s, kOptions, reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "\r\nCSeq: 3\r\n") != NULL);
    CHECK(strstr(reply, "\r\nPublic: ANNOUNCE, SETUP, RECORD") != NULL);

    len = ReplyHeader(reply, "Apple-Response", &value);
    CHECK_EQ_INT(len, 342);
    if (len != 342) return;
    memcpy(text, value, len);
    text[len] = '\0';
    CHECK_EQ_INT(ab_base64_decode(text, len, sig, sizeof(sig)), 256);
    CHECK_EQ_INT(recover_signed_data(sig, data), 32);
    ab_base64_decode(kMacChallenge, strlen(kMacChallenge), challenge, sizeof(challenge));
    CHECK_EQ_MEM(data, challenge, 16);
    CHECK_EQ_MEM(data + 16, kIp, 4);
    CHECK_EQ_MEM(data + 20, kId, 6);
}

/* macOS's first OPTIONS, sent when the device is picked, has no challenge
   and must get no Apple-Response. */
static void answers_a_plain_options_without_a_signature(void)
{
    ab_session s;
    char reply[1024];
    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    CHECK(Handle(&s, "OPTIONS * RTSP/1.0\r\nCSeq: 0\r\nUser-Agent: AirPlay/1005.13.5\r\n\r\n", reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "Apple-Response") == NULL);
}

static size_t BuildAnnounce(char *out, size_t cap, const char *sdp)
{
    return (size_t)snprintf(out, cap,
        "ANNOUNCE rtsp://192.0.2.149/1 RTSP/1.0\r\nContent-Length: %lu\r\nContent-Type: application/sdp\r\n"
        "CSeq: 4\r\nUser-Agent: AirPlay/1005.13.5\r\n\r\n%s", (unsigned long)strlen(sdp), sdp);
}

/* ANNOUNCE hands over everything the stream needs; the session must keep it
   all, because the request buffer is reused for the next request. */
static void accepts_the_macos_announce(void)
{
    ab_session s;
    char request[2048], reply[512];
    uint8_t iv[16];

    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    BuildAnnounce(request, sizeof(request), kMacAnnounceSdp);
    CHECK(Handle(&s, request, reply, sizeof(reply)) > 0);
    memset(request, 0, sizeof(request));
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "\r\nCSeq: 4\r\n") != NULL);
    CHECK_EQ_INT(s.stream.announced, 1);
    CHECK_EQ_INT(s.stream.codec, AB_CODEC_ALAC);
    CHECK_EQ_INT(s.stream.fmtp[1], 352);
    CHECK_EQ_INT(s.stream.fmtp[11], 44100);
    CHECK_EQ_INT(s.stream.encrypted, 1);
    ab_base64_decode(kMacAesIv, strlen(kMacAesIv), iv, sizeof(iv));
    CHECK_EQ_MEM(s.stream.aes_iv, iv, 16);
    CHECK_EQ_INT(s.stream.min_latency, 11025);
    CHECK_EQ_INT(s.stream.max_latency, 88200);
    CHECK_EQ_INT(s.stream.airplay_version, 1005);
}

/* A key that does not decrypt must be refused with 456, as shairport-sync does,
   and leave no half-described stream behind. */
static void refuses_an_announce_whose_key_does_not_decrypt(void)
{
    ab_session s;
    char sdp[sizeof(kMacAnnounceSdp)], request[2048], reply[512];
    char *key;

    memcpy(sdp, kMacAnnounceSdp, sizeof(sdp));
    key = strstr(sdp, "a=rsaaeskey:") + 12;
    key[5] = key[5] == 'A' ? 'B' : 'A';
    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    BuildAnnounce(request, sizeof(request), sdp);
    CHECK(Handle(&s, request, reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 456 ", 13) == 0);
    CHECK_EQ_INT(s.stream.announced, 0);
}

/* TEARDOWN ends the session and the connection. */
static void tears_down(void)
{
    ab_session s;
    char reply[512];
    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    s.stream.announced = 1;
    s.setup = 1;
    s.recording = 1;
    CHECK(Handle(&s, "TEARDOWN rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 12\r\n\r\n", reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "\r\nConnection: close\r\n") != NULL);
    CHECK_EQ_INT(s.close_after_reply, 1);
    CHECK_EQ_INT(s.stream.announced, 0);
}

static void Announced(ab_session *s)
{
    char request[2048], reply[512];
    ab_session_init(s, ab_test_airport_key(), kIp, kId, &kPorts);
    BuildAnnounce(request, sizeof(request), kMacAnnounceSdp);
    Handle(s, request, reply, sizeof(reply));
}

/* SETUP is where the two sides swap UDP ports. The sender's come from its
   Transport header (macOS's real one here); the reply must offer ours, or
   audio, sync and timing packets have nowhere to go. */
static void sets_up_with_the_macos_transport(void)
{
    ab_session s;
    char request[512], reply[512];
    Announced(&s);
    snprintf(request, sizeof(request), "SETUP rtsp://192.0.2.149/1 RTSP/1.0\r\nTransport: %s\r\nCSeq: 5\r\n\r\n",
        kMacSetupTransport);
    CHECK(Handle(&s, request, reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "\r\nTransport: RTP/AVP/UDP;unicast;interleaved=0-1;mode=record;"
        "control_port=6001;timing_port=6002;server_port=6000\r\n") != NULL);
    CHECK(strstr(reply, "\r\nSession: 1\r\n") != NULL);
    CHECK_EQ_INT(s.setup, 1);
    CHECK_EQ_INT(s.sender_control_port, 60814);
    CHECK_EQ_INT(s.sender_timing_port, 55381);
}

/* Without a described stream, or without the sender's ports, there is nothing
   to set up: 451, as shairport-sync answers. */
static void refuses_setup_out_of_order_or_without_ports(void)
{
    ab_session s;
    char reply[512];
    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    CHECK(Handle(&s, "SETUP * RTSP/1.0\r\nTransport: RTP/AVP/UDP;control_port=1;timing_port=2\r\nCSeq: 5\r\n\r\n",
        reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 451 ", 13) == 0);
    Announced(&s);
    CHECK(Handle(&s, "SETUP * RTSP/1.0\r\nTransport: RTP/AVP/UDP;unicast;mode=record\r\nCSeq: 5\r\n\r\n",
        reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 451 ", 13) == 0);
    CHECK_EQ_INT(s.setup, 0);
}

/* RECORD starts the session; shairport-sync answers Audio-Latency: 11025,
   which macOS adds to its own figure to reach the 2 s it uses. */
static void starts_recording(void)
{
    ab_session s;
    char reply[512];
    Announced(&s);
    CHECK(Handle(&s, "RECORD * RTSP/1.0\r\nCSeq: 6\r\nRTP-Info: seq=1;rtptime=2\r\n\r\n", reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK(strstr(reply, "\r\nAudio-Latency: 11025\r\n") != NULL);
    CHECK_EQ_INT(s.recording, 1);
}

/* The volume macOS sends is kept for the OS layer to apply; any other
   SET_PARAMETER (progress, say) is accepted and changes nothing. */
static void keeps_the_volume_macos_sends(void)
{
    ab_session s;
    char request[256], reply[512];
    static const char kBody[] = "volume: -20.000000\r\n";
    Announced(&s);
    snprintf(request, sizeof(request), "SET_PARAMETER * RTSP/1.0\r\nContent-Length: %lu\r\n"
        "Content-Type: text/parameters\r\nCSeq: 7\r\n\r\n%s", (unsigned long)strlen(kBody), kBody);
    CHECK(Handle(&s, request, reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK_EQ_INT(s.volume_set, 1);
    CHECK_EQ_INT(s.volume_cdb, -2000);
    s.volume_set = 0;
    CHECK(Handle(&s, "SET_PARAMETER * RTSP/1.0\r\nContent-Length: 17\r\nCSeq: 8\r\n\r\nprogress: 1/2/3\r\n",
        reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK_EQ_INT(s.volume_set, 0);
}

/* FLUSH carries the RTP time to discard up to (macOS's real RTP-Info here). */
static void records_a_flush(void)
{
    ab_session s;
    char request[256], reply[512];
    Announced(&s);
    snprintf(request, sizeof(request), "FLUSH * RTSP/1.0\r\nRTP-Info: %s\r\nCSeq: 9\r\n\r\n", kMacFlushRtpInfo);
    CHECK(Handle(&s, request, reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 200 OK\r\n", 17) == 0);
    CHECK_EQ_INT(s.flush_pending, 1);
    CHECK_EQ_INT(s.flush_rtptime, 1150881518u);
}

/* Methods not handled get 501 with their CSeq, so the sender can match it. */
static void answers_unhandled_methods_with_501(void)
{
    ab_session s;
    char reply[512];
    ab_session_init(&s, ab_test_airport_key(), kIp, kId, &kPorts);
    CHECK(Handle(&s, "PAUSE * RTSP/1.0\r\nCSeq: 5\r\n\r\n", reply, sizeof(reply)) > 0);
    CHECK(strncmp(reply, "RTSP/1.0 501 Not Implemented\r\n", 30) == 0);
    CHECK(strstr(reply, "\r\nCSeq: 5\r\n") != NULL);
    CHECK(ab_session_bad_request(reply, sizeof(reply) - 1) > 0);
    reply[ab_session_bad_request(reply, sizeof(reply) - 1)] = '\0';
    CHECK_EQ_STR(reply, "RTSP/1.0 400 Bad Request\r\nServer: AirTunes/105.1\r\nContent-Length: 0\r\n\r\n");
}

/* The Bonjour name's prefix must be the device ID signed in Apple-Response. */
/* While AirBeige measures its own output, a sender must be refused as
   shairport-sync refuses one when another is playing, so it reports the
   receiver busy instead of streaming into a measurement; picking the
   receiver (OPTIONS, with or without a challenge) still works. */
static void turns_streams_away_while_busy(void)
{
    static const char *const kRefused[] = {
        "ANNOUNCE rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 7\r\n\r\n",
        "SETUP rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 7\r\n\r\n",
        "RECORD rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 7\r\n\r\n" };
    static const char *const kAnswered[] = {
        "OPTIONS * RTSP/1.0\r\nCSeq: 7\r\n\r\n",
        "SET_PARAMETER rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 7\r\n\r\n",
        "TEARDOWN rtsp://192.0.2.149/1 RTSP/1.0\r\nCSeq: 7\r\n\r\n" };
    ab_rtsp_request req;
    char reply[256];
    size_t i;
    for (i = 0; i < sizeof(kRefused) / sizeof(kRefused[0]); i++) {
        CHECK(ab_rtsp_parse(kRefused[i], strlen(kRefused[i]), &req));
        CHECK(ab_session_refused_while_busy(req.method));
        CHECK(ab_session_busy_reply(&req, reply, sizeof(reply)) > 0);
        CHECK(strncmp(reply, "RTSP/1.0 453 Unauthorized\r\n", 27) == 0);
        CHECK(strstr(reply, "\r\nCSeq: 7\r\n") != NULL);
    }
    for (i = 0; i < sizeof(kAnswered) / sizeof(kAnswered[0]); i++) {
        CHECK(ab_rtsp_parse(kAnswered[i], strlen(kAnswered[i]), &req));
        CHECK(!ab_session_refused_while_busy(req.method));
    }
}

static void names_the_service_after_the_device_id(void)
{
    char name[64];
    CHECK_EQ_INT(ab_raop_instance_name(kId, "Media G4", name, sizeof(name)), 21);
    CHECK_EQ_STR(name, "000393123456@Media G4");
    CHECK_EQ_INT(ab_raop_instance_name(kId, "Media G4", name, 21), 0);
}

/* macOS streams only to receivers offering encryption and ALAC; metadata is
   left out so no cover art arrives. The record must be valid DNS TXT rdata. */
static void advertises_what_macos_requires(void)
{
    uint8_t txt[256];
    size_t len = ab_raop_txt_record(txt, sizeof(txt)), pos = 0;
    int has_et = 0, has_cn = 0, has_md = 0, entries = 0;

    CHECK(len > 0);
    while (pos < len) {
        size_t n = txt[pos++];
        CHECK(pos + n <= len);
        if (n == 6 && memcmp(txt + pos, "et=0,1", 6) == 0) has_et = 1;
        if (n == 6 && memcmp(txt + pos, "cn=0,1", 6) == 0) has_cn = 1;
        if (n >= 3 && memcmp(txt + pos, "md=", 3) == 0) has_md = 1;
        pos += n;
        entries++;
    }
    CHECK_EQ_INT(pos, len);
    CHECK(has_et && has_cn && !has_md);
    CHECK_EQ_INT(entries, 16);
    CHECK_EQ_INT(ab_raop_txt_record(txt, 20), 0);
}

int main(void)
{
    RUN(answers_the_macos_challenge);
    RUN(answers_a_plain_options_without_a_signature);
    RUN(accepts_the_macos_announce);
    RUN(refuses_an_announce_whose_key_does_not_decrypt);
    RUN(sets_up_with_the_macos_transport);
    RUN(refuses_setup_out_of_order_or_without_ports);
    RUN(starts_recording);
    RUN(keeps_the_volume_macos_sends);
    RUN(records_a_flush);
    RUN(tears_down);
    RUN(answers_unhandled_methods_with_501);
    RUN(turns_streams_away_while_busy);
    RUN(names_the_service_after_the_device_id);
    RUN(advertises_what_macos_requires);
    return check_failures;
}
