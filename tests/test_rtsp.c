#include "rtsp.h"
#include "check.h"
#include "vectors_macos27.h"

/* The challenge OPTIONS as macOS 27 sent it (header order from the log). */
static const char kOptions[] =
    "OPTIONS * RTSP/1.0\r\n"
    "Apple-Challenge: XBWKSVnWOKe0hMjWtfYQfQ==\r\n"
    "CSeq: 3\r\n"
    "DACP-ID: 908989CD41437BB0\r\n"
    "Active-Remote: 3315071233\r\n"
    "User-Agent: AirPlay/1005.13.5\r\n"
    "\r\n";

static size_t BuildAnnounce(char *out, size_t cap)
{
    return (size_t)snprintf(out, cap,
        "ANNOUNCE rtsp://192.0.2.149/11296121950637343157 RTSP/1.0\r\n"
        "Content-Length: %d\r\n"
        "Content-Type: application/sdp\r\n"
        "CSeq: 4\r\n"
        "User-Agent: AirPlay/1005.13.5\r\n"
        "\r\n%s", MAC_ANNOUNCE_SDP_LENGTH, kMacAnnounceSdp);
}

/* The rebuilt SDP must be exactly what macOS declared, or every later test
   built on it is testing something macOS never sent. */
static void captured_sdp_has_the_declared_length(void)
{
    CHECK_EQ_INT(strlen(kMacAnnounceSdp), MAC_ANNOUNCE_SDP_LENGTH);
}

/* TCP delivers arbitrary chunks: a request is handled only once all of it,
   body included, has arrived, and back-to-back requests are split correctly. */
static void frames_requests_from_a_byte_stream(void)
{
    char buf[4096];
    size_t n = BuildAnnounce(buf, sizeof(buf));

    CHECK_EQ_INT(ab_rtsp_request_length(kOptions, strlen(kOptions), 8192), strlen(kOptions));
    CHECK_EQ_INT(ab_rtsp_request_length(kOptions, 20, 8192), 0);
    CHECK_EQ_INT(ab_rtsp_request_length(buf, n, 8192), n);
    CHECK_EQ_INT(ab_rtsp_request_length(buf, n - 1, 8192), 0); /* last body byte missing */

    memcpy(buf, kOptions, strlen(kOptions));
    memcpy(buf + strlen(kOptions), kOptions, strlen(kOptions));
    CHECK_EQ_INT(ab_rtsp_request_length(buf, 2 * strlen(kOptions), 8192), strlen(kOptions));
}

/* The receive buffer on the G4 is fixed: a request that cannot fit, or lies
   about its length, must be refused rather than waited for forever. */
static void refuses_oversized_and_malformed_lengths(void)
{
    char buf[4096];
    size_t n = BuildAnnounce(buf, sizeof(buf));
    static const char kBadLength[] = "SET_PARAMETER * RTSP/1.0\r\nContent-Length: lots\r\n\r\n";

    CHECK_EQ_INT(ab_rtsp_request_length(buf, n, 512), -1);
    CHECK_EQ_INT(ab_rtsp_request_length(buf, 100, 100), -1); /* headers alone overflow */
    CHECK_EQ_INT(ab_rtsp_request_length(kBadLength, strlen(kBadLength), 8192), -1);
}

/* Header names are case-insensitive in RTSP; macOS sends "CSeq", others may not. */
static void parses_the_macos_challenge_request(void)
{
    ab_rtsp_request req;
    ab_span v;

    CHECK_EQ_INT(ab_rtsp_parse(kOptions, strlen(kOptions), &req), 1);
    CHECK_EQ_INT(req.method, AB_RTSP_OPTIONS);
    CHECK(req.uri.len == 1 && req.uri.ptr[0] == '*');
    CHECK_EQ_INT(req.header_count, 5);
    CHECK(ab_rtsp_header(&req, "cseq", &v) && v.len == 1 && v.ptr[0] == '3');
    CHECK(ab_rtsp_header(&req, "APPLE-CHALLENGE", &v) && v.len == 24
        && memcmp(v.ptr, "XBWKSVnWOKe0hMjWtfYQfQ==", 24) == 0);
    CHECK(!ab_rtsp_header(&req, "Session", &v));
    CHECK_EQ_INT(req.body.len, 0);
}

