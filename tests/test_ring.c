#include "ring.h"
#include "check.h"

#define SLOTS 8
#define FPP 4
#define CH 2

static int16_t gStorage[SLOTS * FPP * CH];
static volatile uint32_t gSlotRtp[SLOTS];

static void Ring(ab_ring *r)
{
    ab_ring_init(r, gStorage, gSlotRtp, SLOTS, FPP, CH);
}

/* A packet's samples: the RTP timestamp of each frame, so reads can be
   checked frame by frame (left) and channel by channel (right = -left). */
static int Put(ab_ring *r, uint32_t rtp)
{
    int16_t *slot = ab_ring_begin_write(r, rtp);
    uint32_t i;
    if (!slot) return 0;
    for (i = 0; i < FPP; i++) {
        slot[i * CH] = (int16_t)(rtp + i);
        slot[i * CH + 1] = (int16_t)-(int16_t)(rtp + i);
    }
    ab_ring_commit(r, rtp);
    return 1;
}

static int FramesAre(const int16_t *out, uint32_t first_rtp, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (out[i * CH] != (int16_t)(first_rtp + i) || out[i * CH + 1] != (int16_t)-(int16_t)(first_rtp + i)) return 0;
    return 1;
}

static int Silent(const int16_t *out, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n * CH; i++)
        if (out[i]) return 0;
    return 1;
}

/* Playback asks for runs of frames that do not line up with packets: the
   ring must stitch packets together in order, channels intact. */
static void reads_across_packet_boundaries(void)
{
    ab_ring r;
    int16_t out[16 * CH];
    Ring(&r);
    CHECK(Put(&r, 1000));
    CHECK(Put(&r, 1004));
    CHECK(Put(&r, 1008));
    CHECK_EQ_INT(ab_ring_read(&r, 1001, 6, out), 6);
    CHECK(FramesAre(out, 1001, 6));
    CHECK_EQ_INT(ab_ring_read(&r, 1007, 5, out), 5);
    CHECK(FramesAre(out, 1007, 5));
}

/* A lost packet is heard as silence for exactly its frames, and counted. */
static void plays_silence_for_missing_packets(void)
{
    ab_ring r;
    int16_t out[12 * CH];
    Ring(&r);
    Put(&r, 2000);
    Put(&r, 2008); /* 2004 lost */
    CHECK_EQ_INT(ab_ring_read(&r, 2000, 12, out), 8);
    CHECK(FramesAre(out, 2000, 4));
    CHECK(Silent(out + 4 * CH, 4));
    CHECK(FramesAre(out + 8 * CH, 2008, 4));
}

/* Packets arrive out of order (and resends arrive late); any order works as
   long as the packet has not started playing. */
static void accepts_out_of_order_packets(void)
{
    ab_ring r;
    int16_t out[12 * CH];
    Ring(&r);
    Put(&r, 3000);
    Put(&r, 3008);
    CHECK(Put(&r, 3004));
    CHECK_EQ_INT(ab_ring_read(&r, 3000, 12, out), 12);
    CHECK(FramesAre(out, 3000, 12));
}

/* A packet for audio already played, one off the packet grid, or one so far
   ahead it would overwrite audio still to play, is refused and counted. */
static void refuses_late_misaligned_and_distant_packets(void)
{
    ab_ring r;
    int16_t out[4 * CH];
    Ring(&r);
    Put(&r, 4000);
    ab_ring_read(&r, 4000, 4, out);
    CHECK_EQ_INT(Put(&r, 4000), 0);                  /* already played */
    CHECK_EQ_INT(Put(&r, 4006), 0);                  /* off the grid */
    CHECK_EQ_INT(Put(&r, 4004 + (SLOTS - 1) * FPP), 0); /* would wrap onto unplayed slots */
    CHECK(Put(&r, 4004 + (SLOTS - 2) * FPP));
    CHECK_EQ_INT(r.refused, 3);
}

/* Slots are reused as playback moves on; a slot's old packet must never be
   mistaken for the new one it is waiting for. */
static void reuses_slots_without_replaying_old_audio(void)
{
    ab_ring r;
    int16_t out[FPP * CH];
    uint32_t rtp;
    int ok = 1;
    Ring(&r);
    for (rtp = 5000; rtp < 5000 + 50 * FPP; rtp += FPP) {
        Put(&r, rtp);
        if (ab_ring_read(&r, rtp, FPP, out) != FPP || !FramesAre(out, rtp, FPP)) ok = 0;
    }
    CHECK(ok);
    /* The slot for the next packet still holds one from 8 packets ago. */
    CHECK_EQ_INT(ab_ring_read(&r, 5000 + 50 * FPP, FPP, out), 0);
    CHECK(Silent(out, FPP));
}

/* RTP timestamps wrap after 27 hours at 44.1 kHz; playback must carry on. */
static void survives_rtp_wraparound(void)
{
    ab_ring r;
    int16_t out[8 * CH];
    Ring(&r);
    Put(&r, 0xFFFFFFFCu);
    Put(&r, 0x00000000u);
    CHECK_EQ_INT(ab_ring_read(&r, 0xFFFFFFFEu, 4, out), 4);
    CHECK(FramesAre(out, 0xFFFFFFFEu, 4));
}

/* After FLUSH the stream may restart on a new grid; reset forgets the old one. */
static void starts_a_new_grid_after_reset(void)
{
    ab_ring r;
    int16_t out[4 * CH];
    Ring(&r);
    Put(&r, 6000);
    ab_ring_reset(&r);
    CHECK(Put(&r, 7001)); /* off the old grid, fine on the new one */
    CHECK_EQ_INT(ab_ring_read(&r, 7001, 4, out), 4);
    CHECK(FramesAre(out, 7001, 4));
    CHECK_EQ_INT(ab_ring_read(&r, 6000, 4, out), 0);
}

int main(void)
{
    RUN(reads_across_packet_boundaries);
    RUN(plays_silence_for_missing_packets);
    RUN(accepts_out_of_order_packets);
    RUN(refuses_late_misaligned_and_distant_packets);
    RUN(reuses_slots_without_replaying_old_audio);
    RUN(survives_rtp_wraparound);
    RUN(starts_a_new_grid_after_reset);
    return check_failures;
}
