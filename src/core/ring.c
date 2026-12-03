#include "ring.h"

#include <string.h>
#include "queue.h" /* AB_COMPILER_BARRIER */

void ab_ring_init(ab_ring *ring, int16_t *storage, volatile uint32_t *slot_rtp,
    uint32_t slots, uint32_t frames_per_packet, uint32_t channels)
{
    ring->pcm = storage;
    ring->slot_rtp = slot_rtp;
    ring->slots = slots;
    ring->frames_per_packet = frames_per_packet;
    ring->channels = channels;
    ring->refused = 0;
    ab_ring_reset(ring);
}

void ab_ring_reset(ab_ring *ring)
{
    uint32_t i;
    ring->has_base = 0;
    for (i = 0; i < ring->slots; i++) ring->slot_rtp[i] = AB_RING_EMPTY;
}

static uint32_t SlotOf(const ab_ring *ring, uint32_t packet_rtp)
{
    return ((packet_rtp - ring->base_rtp) / ring->frames_per_packet) % ring->slots;
}

int16_t *ab_ring_begin_write(ab_ring *ring, uint32_t rtp)
{
    uint32_t slot;
    int32_t ahead;

    if (!ring->has_base) {
        ring->base_rtp = rtp;
        ring->read_rtp = rtp;
        AB_COMPILER_BARRIER();
        ring->has_base = 1;
    }
    if ((rtp - ring->base_rtp) % ring->frames_per_packet != 0) { ring->refused++; return 0; }
    /* Signed distance from the reader, so RTP wraparound is harmless. A packet
       must not have started playing, and must fit without overwriting any
       packet still to be played. */
    ahead = (int32_t)(rtp - ring->read_rtp);
    if (ahead < 0 || (uint32_t)ahead + ring->frames_per_packet > (ring->slots - 1) * ring->frames_per_packet) {
        ring->refused++;
        return 0;
    }
    slot = SlotOf(ring, rtp);
    ring->slot_rtp[slot] = AB_RING_EMPTY;
    AB_COMPILER_BARRIER(); /* emptied before its samples change */
    return ring->pcm + (size_t)slot * ring->frames_per_packet * ring->channels;
}

void ab_ring_commit(ab_ring *ring, uint32_t rtp)
{
    AB_COMPILER_BARRIER(); /* samples written before the slot is published */
    ring->slot_rtp[SlotOf(ring, rtp)] = rtp;
}

uint32_t ab_ring_read(ab_ring *ring, uint32_t rtp, uint32_t frames, int16_t *out)
{
    uint32_t done = 0, real = 0;
    uint32_t ch = ring->channels;

    while (done < frames) {
        uint32_t t = rtp + done;
        uint32_t chunk = frames - done;
        if (ring->has_base) {
            uint32_t into = (t - ring->base_rtp) % ring->frames_per_packet;
            uint32_t packet_rtp = t - into;
            uint32_t slot = SlotOf(ring, packet_rtp);
            if (chunk > ring->frames_per_packet - into) chunk = ring->frames_per_packet - into;
            if (ring->slot_rtp[slot] == packet_rtp) {
                AB_COMPILER_BARRIER();
                memcpy(out + (size_t)done * ch,
                    ring->pcm + ((size_t)slot * ring->frames_per_packet + into) * ch,
                    (size_t)chunk * ch * sizeof(int16_t));
                real += chunk;
            } else {
                memset(out + (size_t)done * ch, 0, (size_t)chunk * ch * sizeof(int16_t));
            }
        } else {
            memset(out + (size_t)done * ch, 0, (size_t)chunk * ch * sizeof(int16_t));
        }
        done += chunk;
    }
    ring->read_rtp = rtp + frames;
    return real;
}