/* The SDP body must come through intact: it carries the AES key. */
static void parses_an_announce_body(void)
{
    char buf[4096];
    size_t n = BuildAnnounce(buf, sizeof(buf));
    ab_rtsp_request req;

    CHECK_EQ_INT(ab_rtsp_parse(buf, n, &req), 1);
    CHECK_EQ_INT(req.method, AB_RTSP_ANNOUNCE);
    CHECK_EQ_INT(req.body.len, MAC_ANNOUNCE_SDP_LENGTH);
    CHECK_EQ_MEM(req.body.ptr, kMacAnnounceSdp, MAC_ANNOUNCE_SDP_LENGTH);
}

/* shairport-sync accepts CR, LF and CRLF line endings; senders other than
   macOS may use any of them. */
static void accepts_lf_and_cr_line_endings(void)
{
    static const char kLf[] = "FLUSH * RTSP/1.0\nCSeq: 9\nRTP-Info: seq=1;rtptime=2\n\n";
    static const char kCr[] = "TEARDOWN * RTSP/1.0\rCSeq: 10\r\rX";
    ab_rtsp_request req;
    ab_span v;

    CHECK_EQ_INT(ab_rtsp_request_length(kLf, strlen(kLf), 8192), strlen(kLf));
    CHECK_EQ_INT(ab_rtsp_parse(kLf, strlen(kLf), &req), 1);
    CHECK_EQ_INT(req.method, AB_RTSP_FLUSH);
    CHECK(ab_rtsp_header(&req, "RTP-Info", &v) && v.len == 15);

    /* With CR endings the parser needs one byte past the final CR to know it is
       not the start of CRLF; here a following request supplies it. */
    CHECK_EQ_INT(ab_rtsp_request_length(kCr, strlen(kCr), 8192), strlen(kCr) - 1);
    CHECK_EQ_INT(ab_rtsp_parse(kCr, strlen(kCr) - 1, &req), 1);
    CHECK_EQ_INT(req.method, AB_RTSP_TEARDOWN);
}

/* Malformed requests get a 400 rather than a guess at their meaning. */
static void rejects_malformed_requests(void)
{
    static const char kVersion[] = "OPTIONS * RTSP/2.0\r\nCSeq: 1\r\n\r\n";
    static const char kNoSpace[] = "OPTIONS * RTSP/1.0\r\nCSeq:1\r\n\r\n";
    static const char kNoUri[] = "OPTIONS RTSP/1.0\r\n\r\n";
    ab_rtsp_request req;

    CHECK_EQ_INT(ab_rtsp_parse(kVersion, strlen(kVersion), &req), 0);
    CHECK_EQ_INT(ab_rtsp_parse(kNoSpace, strlen(kNoSpace), &req), 0);
    CHECK_EQ_INT(ab_rtsp_parse(kNoUri, strlen(kNoUri), &req), 0);
}

/* Unknown methods are recognised as such so they can get a 501, and extra
   headers beyond 16 are dropped, not treated as an error, as in shairport-sync. */
static void tolerates_unknown_methods_and_many_headers(void)
{
    char buf[1024];
    size_t n;
    int i;
    ab_rtsp_request req;

    n = (size_t)snprintf(buf, sizeof(buf), "PAUSE * RTSP/1.0\r\n");
    for (i = 0; i < 20; i++) n += (size_t)snprintf(buf + n, sizeof(buf) - n, "X-%d: %d\r\n", i, i);
    n += (size_t)snprintf(buf + n, sizeof(buf) - n, "\r\n");

    CHECK_EQ_INT(ab_rtsp_parse(buf, n, &req), 1);
    CHECK_EQ_INT(req.method, AB_RTSP_OTHER);
    CHECK_EQ_INT(req.header_count, AB_RTSP_MAX_HEADERS);
}

/* SETUP gives the sender's control and timing ports, FLUSH the RTP time to
   flush to; both use "key=value;" lists. A key must match a whole item:
   "port=" must not find control_port. */
