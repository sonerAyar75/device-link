/**
 * @file test.h
 * @brief A tiny test harness (no dependencies): CHECK records failures and continues, RUN runs one test.
 */
#ifndef TEST_H
#define TEST_H

#include <stdio.h>
#include <string.h>

static int g_failures, g_checks, g_tests;
static const char *g_current;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        g_checks++;                                                                       \
        if (!(cond)) {                                                                    \
            g_failures++;                                                                 \
            printf("  FAIL %s:%d in %s: %s\n", __FILE__, __LINE__, g_current, #cond);     \
        }                                                                                 \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))
#define CHECK_MEM(a, b, n) CHECK(memcmp((a), (b), (n)) == 0)

#define RUN(fn)                                                                           \
    do {                                                                                  \
        const int before = g_failures;                                                    \
        g_current = #fn;                                                                  \
        g_tests++;                                                                        \
        fn();                                                                             \
        printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", #fn);                   \
    } while (0)

#define TEST_SUMMARY()                                                                    \
    (printf("\n%d tests, %d checks, %d failures\n", g_tests, g_checks, g_failures), g_failures ? 1 : 0)

#endif /* TEST_H */
