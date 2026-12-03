#include "resend.h"

#include <string.h>

void ab_resend_init(ab_resend *r)
{
    memset(r, 0, sizeof(*r));
}

void ab_resend_seen(ab_resend *r, uint16_t seq)
{
    r->seen[seq % AB_RESEND_WINDOW] = (uint32_t)seq + 1;
    if (r->first == 0) r->first = (uint32_t)seq + 1;
    if (r->highest == 0 || (int16_t)(seq - (uint16_t)(r->highest - 1)) > 0) r->highest = (uint32_t)seq + 1;
}

/* Task time: is this sequence number missing, and should it be asked for now? */
static int Due(ab_resend *r, uint16_t seq, int64_t now)
{
    unsigned slot = seq % AB_RESEND_WINDOW;
    if (r->seen[slot] == (uint32_t)seq + 1) return 0;
    if (r->state_seq[slot] != seq || r->noticed_us[slot] == 0) {
        /* First time this seq is found missing (the slot's state was for another). */
        r->state_seq[slot] = seq;
        r->noticed_us[slot] = now;
        r->requested_us[slot] = 0;
        r->tries[slot] = 0;
        return 0;
    }
    if (r->tries[slot] == 0xFF) return 0; /* already given up */
    if (now - r->noticed_us[slot] > AB_RESEND_GIVE_UP_US || r->tries[slot] >= AB_RESEND_MAX_TRIES) {
        r->given_up++;
        r->tries[slot] = 0xFF;
        return 0;
    }
    if (now - r->noticed_us[slot] < AB_RESEND_FIRST_US) return 0;
    if (r->requested_us[slot] && now - r->requested_us[slot] < AB_RESEND_REPEAT_US) return 0;
    return 1;
}

int ab_resend_poll(ab_resend *r, int64_t now_us, void (*emit)(uint16_t first, uint16_t count, void *context),
    void *context)
{
    uint16_t newest, seq;
    unsigned i;
    int runs = 0, run_open = 0;
    uint16_t run_first = 0, run_count = 0;

    if (r->highest == 0) return 0;
    newest = (uint16_t)(r->highest - 1);
    /* Oldest first, ending just before the newest packet. */
    for (i = AB_RESEND_WINDOW - 1; i >= 1; i--) {
        seq = (uint16_t)(newest - i);
        if ((int16_t)(seq - (uint16_t)(r->first - 1)) < 0) continue; /* before the stream began */
        if (Due(r, seq, now_us)) {
            unsigned slot = seq % AB_RESEND_WINDOW;
            r->requested_us[slot] = now_us;
            r->tries[slot]++;
            r->packets_requested++;
            if (run_open && (uint16_t)(run_first + run_count) == seq) {
                run_count++;
                continue;
            }
            if (run_open) { emit(run_first, run_count, context); runs++; }
            run_open = 1;
            run_first = seq;
            run_count = 1;
        } else if (run_open) {
            emit(run_first, run_count, context);
            runs++;
            run_open = 0;
        }
    }
    if (run_open) { emit(run_first, run_count, context); runs++; }
    r->requests += (uint32_t)runs;
    return runs;
}

void ab_resend_request_packet(uint16_t first, uint16_t count, uint8_t out[8])
{
    out[0] = 0x80;
    out[1] = 0xD5;
    out[2] = 0x00;
    out[3] = 0x01;
    out[4] = (uint8_t)(first >> 8);
    out[5] = (uint8_t)first;
    out[6] = (uint8_t)(count >> 8);
    out[7] = (uint8_t)count;
}
