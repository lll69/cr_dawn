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

#include "src/utils/platform.h"

// SharedMemoryManagerImpl_Win is only available on Windows.
#if DAWN_PLATFORM_IS(WINDOWS)

#include <cstdint>
#include <memory>
#include <numeric>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/dawn/wire/InlineSharedMemoryManager.h"

namespace dawn::wire {
namespace {

class InlineSharedMemoryManagerTest : public testing::Test {
  protected:
    void SetUp() override { mManager = CreateInlineSharedMemoryManager(); }

    std::shared_ptr<InlineSharedMemoryManager> mManager;
};

TEST_F(InlineSharedMemoryManagerTest, CreateBuffer_ReturnsNonZeroId) {
    uint64_t id = mManager->CreateBuffer(1024);
    EXPECT_NE(id, 0u);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, CreateBuffer_MultipleBuffersHaveUniqueIds) {
    uint64_t id1 = mManager->CreateBuffer(256);
    uint64_t id2 = mManager->CreateBuffer(256);
    EXPECT_NE(id1, 0u);
    EXPECT_NE(id2, 0u);
    EXPECT_NE(id1, id2);
    mManager->ReleaseBuffer(id1);
    mManager->ReleaseBuffer(id2);
}

TEST_F(InlineSharedMemoryManagerTest, HasBuffer_TrueAfterCreate) {
    uint64_t id = mManager->CreateBuffer(512);
    EXPECT_TRUE(mManager->HasBuffer(id));
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, HasBuffer_FalseForUnknownId) {
    EXPECT_FALSE(mManager->HasBuffer(0));
    EXPECT_FALSE(mManager->HasBuffer(999999));
}

TEST_F(InlineSharedMemoryManagerTest, HasBuffer_FalseAfterRelease) {
    uint64_t id = mManager->CreateBuffer(512);
    mManager->ReleaseBuffer(id);
    EXPECT_FALSE(mManager->HasBuffer(id));
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferPointer_ReturnsNonEmptySpanWithCorrectSize) {
    constexpr size_t kSize = 1024;
    uint64_t id = mManager->CreateBuffer(kSize);
    std::span<uint8_t> span = mManager->GetBufferPointer(id);
    EXPECT_FALSE(span.empty());
    EXPECT_EQ(span.size(), kSize);
    EXPECT_NE(span.data(), nullptr);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferPointer_ReturnsEmptySpanForUnknownId) {
    std::span<uint8_t> span = mManager->GetBufferPointer(0);
    EXPECT_TRUE(span.empty());
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferPointer_ReturnsEmptySpanAfterRelease) {
    uint64_t id = mManager->CreateBuffer(512);
    mManager->ReleaseBuffer(id);
    EXPECT_TRUE(mManager->GetBufferPointer(id).empty());
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferSize_ReturnsRequestedSize) {
    constexpr size_t kSize = 4096;
    uint64_t id = mManager->CreateBuffer(kSize);
    EXPECT_EQ(mManager->GetBufferSize(id), kSize);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferSize_ReturnsZeroForUnknownId) {
    EXPECT_EQ(mManager->GetBufferSize(0), 0u);
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferHandle_ReturnsNonNullHandle) {
    uint64_t id = mManager->CreateBuffer(256);
    EXPECT_NE(mManager->GetBufferHandle(id), nullptr);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferHandle_ReturnsNullForUnknownId) {
    EXPECT_EQ(mManager->GetBufferHandle(0), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, InitialRefCountIsOne) {
    uint64_t id = mManager->CreateBuffer(256);
    EXPECT_EQ(mManager->GetBufferRef(id), 1u);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, AddBufferRef_IncrementsRefCount) {
    uint64_t id = mManager->CreateBuffer(256);
    mManager->AddBufferRef(id);
    EXPECT_EQ(mManager->GetBufferRef(id), 2u);
    mManager->ReleaseBuffer(id);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, ReleaseBuffer_DecrementsRefCount) {
    uint64_t id = mManager->CreateBuffer(256);
    mManager->AddBufferRef(id);
    mManager->ReleaseBuffer(id);
    EXPECT_EQ(mManager->GetBufferRef(id), 1u);
    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, ReleaseBuffer_DestroysWhenRefCountReachesZero) {
    uint64_t id = mManager->CreateBuffer(256);
    mManager->ReleaseBuffer(id);
    EXPECT_FALSE(mManager->HasBuffer(id));
}

TEST_F(InlineSharedMemoryManagerTest, ReleaseBuffer_KeepsAliveWhileRefsRemain) {
    uint64_t id = mManager->CreateBuffer(256);
    mManager->AddBufferRef(id);   // refCount = 2
    mManager->ReleaseBuffer(id);  // refCount = 1
    EXPECT_TRUE(mManager->HasBuffer(id));
    mManager->ReleaseBuffer(id);  // refCount = 0, destroyed
    EXPECT_FALSE(mManager->HasBuffer(id));
}

TEST_F(InlineSharedMemoryManagerTest, DataRoundtrip_WriteAndReadBack) {
    constexpr size_t kSize = 256;
    uint64_t id = mManager->CreateBuffer(kSize);

    std::span<uint8_t> span = mManager->GetBufferPointer(id);
    ASSERT_EQ(span.size(), kSize);

    // Write a known pattern.
    std::iota(span.begin(), span.end(), uint8_t{0});

    // Read it back through a fresh GetBufferPointer call.
    std::span<uint8_t> readSpan = mManager->GetBufferPointer(id);
    for (size_t i = 0; i < kSize; ++i) {
        EXPECT_EQ(readSpan[i], static_cast<uint8_t>(i)) << " at index " << i;
    }

    mManager->ReleaseBuffer(id);
}

TEST_F(InlineSharedMemoryManagerTest, MultipleBuffers_DataIsIsolated) {
    constexpr size_t kSize = 128;
    uint64_t id1 = mManager->CreateBuffer(kSize);
    uint64_t id2 = mManager->CreateBuffer(kSize);

    std::span<uint8_t> span1 = mManager->GetBufferPointer(id1);
    std::span<uint8_t> span2 = mManager->GetBufferPointer(id2);

    std::fill(span1.begin(), span1.end(), uint8_t{0xAA});
    std::fill(span2.begin(), span2.end(), uint8_t{0xBB});

    // Verify each buffer contains only its own pattern.
    for (uint8_t b : mManager->GetBufferPointer(id1)) {
        EXPECT_EQ(b, uint8_t{0xAA});
    }
    for (uint8_t b : mManager->GetBufferPointer(id2)) {
        EXPECT_EQ(b, uint8_t{0xBB});
    }

    mManager->ReleaseBuffer(id1);
    mManager->ReleaseBuffer(id2);
}

TEST_F(InlineSharedMemoryManagerTest, AddBufferRef_NoOpForUnknownId) {
    // Should not crash.
    mManager->AddBufferRef(0);
    mManager->AddBufferRef(999999);
}

TEST_F(InlineSharedMemoryManagerTest, ReleaseBuffer_NoOpForUnknownId) {
    // Should not crash.
    mManager->ReleaseBuffer(0);
    mManager->ReleaseBuffer(999999);
}

TEST_F(InlineSharedMemoryManagerTest, GetBufferRef_ReturnsZeroForUnknownId) {
    EXPECT_EQ(mManager->GetBufferRef(0), 0u);
}

}  // namespace
}  // namespace dawn::wire

#endif  // DAWN_PLATFORM_IS(WINDOWS)
