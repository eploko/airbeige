#ifndef AIRBEIGE_RESEND_H
#define AIRBEIGE_RESEND_H

#include <stdint.h>

/* Asking the sender again for audio packets that did not arrive, after
   shairport-sync 5.6.3 (player.c:1773-1866, rtp.c:1173-1250).

   The notifiers only record each sequence number they see, new or resent (a
   few plain stores, any context). The event loop scans the last AB_RESEND_WINDOW packets for
   holes and asks for each run of missing packets once it has been missing
   100 ms, again every 250 ms, at most three times; after a second it is too
   close to playing and is given up. */

#define AB_RESEND_WINDOW 256 /* packets: about 2 s of 352-frame packets */
#define AB_RESEND_FIRST_US 100000
#define AB_RESEND_REPEAT_US 250000
#define AB_RESEND_GIVE_UP_US 1000000
#define AB_RESEND_MAX_TRIES 3

typedef struct {
    /* Written by the notifier. */
    volatile uint32_t seen[AB_RESEND_WINDOW];  /* seq + 1, so 0 means never */
    volatile uint32_t highest;                 /* seq + 1 of the newest packet; 0 before any */
    volatile uint32_t first;                   /* seq + 1 of the first packet: nothing before it is missing */
    /* Task time only: per slot, the seq its state is about, then that state. */
    uint16_t state_seq[AB_RESEND_WINDOW];
    int64_t noticed_us[AB_RESEND_WINDOW];
    int64_t requested_us[AB_RESEND_WINDOW];
    uint8_t tries[AB_RESEND_WINDOW];
    uint32_t requests, packets_requested, given_up;
} ab_resend;

void ab_resend_init(ab_resend *r);

/* Any context: a packet with this sequence number arrived. */
void ab_resend_seen(ab_resend *r, uint16_t seq);

/* Task time: finds runs of missing packets due for a request and calls emit
   for each (first sequence number, count). Returns how many runs it emitted. */
int ab_resend_poll(ab_resend *r, int64_t now_us, void (*emit)(uint16_t first, uint16_t count, void *context),
    void *context);

/* The 8-byte request sent to the sender's control port: 80 D5 00 01, first, count. */
void ab_resend_request_packet(uint16_t first, uint16_t count, uint8_t out[8]);

#endif
