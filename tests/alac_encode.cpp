/* Test helper: Apple's ALAC encoder set up the way its convert utility does,
   making 16-bit stereo packets of 352 frames like the ones macOS sends. */
#include "alac_encode.h"

#include "ALACAudioTypes.h"
#include "ALACEncoder.h"

static ALACEncoder *Encoder(AudioFormatDescription *in, AudioFormatDescription *out)
{
    static ALACEncoder *encoder = 0;
    in->mSampleRate = 44100;
    in->mFormatID = kALACFormatLinearPCM;
    in->mFormatFlags = kALACFormatFlagIsSignedInteger | kALACFormatFlagIsPacked | kALACFormatFlagsNativeEndian;
    in->mBytesPerPacket = in->mBytesPerFrame = 4;
    in->mFramesPerPacket = 1;
    in->mChannelsPerFrame = 2;
    in->mBitsPerChannel = 16;
    in->mReserved = 0;

    out->mSampleRate = 44100;
    out->mFormatID = kALACFormatAppleLossless;
    out->mFormatFlags = 1; /* the convert utility's "16-bit source data" */
    out->mBytesPerPacket = out->mBytesPerFrame = out->mBitsPerChannel = out->mReserved = 0;
    out->mFramesPerPacket = TEST_ALAC_FRAMES;
    out->mChannelsPerFrame = 2;

    if (!encoder) {
        encoder = new ALACEncoder;
        encoder->SetFrameSize(TEST_ALAC_FRAMES);
        encoder->InitializeEncoder(*out);
    }
    return encoder;
}

extern "C" size_t test_alac_encode(const int16_t *pcm, uint8_t *out, size_t cap)
{
    AudioFormatDescription in, fmt;
    ALACEncoder *encoder = Encoder(&in, &fmt);
    int32_t bytes = TEST_ALAC_FRAMES * 4;
    if (cap < (size_t)bytes + 64) return 0;
    if (encoder->Encode(in, fmt, (unsigned char *)pcm, out, &bytes) != 0) return 0;
    return (size_t)bytes;
}

extern "C" size_t test_alac_cookie(uint8_t *out, size_t cap)
{
    AudioFormatDescription in, fmt;
    ALACEncoder *encoder = Encoder(&in, &fmt);
    uint32_t size = (uint32_t)cap;
    encoder->GetMagicCookie(out, &size);
    return size;
}
