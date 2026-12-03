#ifndef AIRBEIGE_RING_H
#define AIRBEIGE_RING_H

#include <stdint.h>

/* The playback ring: decoded audio kept by RTP timestamp, one packet per slot.
   Written by the notifiers that receive audio (new packets on the audio
   port, resent ones on the control port) and read by
   the Sound Manager callback; none of them may allocate, so the storage is
   the caller's. The writer sets the read position only when the first
   packet sets the base, before publishing it; the reader owns it after.
   A reset (FLUSH) happens at task time, while the caller keeps both sides
   away from the ring.

   Packets sit on a grid: the first packet after a reset sets the base, and
   every packet's RTP timestamp is base + k * frames_per_packet. A slot holds
   the packet whose timestamp it records; a frame whose packet is missing,
   late or not yet arrived reads as silence. Integer-only; any context. */

#define AB_RING_EMPTY 0xFFFFFFFFu /* slot marker: holds no packet */

typedef struct {
    int16_t *pcm;            /* slots * frames_per_packet * channels samples */
    volatile uint32_t *slot_rtp;
    uint32_t slots;
    uint32_t frames_per_packet;
    uint32_t channels;
    volatile int has_base;
    volatile uint32_t base_rtp;
    volatile uint32_t read_rtp; /* the reader's position: older packets are refused */
    volatile uint32_t refused;  /* packets off the grid, too old or too far ahead */
} ab_ring;

/* storage needs slots * frames_per_packet * channels samples; slot_rtp needs
   slots entries. */
void ab_ring_init(ab_ring *ring, int16_t *storage, volatile uint32_t *slot_rtp,
    uint32_t slots, uint32_t frames_per_packet, uint32_t channels);

/* Forgets everything; the next packet sets a new grid (after FLUSH). */
void ab_ring_reset(ab_ring *ring);

/* Writer: the slot to decode the packet stamped rtp into, already marked
   empty, or NULL if the packet must be dropped. Then commit it. */
int16_t *ab_ring_begin_write(ab_ring *ring, uint32_t rtp);
void ab_ring_commit(ab_ring *ring, uint32_t rtp);

/* Reader: copies frames starting at rtp into out (interleaved), silence where
   packets are missing, and moves the read position to rtp + frames.
   Returns how many frames were real audio. */
uint32_t ab_ring_read(ab_ring *ring, uint32_t rtp, uint32_t frames, int16_t *out);

#endif
