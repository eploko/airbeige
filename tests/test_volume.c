#include "volume.h"
#include "check.h"

static ab_span Span(const char *text)
{
    ab_span s = { text, strlen(text) };
    return s;
}

/* The exact body macOS 27 sent in the captured session. */
static void parses_the_macos_volume_body(void)
{
    int32_t cdb = 0;
    CHECK_EQ_INT(ab_volume_parse(Span("volume: -20.000000\r\n"), &cdb), 1);
    CHECK_EQ_INT(cdb, -2000);
}

/* Fractions and other parameters in the same body must not confuse it. */
static void parses_fractions_and_finds_volume_among_other_lines(void)
{
    int32_t cdb = 0;
    CHECK_EQ_INT(ab_volume_parse(Span("progress: 1/2/3\r\nvolume: -11.256250\r\n"), &cdb), 1);
    CHECK_EQ_INT(cdb, -1125);
    CHECK_EQ_INT(ab_volume_parse(Span("volume: 0.000000"), &cdb), 1);
    CHECK_EQ_INT(cdb, 0);
    CHECK_EQ_INT(ab_volume_parse(Span("volume: -144.000000\n"), &cdb), 1);
    CHECK_EQ_INT(cdb, -14400);
}

/* A body without a usable volume must not change the G4's volume. */
static void rejects_bodies_without_a_volume(void)
{
    int32_t cdb = 7;
    CHECK_EQ_INT(ab_volume_parse(Span("progress: 1/2/3\r\n"), &cdb), 0);
    CHECK_EQ_INT(ab_volume_parse(Span("volume: loud\r\n"), &cdb), 0);
    CHECK_EQ_INT(cdb, 7);
}

/* The agreed mapping: 0 dB is the G4's full volume, and the level falls as
   amplitude does, 20 dB per factor of ten. */
static void maps_decibels_to_sound_manager_levels(void)
{
    CHECK_EQ_INT(ab_volume_level(0), 0x0100);
    CHECK_EQ_INT(ab_volume_level(-600), 128);   /* -6 dB is about half amplitude */
    CHECK_EQ_INT(ab_volume_level(-1000), 81);
    CHECK_EQ_INT(ab_volume_level(-2000), 26);
    CHECK_EQ_INT(ab_volume_level(-3000), 8);
}

/* Mute silences; anything else always leaves some sound, and values outside
   AirPlay's range are clamped to it rather than taken literally. */
static void mutes_and_clamps(void)
{
    CHECK_EQ_INT(ab_volume_level(-14400), 0);
    CHECK_EQ_INT(ab_volume_level(-20000), 0);
    CHECK_EQ_INT(ab_volume_level(-5000), 8);
    CHECK_EQ_INT(ab_volume_level(-14399), 8);
    CHECK_EQ_INT(ab_volume_level(500), 0x0100);
}

int main(void)
{
    RUN(parses_the_macos_volume_body);
    RUN(parses_fractions_and_finds_volume_among_other_lines);
    RUN(rejects_bodies_without_a_volume);
    RUN(maps_decibels_to_sound_manager_levels);
    RUN(mutes_and_clamps);
    return check_failures;
}
