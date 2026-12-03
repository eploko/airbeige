#ifndef AIRBEIGE_CHECK_H
#define AIRBEIGE_CHECK_H

/* Minimal test harness: each test file is its own executable run by CTest.
   A failing CHECK prints the file, line and expression; main() returns the
   failure count so CTest reports the file as failed. */

#include <stdio.h>
#include <string.h>

static int check_failures = 0;

#define CHECK(expr) \
    do { \
        if (!(expr)) { \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #expr); \
            check_failures++; \
        } \
    } while (0)

#define CHECK_EQ_INT(actual, expected) \
    do { \
        long long check_a = (long long)(actual), check_e = (long long)(expected); \
        if (check_a != check_e) { \
            fprintf(stderr, "%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #actual, check_a, check_e); \
            check_failures++; \
        } \
    } while (0)

#define CHECK_EQ_STR(actual, expected) \
    do { \
        const char *check_a = (actual), *check_e = (expected); \
        if (strcmp(check_a, check_e) != 0) { \
            fprintf(stderr, "%s:%d: %s is \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #actual, check_a, check_e); \
            check_failures++; \
        } \
    } while (0)

#define CHECK_EQ_MEM(actual, expected, len) \
    do { \
        if (memcmp((actual), (expected), (len)) != 0) { \
            fprintf(stderr, "%s:%d: %s differs from %s\n", __FILE__, __LINE__, #actual, #expected); \
            check_failures++; \
        } \
    } while (0)

#define RUN(test) \
    do { \
        int check_before = check_failures; \
        test(); \
        fprintf(stderr, "%s %s\n", check_failures == check_before ? "ok  " : "FAIL", #test); \
    } while (0)

#endif
