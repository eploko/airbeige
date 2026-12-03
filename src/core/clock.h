#ifndef AIRBEIGE_CLOCK_H
#define AIRBEIGE_CLOCK_H

#include <stddef.h>
#include <stdint.h>

/* Maps the receiver's clock to the sender's, from timing exchanges on the
   timing port, after shairport-sync 5.6.3 (rtp.c:726-951): each exchange
   gives an offset sample whose dispersion is its round trip less the sender's
   processing time; older samples are trusted less over time; the estimate is
   anchored on the sample with the lowest dispersion; and once there is enough
   history, a least-squares fit adds the drift between the two clocks.

   All times are in microseconds. "remote" is the sender's NTP time converted
   with ab_ntp_to_us; "local" is the receiver's own monotonic clock.

   Contexts on the G4: ab_clock_add_exchange uses floating point, so call it
   at task time only. The conversions are integer-only and safe anywhere. */

#define AB_CLOCK_HISTORY 64
#define AB_CLOCK_MAX_ROUND_TRIP_US 200000 /* longer exchanges are discarded */
#define AB_CLOCK_FIT_MIN_SAMPLES 8
#define AB_CLOCK_FIT_MIN_SPAN_US 30000000 /* 30 s of history before fitting drift */
#define AB_CLOCK_MAX_DRIFT_PPB 1000000    /* 1000 ppm: anything more is a bad fit */

typedef struct {
    int64_t local_us;
    int64_t offset_us;     /* remote - local */
    int64_t dispersion_us; /* grows as the sample ages */
} ab_clock_sample;

/* The estimate the model publishes: offset(local) = anchor_offset_us
   + drift_ppb * (local - anchor_local_us) / 1e9. Small and self-contained, so
   it can be copied to interrupt time as a whole. */
typedef struct {
    int valid;
    int64_t anchor_local_us;
    int64_t anchor_offset_us;
    int32_t drift_ppb;
} ab_clock_estimate;

typedef struct {
    ab_clock_sample samples[AB_CLOCK_HISTORY];
    int count;
    int next;
    ab_clock_estimate estimate;
} ab_clock;

/* NTP 32.32 fixed point (seconds since 1900) to microseconds. */
int64_t ab_ntp_to_us(uint64_t ntp);

void ab_clock_init(ab_clock *clock);

/* Records one timing exchange: the local times the request left and the reply
   arrived, and the sender's receive and transmit times from the reply (NTP).
   Returns 1 if the sample was used, 0 if it was discarded. */
int ab_clock_add_exchange(ab_clock *clock, int64_t local_sent_us, int64_t local_received_us,
    uint64_t remote_received_ntp, uint64_t remote_sent_ntp);

/* Timing port packets (shairport-sync rtp.c:582-650, 767-807). The receiver
   asks; the sender answers with when it received the request and when it sent
   the reply, both NTP. */
#define AB_TIMING_PACKET_BYTES 32

/* A request: 80 D2 00 07, then zeros (shairport-sync fills in no timestamps). */
void ab_timing_request(uint8_t out[AB_TIMING_PACKET_BYTES]);

/* Reads a reply (packet[1] == 0xD3, 32 bytes). Returns 1 if it is one. */
int ab_timing_reply(const uint8_t *packet, size_t len, uint64_t *remote_received_ntp,
    uint64_t *remote_sent_ntp);

/* Conversions using an estimate. Only meaningful once it is valid. */
int64_t ab_clock_local_to_remote(const ab_clock_estimate *estimate, int64_t local_us);
int64_t ab_clock_remote_to_local(const ab_clock_estimate *estimate, int64_t remote_us);

#endif
