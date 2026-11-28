/* Tiny assertion helpers for the host-side unit tests. */
#pragma once

#include <math.h>
#include <stdio.h>
#include <string.h>

extern int g_checks;
extern int g_failures;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        g_checks++;                                                                    \
        if (!(cond)) {                                                                 \
            g_failures++;                                                              \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
        }                                                                              \
    } while (0)

#define CHECK_EQ(actual, expected)                                                     \
    do {                                                                               \
        long long a_ = (long long)(actual), e_ = (long long)(expected);                \
        g_checks++;                                                                    \
        if (a_ != e_) {                                                                \
            g_failures++;                                                              \
            printf("  FAIL %s:%d: %s = %lld, expected %lld\n", __FILE__, __LINE__,     \
                   #actual, a_, e_);                                                   \
        }                                                                              \
    } while (0)

#define CHECK_NEAR(actual, expected, tol)                                              \
    do {                                                                               \
        double a_ = (double)(actual), e_ = (double)(expected);                         \
        g_checks++;                                                                    \
        if (fabs(a_ - e_) > (tol)) {                                                   \
            g_failures++;                                                              \
            printf("  FAIL %s:%d: %s = %g, expected %g\n", __FILE__, __LINE__,         \
                   #actual, a_, e_);                                                   \
        }                                                                              \
    } while (0)

#define CHECK_BYTES(actual, expected, len)                                             \
    do {                                                                               \
        g_checks++;                                                                    \
        if (memcmp((actual), (expected), (len)) != 0) {                                \
            g_failures++;                                                              \
            printf("  FAIL %s:%d: bytes differ: %s\n", __FILE__, __LINE__, #actual);   \
        }                                                                              \
    } while (0)
