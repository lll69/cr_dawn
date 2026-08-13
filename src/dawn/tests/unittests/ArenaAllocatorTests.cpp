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

#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/dawn/common/ArenaAllocator.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/common/MemoryBlockAllocator.h"

namespace dawn {
namespace {

struct SmallStruct {
    uint32_t a;
    uint32_t b;
};

struct alignas(64) Aligned64Struct {
    uint64_t data[8];
};

struct NonTrivialConstructor {
    int x;
    std::string name;
    NonTrivialConstructor(int xVal, std::string nameVal) : x(xVal), name(std::move(nameVal)) {}
};

// Verify basic typed allocation and that object field values are correctly initialized and read
// back.
TEST(ArenaAllocatorTest, BasicAllocation) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);

    int* pInt = arena.New<int>(42);
    ASSERT_NE(pInt, nullptr);
    EXPECT_EQ(*pInt, 42);

    SmallStruct* pSmall = arena.New<SmallStruct>(10u, 20u);
    ASSERT_NE(pSmall, nullptr);
    EXPECT_EQ(pSmall->a, 10u);
    EXPECT_EQ(pSmall->b, 20u);
}

// Verify that allocations of various alignments (1, 4, 8, 64 bytes) satisfy alignment requirements.
TEST(ArenaAllocatorTest, Alignment) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);

    // Allocate varied alignments
    uint8_t* p1 = arena.New<uint8_t>(uint8_t{1});
    EXPECT_TRUE(IsPtrAligned(p1, alignof(uint8_t)));

    uint32_t* p4 = arena.New<uint32_t>(4u);
    EXPECT_TRUE(IsPtrAligned(p4, alignof(uint32_t)));

    uint64_t* p8 = arena.New<uint64_t>(8ull);
    EXPECT_TRUE(IsPtrAligned(p8, alignof(uint64_t)));

    Aligned64Struct* p64 = arena.New<Aligned64Struct>();
    EXPECT_TRUE(IsPtrAligned(p64, 64));

    // Allocate again to check alignment after 64-byte alignment
    uint32_t* p4_after = arena.New<uint32_t>(100u);
    EXPECT_TRUE(IsPtrAligned(p4_after, alignof(uint32_t)));

    Aligned64Struct* p64_second = arena.New<Aligned64Struct>();
    EXPECT_TRUE(IsPtrAligned(p64_second, 64));
}

// Verify that allocating across multiple blocks preserves data across block boundaries without
// corruption.
TEST(ArenaAllocatorTest, BlockRollover) {
    MemoryBlockAllocator pool(1024);  // Small block size to force rollover quickly
    ArenaAllocator arena(&pool);

    constexpr size_t kNumAllocations = 50;
    std::vector<Aligned64Struct*> ptrs;
    ptrs.reserve(kNumAllocations);

    for (size_t i = 0; i < kNumAllocations; ++i) {
        Aligned64Struct* ptr = arena.New<Aligned64Struct>();
        ASSERT_NE(ptr, nullptr);
        EXPECT_TRUE(IsPtrAligned(ptr, 64));
        ptr->data[0] = i;
        ptrs.push_back(ptr);
    }

    for (size_t i = 0; i < kNumAllocations; ++i) {
        EXPECT_EQ(ptrs[i]->data[0], i);
    }
}

// Verify that allocations larger than the standard block size succeed and are correctly accessible.
TEST(ArenaAllocatorTest, OversizedAllocation) {
    MemoryBlockAllocator pool(1024);
    ArenaAllocator arena(&pool);

    struct BigStruct {
        uint8_t data[4096];
    };

    BigStruct* big = arena.New<BigStruct>();
    ASSERT_NE(big, nullptr);
    big->data[0] = 123;
    big->data[4095] = 234;
    EXPECT_EQ(big->data[0], 123);
    EXPECT_EQ(big->data[4095], 234);
}

// Verify that all standard-sized blocks are returned to MemoryBlockAllocator's pool on arena
// destruction.
TEST(ArenaAllocatorTest, BlockRecyclingOnDestruction) {
    MemoryBlockAllocator pool(1024);
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);

    {
        ArenaAllocator arena(&pool);
        for (int i = 0; i < 20; ++i) {
            arena.New<Aligned64Struct>();
        }
        EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
    }

    EXPECT_GT(pool.GetRecycledBlockCountForTesting(), 0u);
}

// Verify that move construction transfers active blocks and capacity, allowing further allocations.
TEST(ArenaAllocatorTest, MoveConstructor) {
    MemoryBlockAllocator pool(1024);
    ArenaAllocator arena1(&pool);

    int* val1 = arena1.New<int>(100);
    EXPECT_EQ(*val1, 100);

    ArenaAllocator arena2(std::move(arena1));
    EXPECT_EQ(*val1, 100);

    int* val2 = arena2.New<int>(200);
    EXPECT_EQ(*val2, 200);
}

// Verify that move assignment transfers ownership properly and recycles all blocks on destruction.
TEST(ArenaAllocatorTest, MoveAssignment) {
    MemoryBlockAllocator pool(1024);
    {
        ArenaAllocator arena1(&pool);
        arena1.New<int>(100);

        ArenaAllocator arena2(&pool);
        arena2.New<int>(200);

        arena2 = std::move(arena1);

        int* val3 = arena2.New<int>(300);
        EXPECT_EQ(*val3, 300);
    }
    EXPECT_GT(pool.GetRecycledBlockCountForTesting(), 0u);
}

// Verify that constructor arguments are properly forwarded to New<T>.
TEST(ArenaAllocatorTest, NewArgumentForwarding) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);

    NonTrivialConstructor* obj = arena.New<NonTrivialConstructor>(77, "test_string");
    ASSERT_NE(obj, nullptr);
    EXPECT_EQ(obj->x, 77);
    EXPECT_EQ(obj->name, "test_string");
}

}  // anonymous namespace
}  // namespace dawn
