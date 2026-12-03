#include "alac_decoder.h"
#include "alac_encode.h"
#include "check.h"

/* macOS 27's ANNOUNCE fmtp (see vectors_macos27.h). */
static const uint32_t kMacFmtp[12] = { 96, 352, 0, 16, 40, 10, 14, 2, 255, 0, 0, 44100 };

static unsigned gSeed = 2026;
static int16_t Noise(int amplitude)
{
    gSeed = gSeed * 1103515245u + 12345u;
    return (int16_t)((int)((gSeed >> 16) % (2u * (unsigned)amplitude + 1u)) - amplitude);
}

/* A stereo test signal with structure (for prediction) and noise (for the
   entropy coder): two different integer triangle waves plus noise. */
static void Signal(int16_t *pcm, uint32_t start)
{
    uint32_t i;
    for (i = 0; i < TEST_ALAC_FRAMES; i++) {
        uint32_t t = start + i;
        int left = (int)(t % 200) * 300 - 30000;
        int right = (int)((t * 3) % 500) * 100 - 25000;
        pcm[2 * i] = (int16_t)(left / 2 + Noise(2000));
        pcm[2 * i + 1] = (int16_t)(right / 2 + Noise(500));
    }
}

static uint32_t Be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Our decoder is configured from macOS's fmtp, not from a cookie. Apple's own
   encoder, set up for 352-frame 16-bit stereo, must describe the same stream
   in its cookie, or the fmtp mapping is wrong. */
static void macos_fmtp_matches_apples_own_configuration(void)
{
    uint8_t cookie[64];
    CHECK(test_alac_cookie(cookie, sizeof(cookie)) >= 24);
    CHECK_EQ_INT(Be32(cookie), kMacFmtp[1]);           /* frame length */
    CHECK_EQ_INT(cookie[4], kMacFmtp[2]);              /* compatible version */
    CHECK_EQ_INT(cookie[5], kMacFmtp[3]);              /* bit depth */
    CHECK_EQ_INT(cookie[6], kMacFmtp[4]);              /* pb */
    CHECK_EQ_INT(cookie[7], kMacFmtp[5]);              /* mb */
    CHECK_EQ_INT(cookie[8], kMacFmtp[6]);              /* kb */
    CHECK_EQ_INT(cookie[9], kMacFmtp[7]);              /* channels */
    CHECK_EQ_INT((cookie[10] << 8) | cookie[11], kMacFmtp[8]); /* max run */
    CHECK_EQ_INT(Be32(cookie + 20), kMacFmtp[11]);     /* sample rate */
}

/* Apple Lossless is lossless: 200 packets (1.6 s) encoded by Apple's encoder
   and decoded by our wrapper must come back bit for bit. */
static void decodes_apple_encoded_packets_bit_exactly(void)
{
    ab_alac *d = ab_alac_create(kMacFmtp);
    int16_t source[TEST_ALAC_FRAMES * 2], decoded[AB_ALAC_MAX_FRAMES * 2];
    uint8_t packet[TEST_ALAC_FRAMES * 4 + 64];
    uint32_t p, frames;
    int exact = 1, decoded_all = 1;

    CHECK(d != NULL);
    if (!d) return;
    for (p = 0; p < 200; p++) {
        size_t len;
        Signal(source, p * TEST_ALAC_FRAMES);
        len = test_alac_encode(source, packet, sizeof(packet));
        if (!len || !ab_alac_decode(d, packet, len, decoded, AB_ALAC_MAX_FRAMES, &frames) || frames != TEST_ALAC_FRAMES) {
            decoded_all = 0;
            break;
        }
        if (memcmp(decoded, source, sizeof(source)) != 0) exact = 0;
    }
    CHECK(decoded_all);
    CHECK(exact);
    ab_alac_destroy(d);
}

/* Silence and the extremes of the 16-bit range survive too. */
static void round_trips_silence_and_full_scale(void)
{
    ab_alac *d = ab_alac_create(kMacFmtp);
    int16_t source[TEST_ALAC_FRAMES * 2], decoded[AB_ALAC_MAX_FRAMES * 2];
    uint8_t packet[TEST_ALAC_FRAMES * 4 + 64];
    uint32_t i, frames = 0;
    size_t len;

    CHECK(d != NULL);
    if (!d) return;
    memset(source, 0, sizeof(source));
    len = test_alac_encode(source, packet, sizeof(packet));
    CHECK(ab_alac_decode(d, packet, len, decoded, AB_ALAC_MAX_FRAMES, &frames));
    CHECK_EQ_MEM(decoded, source, sizeof(source));

    for (i = 0; i < TEST_ALAC_FRAMES * 2; i++) source[i] = (i / 2) % 2 ? 32767 : -32768;
    len = test_alac_encode(source, packet, sizeof(packet));
    CHECK(ab_alac_decode(d, packet, len, decoded, AB_ALAC_MAX_FRAMES, &frames));
    CHECK_EQ_INT(frames, TEST_ALAC_FRAMES);
    CHECK_EQ_MEM(decoded, source, sizeof(source));
    ab_alac_destroy(d);
}

/* Streams the G4 cannot play, or that would overflow its fixed buffers, are
   refused at set-up rather than discovered in the middle of playback. */
static void refuses_unsupported_streams(void)
{
    uint32_t fmtp[12];
    memcpy(fmtp, kMacFmtp, sizeof(fmtp));
    fmtp[3] = 24;
    CHECK(ab_alac_create(fmtp) == NULL);
    memcpy(fmtp, kMacFmtp, sizeof(fmtp));
    fmtp[7] = 6;
    CHECK(ab_alac_create(fmtp) == NULL);
    memcpy(fmtp, kMacFmtp, sizeof(fmtp));
    fmtp[1] = AB_ALAC_MAX_FRAMES + 1;
    CHECK(ab_alac_create(fmtp) == NULL);
}

/* The output buffer must hold a whole packet; a smaller one is refused. */
static void refuses_a_short_output_buffer(void)
{
    ab_alac *d = ab_alac_create(kMacFmtp);
    int16_t source[TEST_ALAC_FRAMES * 2], decoded[TEST_ALAC_FRAMES * 2];
    uint8_t packet[TEST_ALAC_FRAMES * 4 + 64];
    uint32_t frames;
    size_t len;
    CHECK(d != NULL);
    if (!d) return;
    Signal(source, 0);
    len = test_alac_encode(source, packet, sizeof(packet));
    CHECK_EQ_INT(ab_alac_decode(d, packet, len, decoded, TEST_ALAC_FRAMES - 1, &frames), 0);
    ab_alac_destroy(d);
}

int main(void)
{
    RUN(macos_fmtp_matches_apples_own_configuration);
    RUN(decodes_apple_encoded_packets_bit_exactly);
    RUN(round_trips_silence_and_full_scale);
    RUN(refuses_unsupported_streams);
    RUN(refuses_a_short_output_buffer);
    return check_failures;
}
