#pragma once

// The sim's tests build without exceptions, so doctest's REQUIRE is not there: check, and leave the test when it fails.
#include <doctest.h>

#define PROCGEN_REQUIRE(...)       \
    do {                           \
        const bool procgenOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(procgenOk, #__VA_ARGS__);                \
        if (!procgenOk) {          \
            return;                \
        }                          \
    } while (false)

#define PROCGEN_REQUIRE_MESSAGE(cond, ...)      \
    do {                                        \
        const bool procgenOk = static_cast<bool>(cond); \
        CHECK_MESSAGE(procgenOk, __VA_ARGS__);  \
        if (!procgenOk) {                       \
            return;                             \
        }                                       \
    } while (false)
