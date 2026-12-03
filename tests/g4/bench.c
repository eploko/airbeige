/* G4 measurements for plan step 2: how long the AirPlay crypto takes on the
   real machine, and whether Open Transport reports the Ethernet hardware
   address (used as the receiver's 6-byte device ID). Results go to "out". */
#include <stdio.h>
#include <string.h>
#include <Files.h> /* Universal Interfaces 3.4: before OpenTransportProviders.h */
#include <OpenTransport.h>
#include <OpenTransportProviders.h>
#include <Timer.h>

#include "airplay_crypto.h"
#include "base64.h"
#include "../vectors_macos27.h"
#include "../test_key.h"

#define RSA_RUNS 10
#define AES_RUNS 1000
#define AES_PACKET_BYTES 1408 /* a 352-frame stereo 16-bit packet */

static double NowMs(void)
{
    UnsignedWide w;
    Microseconds(&w);
    return ((double)w.hi * 4294967296.0 + (double)w.lo) / 1000.0;
}

static void ReportInterface(FILE *out)
{
    InetInterfaceInfo info;
    OSStatus err;
    int i;

    err = InitOpenTransport();
    if (err) { fprintf(out, "InitOpenTransport failed: %ld\n", (long)err); return; }
    memset(&info, 0, sizeof(info));
    err = OTInetGetInterfaceInfo(&info, kDefaultInetInterface);
    if (err) { fprintf(out, "OTInetGetInterfaceInfo failed: %ld\n", (long)err); CloseOpenTransport(); return; }
    fprintf(out, "Interface: IPv4 %lu.%lu.%lu.%lu, struct version %u\n",
        (unsigned long)(info.fAddress >> 24) & 255, (unsigned long)(info.fAddress >> 16) & 255,
        (unsigned long)(info.fAddress >> 8) & 255, (unsigned long)info.fAddress & 255, info.fVersion);
    fprintf(out, "Hardware address: length %u, pointer %s\n", info.fHWAddrLen, info.fHWAddr ? "set" : "NULL");
    if (info.fHWAddr && info.fHWAddrLen > 0 && info.fHWAddrLen <= 16) {
        fprintf(out, "Hardware address:");
        for (i = 0; i < info.fHWAddrLen; i++) fprintf(out, "%s%02X", i ? ":" : " ", info.fHWAddr[i]);
        fprintf(out, "\n");
    }
    CloseOpenTransport();
}

static void TimeCrypto(FILE *out)
{
    static const uint8_t ip[4] = { 192, 0, 2, 149 };
    static const uint8_t id[6] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6 };
    static uint8_t packet[AES_PACKET_BYTES];
    char response[400];
    uint8_t key[16], iv[16];
    ab_audio_cipher cipher;
    double start, total;
    int i, ok = 1;

    start = NowMs();
    for (i = 0; i < RSA_RUNS; i++)
        ok &= ab_apple_response(ab_test_airport_key(), kMacChallenge, strlen(kMacChallenge), ip, id, response, sizeof(response)) == 342;
    total = NowMs() - start;
    fprintf(out, "Apple-Response (RSA-2048 sign): %.1f ms each, %s\n", total / RSA_RUNS, ok ? "ok" : "FAILED");

    start = NowMs();
    for (i = 0; i < RSA_RUNS; i++)
        ok &= ab_decrypt_session_key(ab_test_airport_key(), kMacRsaAesKey, strlen(kMacRsaAesKey), key);
    total = NowMs() - start;
    fprintf(out, "Session key (RSA-2048 OAEP decrypt): %.1f ms each, %s\n", total / RSA_RUNS, ok ? "ok" : "FAILED");

    ab_base64_decode(kMacAesIv, strlen(kMacAesIv), iv, sizeof(iv));
    ab_audio_cipher_init(&cipher, key, iv);
    start = NowMs();
    for (i = 0; i < AES_RUNS; i++) ab_audio_cipher_decrypt(&cipher, packet, sizeof(packet));
    total = NowMs() - start;
    fprintf(out, "AES-128-CBC, %d-byte packet: %.1f us each (packets arrive every 7980 us)\n",
        AES_PACKET_BYTES, total * 1000.0 / AES_RUNS);
}

int main(void)
{
    FILE *out = fopen("out", "w");
    if (!out) return 1;
    ReportInterface(out);
    TimeCrypto(out);
    fclose(out);
    return 0;
}
