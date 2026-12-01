#include "timeline.h"

#include "clock.h"

static uint32_t Be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int ab_airplay_version(const char *user_agent, size_t len)
{
	static const char kPrefix[] = "AirPlay/";
	size_t i, n = sizeof(kPrefix) - 1;
	int version = 0;

	if (len <= n) return 0;
	for (i = 0; i < n; i++)
		if (user_agent[i] != kPrefix[i]) return 0;
	for (i = n; i < len && user_agent[i] >= '0' && user_agent[i] <= '9' && version < 100000; i++)
		version = version * 10 + (user_agent[i] - '0');
	return version;
}

int ab_timeline_apply_sync(ab_timeline *tl, const uint8_t *packet, size_t len,
	uint32_t min_latency, uint32_t max_latency, int airplay_version)
{
	uint16_t flags;
	uint32_t rtp_less_latency, rtp_now, latency;
	uint64_t ntp;

	if (len < 20 || packet[1] != 0xD4) return 0;
	flags = (uint16_t)((packet[2] << 8) | packet[3]);
	rtp_less_latency = Be32(packet + 4);
	ntp = ((uint64_t)Be32(packet + 8) << 32) | Be32(packet + 12);
	rtp_now = Be32(packet + 16);

	latency = rtp_now - rtp_less_latency;
	if (flags == 7 || (airplay_version > 0 && (airplay_version <= 353 || airplay_version >= 371)))
		latency += AB_FIXED_LATENCY_OFFSET;
	if (max_latency && latency > max_latency) latency = max_latency;
	if (min_latency && latency < min_latency) latency = min_latency;
	if (latency <= AB_TIMELINE_MAX_LATENCY) tl->latency = latency;
	if (tl->latency == 0) return 0; /* no usable latency yet */

	/* The frame stamped rtp_now is at the sender's speaker now (the NTP time);
	   ours must play it `latency` frames later. Equivalently, the frame stamped
	   rtp_now - latency is due at that NTP time. */
	tl->anchor_rtp = rtp_now - tl->latency;
	tl->anchor_remote_us = ab_ntp_to_us(ntp);
	tl->valid = 1;
	return 1;
}

int64_t ab_timeline_deadline_remote_us(const ab_timeline *tl, uint32_t rtp)
{
	int32_t frames = (int32_t)(rtp - tl->anchor_rtp);
	return tl->anchor_remote_us + (int64_t)frames * 1000000 / AB_SAMPLE_RATE;
}
