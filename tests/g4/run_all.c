/* Runs the host test programs, unchanged, on the G4. Each test file's main()
   is renamed at compile time (see CMakeLists.txt). Their reports go to stderr,
   which is redirected to the "out" file that LaunchAPPL sends back. */
#include <stdio.h>

int test_base64_main(void);
int test_crypto_main(void);
int test_rtsp_main(void);
int test_sdp_main(void);
int test_clock_main(void);
int test_timeline_main(void);
int test_volume_main(void);
int test_session_main(void);
int test_queue_main(void);
int test_alac_main(void);
int test_ring_main(void);
int test_resend_main(void);
int test_airport_key_main(void);

static int Run(const char *name, int (*test)(void))
{
    int failures;
    fprintf(stderr, "== %s\n", name);
    failures = test();
    fprintf(stderr, "== %s: %d failure%s\n", name, failures, failures == 1 ? "" : "s");
    return failures;
}

int main(void)
{
    int failures = 0;
    if (!freopen("out", "w", stderr)) return 1;
    failures += Run("test_base64", test_base64_main);
    failures += Run("test_crypto", test_crypto_main);
    failures += Run("test_rtsp", test_rtsp_main);
    failures += Run("test_sdp", test_sdp_main);
    failures += Run("test_clock", test_clock_main);
    failures += Run("test_timeline", test_timeline_main);
    failures += Run("test_volume", test_volume_main);
    failures += Run("test_session", test_session_main);
    failures += Run("test_queue", test_queue_main);
    failures += Run("test_alac", test_alac_main);
    failures += Run("test_ring", test_ring_main);
    failures += Run("test_resend", test_resend_main);
    failures += Run("test_airport_key", test_airport_key_main);
    fprintf(stderr, "== all: %d failure%s\n", failures, failures == 1 ? "" : "s");
    fclose(stderr);
    return 0;
}
