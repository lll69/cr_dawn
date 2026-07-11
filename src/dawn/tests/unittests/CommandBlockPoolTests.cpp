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

#include <utility>

#include "gtest/gtest.h"
#include "src/dawn/native/CommandAllocator.h"

namespace dawn::native {

TEST(CommandBlockPool, AllocateDeallocateReusesBlock) {
    CommandBlockPool pool;

    BlockDef block = pool.Allocate(CommandBlockPool::kMinBlockSize);
    std::byte* originalPtr = block.data();

    CommandBlocks blocks;
    blocks.push_back(std::move(block));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 1u);

    BlockDef reused = pool.Allocate(CommandBlockPool::kMinBlockSize);
    EXPECT_EQ(reused.data(), originalPtr);
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
}

TEST(CommandBlockPool, AllocateDoesNotBorrowFromLargerBucket) {
    CommandBlockPool pool;
    const size_t largerSize = CommandBlockPool::kMinBlockSize * 2;

    CommandBlocks blocks;
    blocks.push_back(pool.Allocate(largerSize));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));

    // The min-size bucket is empty; Allocate should get a fresh min-size block instead of
    // borrowing the pooled larger one, which should remain untouched.
    BlockDef block = pool.Allocate(CommandBlockPool::kMinBlockSize);
    EXPECT_EQ(block.size(), CommandBlockPool::kMinBlockSize);
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(largerSize), 1u);
}

TEST(CommandBlockPool, DeallocatePlacesBlockInMatchingBucket) {
    CommandBlockPool pool;
    const size_t largerSize = CommandBlockPool::kMinBlockSize * 2;

    CommandBlocks blocks;
    blocks.push_back(pool.Allocate(largerSize));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));

    // The block went into the bucket matching its own size, not the smallest bucket: a request
    // for kMinBlockSize should not be able to reuse it.
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(CommandBlockPool::kMinBlockSize), 0u);
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(largerSize), 1u);
}

TEST(CommandBlockPool, TickEvictsColdBlocks) {
    CommandBlockPool pool;
    pool.SetKeepWindowForTesting(2);

    CommandBlocks blocks;
    blocks.push_back(pool.Allocate(CommandBlockPool::kMinBlockSize));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));

    pool.Tick(ExecutionSerial(2u));
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 1u);

    pool.Tick(ExecutionSerial(4u));
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
}

TEST(CommandBlockPool, ClearDropsEverythingRegardlessOfSerial) {
    CommandBlockPool pool;

    CommandBlocks blocks;
    blocks.push_back(pool.Allocate(CommandBlockPool::kMinBlockSize));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));

    pool.Clear();
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
}

TEST(CommandBlockPool, OversizedBypassesPool) {
    CommandBlockPool pool;
    BlockDef block = pool.Allocate(CommandBlockPool::kMaxBlockSize + 1);
    EXPECT_EQ(block.size(), CommandBlockPool::kMaxBlockSize + 1);

    CommandBlocks blocks;
    blocks.push_back(std::move(block));
    pool.Deallocate(std::move(blocks), ExecutionSerial(1u));
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
}

}  // namespace dawn::native
