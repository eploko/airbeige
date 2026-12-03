#include "alac_decoder.h"

#include <new>
#include "ALACBitUtilities.h"
#include "ALACDecoder.h"

struct ab_alac {
    ALACDecoder decoder;
    uint32_t channels;
};

static void Put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

extern "C" ab_alac *ab_alac_create(const uint32_t fmtp[12])
{
    /* fmtp: payload type, frames per packet, compatible version, bit depth,
       pb, mb, kb, channels, max run, max frame bytes, average bit rate,
       sample rate. The decoder wants them as a big-endian ALACSpecificConfig. */
    uint8_t cookie[24];
    ab_alac *d;

    if (fmtp[1] == 0 || fmtp[1] > AB_ALAC_MAX_FRAMES || fmtp[3] != 16 || fmtp[7] < 1 || fmtp[7] > 2) return 0;
    Put32(cookie, fmtp[1]);
    cookie[4] = (uint8_t)fmtp[2];
    cookie[5] = (uint8_t)fmtp[3];
    cookie[6] = (uint8_t)fmtp[4];
    cookie[7] = (uint8_t)fmtp[5];
    cookie[8] = (uint8_t)fmtp[6];
    cookie[9] = (uint8_t)fmtp[7];
    cookie[10] = (uint8_t)(fmtp[8] >> 8);
    cookie[11] = (uint8_t)fmtp[8];
    Put32(cookie + 12, fmtp[9]);
    Put32(cookie + 16, fmtp[10]);
    Put32(cookie + 20, fmtp[11]);

    d = new (std::nothrow) ab_alac;
    if (!d) return 0;
    d->channels = fmtp[7];
    if (d->decoder.Init(cookie, sizeof(cookie)) != 0) {
        delete d;
        return 0;
    }
    return d;
}

extern "C" int ab_alac_decode(ab_alac *d, const uint8_t *packet, size_t len,
    int16_t *pcm, uint32_t max_frames, uint32_t *frames)
{
    BitBuffer bits;
    uint32_t got = 0;

    if (max_frames < d->decoder.mConfig.frameLength) return 0;
    BitBufferInit(&bits, (uint8_t *)packet, (uint32_t)len);
    if (d->decoder.Decode(&bits, (uint8_t *)pcm, d->decoder.mConfig.frameLength, d->channels, &got) != 0) return 0;
    *frames = got;
    return 1;
}

extern "C" void ab_alac_destroy(ab_alac *d)
{
    delete d;
}
