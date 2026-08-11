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

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/dawn/common/Ref.h"
#include "src/dawn/wire/InlineSharedMemoryManager.h"

namespace dawn::wire {
namespace {

class InlineSharedMemoryManagerTest : public testing::Test {
  protected:
    void SetUp() override { mManager = CreateInlineSharedMemoryManager(); }

    std::shared_ptr<InlineSharedMemoryManager> mManager;
};

TEST_F(InlineSharedMemoryManagerTest, CreateBuffer_ReturnsNonNull) {
    Ref<SharedMemory> memory = mManager->CreateBuffer(1024);
    EXPECT_NE(memory.Get(), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, CreateBuffer_MultipleBuffersAreDistinct) {
    Ref<SharedMemory> memory1 = mManager->CreateBuffer(256);
    Ref<SharedMemory> memory2 = mManager->CreateBuffer(256);
    EXPECT_NE(memory1.Get(), nullptr);
    EXPECT_NE(memory2.Get(), nullptr);
    EXPECT_NE(memory1.Get(), memory2.Get());
}

TEST_F(InlineSharedMemoryManagerTest, GetSpan_ReturnsNonEmptySpanWithCorrectSize) {
    constexpr size_t kSize = 1024;
    Ref<SharedMemory> memory = mManager->CreateBuffer(kSize);
    std::span<std::byte> span = memory->GetSpan();
    EXPECT_FALSE(span.empty());
    EXPECT_EQ(span.size(), kSize);
    EXPECT_NE(span.data(), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, GetHandle_ReturnsNonNullHandle) {
    Ref<SharedMemory> memory = mManager->CreateBuffer(256);
    EXPECT_NE(memory->GetHandle(), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, PutOnWire_ReturnsUniqueIds) {
    Ref<SharedMemory> memory1 = mManager->CreateBuffer(256);
    Ref<SharedMemory> memory2 = mManager->CreateBuffer(256);
    SharedMemoryID id1 = mManager->PutOnWireAndGetID(memory1.Get());
    SharedMemoryID id2 = mManager->PutOnWireAndGetID(memory2.Get());
    EXPECT_NE(id1, id2);
    mManager->AcquireFromWire(id1);
    mManager->AcquireFromWire(id2);
}

TEST_F(InlineSharedMemoryManagerTest, AcquireFromWire_ReturnsSameMemory) {
    Ref<SharedMemory> memory = mManager->CreateBuffer(256);
    SharedMemory* raw = memory.Get();
    SharedMemoryID id = mManager->PutOnWireAndGetID(raw);
    Ref<SharedMemory> acquired = mManager->AcquireFromWire(id);
    EXPECT_EQ(acquired.Get(), raw);
}

TEST_F(InlineSharedMemoryManagerTest, AcquireFromWire_ReturnsNullForUnknownId) {
    EXPECT_EQ(mManager->AcquireFromWire(SharedMemoryID(0u)).Get(), nullptr);
    EXPECT_EQ(mManager->AcquireFromWire(SharedMemoryID(99999u)).Get(), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, AcquireFromWire_RemovesFromWire) {
    Ref<SharedMemory> memory = mManager->CreateBuffer(256);
    SharedMemoryID id = mManager->PutOnWireAndGetID(memory.Get());
    EXPECT_NE(mManager->AcquireFromWire(id).Get(), nullptr);
    // A second acquire finds nothing since the reference was already transferred off the wire.
    EXPECT_EQ(mManager->AcquireFromWire(id).Get(), nullptr);
}

TEST_F(InlineSharedMemoryManagerTest, PutOnWire_KeepsMemoryAliveAfterLocalRefDropped) {
    Ref<SharedMemory> memory = mManager->CreateBuffer(256);
    SharedMemory* raw = memory.Get();
    SharedMemoryID id = mManager->PutOnWireAndGetID(raw);

    // Drop the local reference; the wire still holds one so the memory stays alive.
    memory = nullptr;

    Ref<SharedMemory> acquired = mManager->AcquireFromWire(id);
    ASSERT_NE(acquired.Get(), nullptr);
    EXPECT_EQ(acquired.Get(), raw);
    EXPECT_FALSE(acquired->GetSpan().empty());
}

TEST_F(InlineSharedMemoryManagerTest, DataRoundtrip_WriteAndReadBack) {
    constexpr size_t kSize = 256;
    Ref<SharedMemory> memory = mManager->CreateBuffer(kSize);

    std::span<std::byte> span = memory->GetSpan();
    ASSERT_EQ(span.size(), kSize);

    // Write a known pattern.
    for (size_t i = 0; i < kSize; ++i) {
        span[i] = static_cast<std::byte>(i);
    }

    // Read it back through a fresh GetSpan call.
    std::span<std::byte> readSpan = memory->GetSpan();
    for (size_t i = 0; i < kSize; ++i) {
        EXPECT_EQ(readSpan[i], static_cast<std::byte>(i)) << " at index " << i;
    }
}

TEST_F(InlineSharedMemoryManagerTest, MultipleBuffers_DataIsIsolated) {
    constexpr size_t kSize = 128;
    Ref<SharedMemory> memory1 = mManager->CreateBuffer(kSize);
    Ref<SharedMemory> memory2 = mManager->CreateBuffer(kSize);

    std::span<std::byte> span1 = memory1->GetSpan();
    std::span<std::byte> span2 = memory2->GetSpan();

    std::fill(span1.begin(), span1.end(), std::byte{0xAA});
    std::fill(span2.begin(), span2.end(), std::byte{0xBB});

    // Verify each buffer contains only its own pattern.
    for (std::byte b : memory1->GetSpan()) {
        EXPECT_EQ(b, std::byte{0xAA});
    }
    for (std::byte b : memory2->GetSpan()) {
        EXPECT_EQ(b, std::byte{0xBB});
    }
}

}  // namespace
}  // namespace dawn::wire

#endif  // DAWN_PLATFORM_IS(WINDOWS)
