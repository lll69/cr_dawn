// Copyright 2026 The Dawn & Tint Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this
//    list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its
//    contributors may be used to endorse or promote products derived from
//    this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef SRC_UTILS_TEST_H_
#define SRC_UTILS_TEST_H_

#include <gtest/gtest.h>  // IWYU pragma: export

#include "src/utils/log.h"

#ifdef GTEST_HAS_DEATH_TEST
// If death tests are supported, defer to *_DEBUG_DEATH.
#define DAWN_EXPECT_DEBUG_DEATH_IF_SUPPORTED(statement, matcher) \
    EXPECT_DEBUG_DEATH(statement, matcher)
#define DAWN_ASSERT_DEBUG_DEATH_IF_SUPPORTED(statement, matcher) \
    ASSERT_DEBUG_DEATH(statement, matcher)
#else
// Otherwise, defer to *_DEATH_IF_SUPPORTED, to print the warning that we couldn't do the test.
#define DAWN_EXPECT_DEBUG_DEATH_IF_SUPPORTED(statement, matcher) \
    EXPECT_DEATH_IF_SUPPORTED(statement, matcher)
#define DAWN_ASSERT_DEBUG_DEATH_IF_SUPPORTED(statement, matcher) \
    ASSERT_DEATH_IF_SUPPORTED(statement, matcher)
#endif

// Detect whether the undefined behaviour sanitizer is enabled.
// This should only be used to skip tests that exercise undefined
// behaviour.
#if defined(__has_feature)
#if __has_feature(undefined_behavior_sanitizer)
#define DAWN_UBSAN_IS_ACTIVE 1
#else
#define DAWN_UBSAN_IS_ACTIVE 0
#endif
#elif defined(__SANITIZE_UNDEFINED__)
#define DAWN_UBSAN_IS_ACTIVE 1
#else
#define DAWN_UBSAN_IS_ACTIVE 0
#endif

#if defined(NDEBUG)
#define DAWN_NDEBUG 1
#else
#define DAWN_NDEBUG 0
#endif

// Skips the test if the current build:
// - is not a debug build, and
// - has an undefined behavior sanitizer.
//
// Only use this when this same test later has a
// DAWN_EXPECT_DEBUG_DEATH_IF_SUPPORTED, so that in a debug build,
// the death check is triggered.
#define DAWN_SKIP_TEST_ON_NDEBUG_BECAUSE_IT_EXERCISES_UB(reason)                 \
    do {                                                                         \
        if (DAWN_UBSAN_IS_ACTIVE && DAWN_NDEBUG) {                               \
            InfoLog() << "Test: non-debug build with usan tests UB: " << reason; \
            GTEST_SKIP();                                                        \
        }                                                                        \
    } while (0)

#endif  // SRC_UTILS_TEST_H_
