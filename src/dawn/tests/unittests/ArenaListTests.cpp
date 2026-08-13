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

#include <map>
#include <utility>

#include "gtest/gtest.h"
#include "src/dawn/common/ArenaAllocator.h"
#include "src/dawn/common/ArenaList.h"
#include "src/dawn/common/MemoryBlockAllocator.h"

namespace dawn {
namespace {

// Verify that an empty ArenaList has matching begin and end iterators.
TEST(ArenaListTest, EmptyList) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);
    ArenaList<int> list(&arena);

    EXPECT_EQ(list.begin(), list.end());
    EXPECT_EQ(list.cbegin(), list.cend());
}

// Verify inserting elements within a single chunk and that all values exist exactly once.
TEST(ArenaListTest, InsertSingleChunk) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);
    ArenaList<int, 4> list(&arena);

    list.Insert(1);
    list.Insert(2);
    list.Insert(3);

    std::map<int, int> countMap;
    for (int value : list) {
        countMap[value]++;
    }

    EXPECT_EQ(countMap.size(), 3u);
    EXPECT_EQ(countMap[1], 1);
    EXPECT_EQ(countMap[2], 1);
    EXPECT_EQ(countMap[3], 1);
}

// Verify inserting elements spanning multiple chunks and that all values exist exactly once.
TEST(ArenaListTest, InsertMultiChunk) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);
    ArenaList<int, 4> list(&arena);

    for (int i = 0; i < 50; ++i) {
        list.Insert(i);
    }

    std::map<int, int> countMap;
    for (int value : list) {
        countMap[value]++;
    }

    EXPECT_EQ(countMap.size(), 50u);
    for (int i = 0; i < 50; ++i) {
        EXPECT_EQ(countMap[i], 1);
    }
}

// Verify move construction correctly transfers elements and empties the source list.
TEST(ArenaListTest, MoveSemantics) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);
    ArenaList<int, 4> list(&arena);

    list.Insert(10);
    list.Insert(20);

    ArenaList<int, 4> movedList = std::move(list);
    EXPECT_EQ(list.begin(), list.end());

    std::map<int, int> countMap;
    for (int value : movedList) {
        countMap[value]++;
    }
    EXPECT_EQ(countMap.size(), 2u);
    EXPECT_EQ(countMap[10], 1);
    EXPECT_EQ(countMap[20], 1);
}

// A test struct without a default constructor.
struct NonDefaultConstructible {
    NonDefaultConstructible() = delete;
    explicit NonDefaultConstructible(int v) : val(v) {}
    int val;
};

// Verify that types without a default constructor can be inserted and iterated.
TEST(ArenaListTest, NonDefaultConstructible) {
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);
    ArenaList<NonDefaultConstructible, 4> list(&arena);

    for (int i = 0; i < 20; ++i) {
        list.Insert(i * 2);
    }

    std::map<int, int> countMap;
    for (const auto& item : list) {
        countMap[item.val]++;
    }

    EXPECT_EQ(countMap.size(), 20u);
    for (int i = 0; i < 20; ++i) {
        EXPECT_EQ(countMap[i * 2], 1);
    }
}

// A test struct with a custom non-trivial destructor that records destruction events.
struct CustomDestructor {
    raw_ptr<int> dtorCount = nullptr;
    int val = 0;
    CustomDestructor(int* counter, int v) : dtorCount(counter), val(v) {}
    ~CustomDestructor() {
        if (dtorCount) {
            (*dtorCount)++;
        }
    }
};

// Verify that non-trivially destructible elements have their destructors called on list
// destruction.
TEST(ArenaListTest, NonTriviallyDestructible) {
    int dtorCount = 0;
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);

    {
        ArenaList<CustomDestructor, 4> list(&arena);
        for (int i = 0; i < 10; ++i) {
            list.Insert(&dtorCount, i);
        }
        EXPECT_EQ(dtorCount, 0);
    }
    EXPECT_EQ(dtorCount, 10);
}

// Verify that move assignment destroys old target elements before acquiring new state.
TEST(ArenaListTest, MoveAssignmentDestructsTargetElements) {
    int dtorCount = 0;
    MemoryBlockAllocator pool;
    ArenaAllocator arena(&pool);

    ArenaList<CustomDestructor, 4> list1(&arena);
    for (int i = 0; i < 5; ++i) {
        list1.Insert(&dtorCount, i);
    }

    ArenaList<CustomDestructor, 4> list2(&arena);
    for (int i = 0; i < 3; ++i) {
        list2.Insert(&dtorCount, i + 10);
    }

    EXPECT_EQ(dtorCount, 0);
    list1 = std::move(list2);
    EXPECT_EQ(dtorCount, 5);
}

// Verify that blocks allocated for ArenaList chunks are returned to MemoryBlockAllocator on arena
// destruction.
TEST(ArenaListTest, MemoryBlockRecycling) {
    MemoryBlockAllocator pool;
    EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);

    {
        ArenaAllocator arena(&pool);
        ArenaList<int, 4> list(&arena);
        for (int i = 0; i < 1000; ++i) {
            list.Insert(i);
        }
        EXPECT_EQ(pool.GetRecycledBlockCountForTesting(), 0u);
    }
    EXPECT_GT(pool.GetRecycledBlockCountForTesting(), 0u);
}

}  // namespace
}  // namespace dawn
