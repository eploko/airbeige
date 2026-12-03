#include "sdp.h"
#include "airplay_crypto.h"
#include "check.h"
#include "test_key.h"
#include "vectors_macos27.h"

static ab_span Span(const char *text)
{
    ab_span s = { text, strlen(text) };
    return s;
}

/* macOS's real ANNOUNCE must yield everything the session is built from:
   ALAC with its 12 decoder settings, the key material and the latency bounds. */
static void reads_the_macos_announce(void)
{
    static const uint32_t kExpectedFmtp[AB_FMTP_COUNT] = { 96, 352, 0, 16, 40, 10, 14, 2, 255, 0, 0, 44100 };
    ab_sdp sdp;
    int i;

    CHECK_EQ_INT(ab_sdp_parse(Span(kMacAnnounceSdp), &sdp), 1);
    CHECK_EQ_INT(sdp.codec, AB_CODEC_ALAC);
    CHECK_EQ_INT(sdp.fmtp_count, AB_FMTP_COUNT);
    for (i = 0; i < AB_FMTP_COUNT; i++) CHECK_EQ_INT(sdp.fmtp[i], kExpectedFmtp[i]);
    CHECK_EQ_INT(sdp.encrypted, 1);
    CHECK_EQ_INT(sdp.rsaaeskey.len, strlen(kMacRsaAesKey));
    CHECK_EQ_MEM(sdp.rsaaeskey.ptr, kMacRsaAesKey, strlen(kMacRsaAesKey));
    CHECK_EQ_INT(sdp.aesiv.len, strlen(kMacAesIv));
    CHECK_EQ_MEM(sdp.aesiv.ptr, kMacAesIv, strlen(kMacAesIv));
    CHECK_EQ_INT(sdp.min_latency, 11025);
    CHECK_EQ_INT(sdp.max_latency, 88200);
}

/* The parsed key span must be usable as it is: this is the path ANNOUNCE takes. */
static void parsed_key_decrypts_to_a_session_key(void)
{
    ab_sdp sdp;
    uint8_t key[16];
    CHECK_EQ_INT(ab_sdp_parse(Span(kMacAnnounceSdp), &sdp), 1);
    CHECK_EQ_INT(ab_decrypt_session_key(ab_test_airport_key(), sdp.rsaaeskey.ptr, sdp.rsaaeskey.len, key), 1);
}

/* We advertise cn=0,1 and et=0,1 because macOS insists, so another sender may
   pick unencrypted streams or raw PCM; those must parse too. */
static void accepts_unencrypted_and_pcm_streams(void)
{
    static const char kUnencryptedAlac[] =
        "v=0\r\nm=audio 0 RTP/AVP 96\r\na=rtpmap:96 AppleLossless\r\n"
        "a=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100\r\n";
    static const char kPcm[] = "v=0\nm=audio 0 RTP/AVP 96\na=rtpmap:96 L16/44100/2\n";
    ab_sdp sdp;

    CHECK_EQ_INT(ab_sdp_parse(Span(kUnencryptedAlac), &sdp), 1);
    CHECK_EQ_INT(sdp.encrypted, 0);
    CHECK_EQ_INT(sdp.min_latency, 0);
    CHECK_EQ_INT(ab_sdp_parse(Span(kPcm), &sdp), 1);
    CHECK_EQ_INT(sdp.codec, AB_CODEC_L16);
}

/* Half the key material, a short fmtp, or an unknown codec cannot be played;
   ANNOUNCE must be refused rather than set up a stream that cannot decode. */
static void refuses_streams_it_cannot_play(void)
{
    static const char kKeyOnly[] =
        "a=rtpmap:96 AppleLossless\r\na=fmtp:96 352 0 16 40 10 14 2 255 0 0 44100\r\na=rsaaeskey:AAAA\r\n";
    static const char kShortFmtp[] = "a=rtpmap:96 AppleLossless\r\na=fmtp:96 352 0 16\r\n";
    static const char kAac[] = "a=rtpmap:96 mpeg4-generic/44100/2\r\n";

    ab_sdp sdp;
    CHECK_EQ_INT(ab_sdp_parse(Span(kKeyOnly), &sdp), 0);
    CHECK_EQ_INT(ab_sdp_parse(Span(kShortFmtp), &sdp), 0);
    CHECK_EQ_INT(ab_sdp_parse(Span(kAac), &sdp), 0);
    CHECK_EQ_INT(ab_sdp_parse(Span(""), &sdp), 0);
}

int main(void)
{
    RUN(reads_the_macos_announce);
    RUN(parsed_key_decrypts_to_a_session_key);
    RUN(accepts_unencrypted_and_pcm_streams);
    RUN(refuses_streams_it_cannot_play);
    return check_failures;
}
