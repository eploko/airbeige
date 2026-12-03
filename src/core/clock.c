#include "clock.h"

#include <string.h>

int64_t ab_ntp_to_us(uint64_t ntp)
{
    uint64_t seconds = ntp >> 32;
    uint64_t fraction = ntp & 0xFFFFFFFFu;
    return (int64_t)(seconds * 1000000u + ((fraction * 1000000u) >> 32));
}

void ab_clock_init(ab_clock *clock)
{
    memset(clock, 0, sizeof(*clock));
}

/* Integer-only: safe in any context. */
static int64_t OffsetAt(const ab_clock_estimate *e, int64_t local_us)
{
    return e->anchor_offset_us + (int64_t)e->drift_ppb * (local_us - e->anchor_local_us) / 1000000000;
}

static void Publish(ab_clock *clock)
{
    ab_clock_estimate *e = &clock->estimate;
    const ab_clock_sample *best = &clock->samples[0];
    int i;
    int64_t oldest = clock->samples[0].local_us, newest = oldest;

    for (i = 1; i < clock->count; i++) {
        const ab_clock_sample *s = &clock->samples[i];
        if (s->dispersion_us < best->dispersion_us) best = s;
        if (s->local_us < oldest) oldest = s->local_us;
        if (s->local_us > newest) newest = s->local_us;
    }

    e->anchor_local_us = best->local_us;
    e->anchor_offset_us = best->offset_us;
    e->drift_ppb = 0;

    /* Drift: least squares over the samples that were not badly delayed (within
       twice the best dispersion), anchored at their centroid. Coordinates are
       taken relative to the best sample, so doubles keep full precision. */
    if (clock->count >= AB_CLOCK_FIT_MIN_SAMPLES && newest - oldest >= AB_CLOCK_FIT_MIN_SPAN_US) {
        double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        int64_t limit = 2 * best->dispersion_us + 1;
        for (i = 0; i < clock->count; i++) {
            const ab_clock_sample *s = &clock->samples[i];
            double x, y;
            if (s->dispersion_us > limit) continue;
            x = (double)(s->local_us - best->local_us);
            y = (double)(s->offset_us - best->offset_us);
            n += 1; sx += x; sy += y; sxx += x * x; sxy += x * y;
        }
        if (n >= AB_CLOCK_FIT_MIN_SAMPLES) {
            double den = n * sxx - sx * sx;
            if (den > 0) {
                double slope = (n * sxy - sx * sy) / den; /* offset change per local microsecond */
                double ppb = slope * 1e9;
                if (ppb > -AB_CLOCK_MAX_DRIFT_PPB && ppb < AB_CLOCK_MAX_DRIFT_PPB) {
                    e->drift_ppb = (int32_t)(ppb < 0 ? ppb - 0.5 : ppb + 0.5);
                    e->anchor_local_us = best->local_us + (int64_t)(sx / n);
                    e->anchor_offset_us = best->offset_us + (int64_t)(sy / n);
                }
            }
        }
    }
    e->valid = 1;
}

int ab_clock_add_exchange(ab_clock *clock, int64_t local_sent_us, int64_t local_received_us,
    uint64_t remote_received_ntp, uint64_t remote_sent_ntp)
{
    int64_t round_trip = local_received_us - local_sent_us;
    int64_t remote_received = ab_ntp_to_us(remote_received_ntp);
    int64_t remote_sent = ab_ntp_to_us(remote_sent_ntp);
    int64_t dispersion = round_trip - (remote_sent - remote_received);
    ab_clock_sample *s;
    int i;

    if (round_trip < 0 || round_trip >= AB_CLOCK_MAX_ROUND_TRIP_US) return 0;
    if (dispersion < 0) dispersion = 0;

    /* Age what we already have: each new exchange makes older ones 1% less
       trusted, so a sample from long ago cannot anchor the estimate forever. */
    for (i = 0; i < clock->count; i++)
        clock->samples[i].dispersion_us = clock->samples[i].dispersion_us * 101 / 100 + 1;

    s = &clock->samples[clock->next];
    s->local_us = local_received_us;
    /* The reply left the sender half a (corrected) round trip ago. */
    s->offset_us = remote_sent + dispersion / 2 - local_received_us;
    s->dispersion_us = dispersion;
    clock->next = (clock->next + 1) % AB_CLOCK_HISTORY;
    if (clock->count < AB_CLOCK_HISTORY) clock->count++;

    Publish(clock);
    return 1;
}

int64_t ab_clock_local_to_remote(const ab_clock_estimate *e, int64_t local_us)
{
    return local_us + OffsetAt(e, local_us);
}

int64_t ab_clock_remote_to_local(const ab_clock_estimate *e, int64_t remote_us)
{
    /* Solve local = remote - offset(local) by fixed-point iteration. Each step
       shrinks the error by the drift (at most 1e-3), so two steps take a guess
       that is off by milliseconds to well under a microsecond. */
    int64_t local = remote_us - e->anchor_offset_us;
    local = remote_us - OffsetAt(e, local);
    return remote_us - OffsetAt(e, local);
}

static uint64_t Be64(const uint8_t *p)
{
    uint64_t v = 0;
    int i;
    for (i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}

void ab_timing_request(uint8_t out[AB_TIMING_PACKET_BYTES])
{
    memset(out, 0, AB_TIMING_PACKET_BYTES);
    out[0] = 0x80;
    out[1] = 0xD2;
    out[3] = 0x07;
}

int ab_timing_reply(const uint8_t *packet, size_t len, uint64_t *remote_received_ntp,
    uint64_t *remote_sent_ntp)
{
    if (len < AB_TIMING_PACKET_BYTES || packet[1] != 0xD3) return 0;
    *remote_received_ntp = Be64(packet + 16);
    *remote_sent_ntp = Be64(packet + 24);
    return 1;
}