static void reads_ports_and_rtptime_from_parameter_lists(void)
{
    ab_span transport = { kMacSetupTransport, strlen(kMacSetupTransport) };
    ab_span rtp_info = { kMacFlushRtpInfo, strlen(kMacFlushRtpInfo) };
    uint32_t v = 0;

    CHECK(ab_rtsp_uint_param(transport, "timing_port=", &v) && v == 55381);
    CHECK(ab_rtsp_uint_param(transport, "control_port=", &v) && v == 60814);
    CHECK(!ab_rtsp_uint_param(transport, "port=", &v));
    CHECK(ab_rtsp_uint_param(rtp_info, "rtptime=", &v) && v == 1150881518u);
    CHECK(ab_rtsp_uint_param(rtp_info, "seq=", &v) && v == 5518);
    CHECK(!ab_rtsp_uint_param(rtp_info, "ssrc=", &v));
}

/* The reply must match shairport-sync's byte layout, which macOS accepts:
   Apple-Response first, CSeq echoed, Server, method headers, Content-Length last. */
static void builds_replies_in_shairport_syncs_layout(void)
{
    static const char kExpected[] =
        "RTSP/1.0 200 OK\r\n"
        "Apple-Response: SIGNATURE\r\n"
        "CSeq: 3\r\n"
        "Server: AirTunes/105.1\r\n"
        "Public: ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER\r\n"
        "Content-Length: 0\r\n"
        "\r\n";
    ab_rtsp_request req;
    ab_rtsp_response resp;
    char out[512];
    size_t n;

    ab_rtsp_parse(kOptions, strlen(kOptions), &req);
    ab_rtsp_response_begin(&resp, out, sizeof(out), 200, &req, "SIGNATURE");
    ab_rtsp_response_header(&resp, "Public",
        "ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER");
    n = ab_rtsp_response_finish(&resp, NULL, 0);
    CHECK_EQ_INT(n, strlen(kExpected));
    CHECK_EQ_MEM(out, kExpected, strlen(kExpected));
}

/* GET_PARAMETER volume replies carry a body; error replies have their own text. */
static void builds_replies_with_bodies_and_error_codes(void)
{
    static const char kBody[] = "\r\nvolume: -20.000000\r\n";
    static const char kExpected[] =
        "RTSP/1.0 456 Header Field Not Valid for Resource\r\n"
        "Server: AirTunes/105.1\r\n"
        "Content-Length: 22\r\n"
        "\r\n"
        "\r\nvolume: -20.000000\r\n";
    ab_rtsp_response resp;
    char out[256];
    size_t n;

    ab_rtsp_response_begin(&resp, out, sizeof(out), 456, NULL, NULL);
    n = ab_rtsp_response_finish(&resp, kBody, strlen(kBody));
    CHECK_EQ_INT(n, strlen(kExpected));
    CHECK_EQ_MEM(out, kExpected, strlen(kExpected));
}

/* A reply that does not fit the fixed buffer must be reported, never truncated. */
static void reports_reply_overflow(void)
{
    ab_rtsp_response resp;
    char out[40];
    ab_rtsp_response_begin(&resp, out, sizeof(out), 200, NULL, NULL);
    ab_rtsp_response_header(&resp, "Public", "ANNOUNCE, SETUP, RECORD");
    CHECK_EQ_INT(ab_rtsp_response_finish(&resp, NULL, 0), 0);
}

int main(void)
{
    RUN(captured_sdp_has_the_declared_length);
    RUN(frames_requests_from_a_byte_stream);
    RUN(refuses_oversized_and_malformed_lengths);
    RUN(parses_the_macos_challenge_request);
    RUN(parses_an_announce_body);
    RUN(accepts_lf_and_cr_line_endings);
    RUN(rejects_malformed_requests);
    RUN(tolerates_unknown_methods_and_many_headers);
    RUN(reads_ports_and_rtptime_from_parameter_lists);
    RUN(builds_replies_in_shairport_syncs_layout);
    RUN(builds_replies_with_bodies_and_error_codes);
    RUN(reports_reply_overflow);
    return check_failures;
}
