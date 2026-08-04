// Copyright 2020 The Dawn & Tint Authors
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

#include <cstddef>
#include <set>
#include <vector>

#include "gtest/gtest.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/common/MemoryBlockAllocator.h"
#include "src/dawn/common/SlabAllocator.h"

namespace dawn {
namespace {

struct Foo : public PlacementAllocated {
    explicit Foo(uint32_t value) : value(value) {}

    uint32_t value;
};

struct alignas(std::max_align_t) MaxAlignedFoo : public Foo {
    using Foo::Foo;
};

template <typename T>
class TestSlabAllocator : public SlabAllocator<T> {
  public:
    explicit TestSlabAllocator(size_t expectObjectBytesPerSlab)
        : SlabAllocator<T>(AcquireRef(new MemoryBlockAllocator(
                                          // We add 100 bytes to take into account whatever header
                                          // the SlabAllocator's impl will add to the slab.
                                          expectObjectBytesPerSlab + 100))
                               .Get()) {}
};

// Test that a slab allocator of a single object works.
TEST(SlabAllocatorTests, Single) {
    TestSlabAllocator<Foo> allocator(1 * sizeof(Foo));

    Foo* obj = allocator.Allocate(4u);
    EXPECT_EQ(obj->value, 4u);

    allocator.Deallocate(obj);
}

// Allocate multiple objects and check their data is correct.
TEST(SlabAllocatorTests, AllocateSequential) {
    // Check small alignment
    {
        TestSlabAllocator<Foo> allocator(5 * sizeof(Foo));

        std::vector<Foo*> objects;
        for (uint32_t i = 0; i < 10; ++i) {
            auto* ptr = allocator.Allocate(i);
            EXPECT_TRUE(std::find(objects.begin(), objects.end(), ptr) == objects.end());
            objects.push_back(ptr);
        }

        for (uint32_t i = 0; i < 10; ++i) {
            // Check that the value is correct and hasn't been trampled.
            EXPECT_EQ(objects[i]->value, i);

            // Check that the alignment is correct.
            EXPECT_TRUE(IsPtrAligned(objects[i], alignof(Foo)));
        }

        // Deallocate all of the objects.
        for (Foo* object : objects) {
            allocator.Deallocate(object);
        }
    }

    // Check max alignment
    {
        TestSlabAllocator<MaxAlignedFoo> allocator(9 * sizeof(MaxAlignedFoo));

        std::vector<MaxAlignedFoo*> objects;
        for (uint32_t i = 0; i < 21; ++i) {
            auto* ptr = allocator.Allocate(i);
            EXPECT_TRUE(std::find(objects.begin(), objects.end(), ptr) == objects.end());
            objects.push_back(ptr);
        }

        for (uint32_t i = 0; i < 21; ++i) {
            // Check that the value is correct and hasn't been trampled.
            EXPECT_EQ(objects[i]->value, i);

            // Check that the alignment is correct.
            EXPECT_TRUE(IsPtrAligned(objects[i], alignof(std::max_align_t)));
        }

        // Deallocate all of the objects.
        for (MaxAlignedFoo* object : objects) {
            allocator.Deallocate(object);
        }
    }
}

// Test that when reallocating a number of objects <= pool size, all memory is reused.
TEST(SlabAllocatorTests, ReusesFreedMemory) {
    TestSlabAllocator<Foo> allocator(17 * sizeof(Foo));
    const uint32_t blocksPerSlab = allocator.GetBlocksPerSlabForTesting();

    // Allocate a number of objects.
    std::set<Foo*> objects;
    for (uint32_t i = 0; i < blocksPerSlab; ++i) {
        EXPECT_TRUE(objects.insert(allocator.Allocate(i)).second);
    }

    // Deallocate all of the objects.
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }

    std::set<Foo*> reallocatedObjects;
    // Allocate objects again. All of the pointers should be the same.
    for (uint32_t i = 0; i < blocksPerSlab; ++i) {
        Foo* ptr = allocator.Allocate(i);
        EXPECT_TRUE(reallocatedObjects.insert(ptr).second);
        EXPECT_TRUE(std::find(objects.begin(), objects.end(), ptr) != objects.end());
    }

    // Deallocate all of the objects.
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }
}

// Test eager return of empty slabs when all slabs are empty.
TEST(SlabAllocatorTests, DeallocateAllSlabs) {
    TestSlabAllocator<Foo> allocator(5 * sizeof(Foo));
    const uint32_t blocksPerSlab = allocator.GetBlocksPerSlabForTesting();

    // Allocate a number of objects.
    std::set<Foo*> objects;
    for (uint32_t i = 0; i < blocksPerSlab * 2 + 1; ++i) {
        EXPECT_TRUE(objects.insert(allocator.Allocate(i)).second);
    }
    EXPECT_EQ(allocator.CountAllocatedSlabsForTesting(), 3u);

    // Deallocate all of the objects.
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }

    // Allocate and deallocate one slab full of objects so both available and recycled lists are
    // populated.
    objects.clear();
    for (uint32_t i = 0; i < blocksPerSlab; ++i) {
        EXPECT_TRUE(objects.insert(allocator.Allocate(i)).second);
    }
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }
    EXPECT_EQ(allocator.CountAllocatedSlabsForTesting(), 0u);
    EXPECT_EQ(allocator.GetMemoryBlockAllocatorForTesting()->GetRecycledBlockCountForTesting(), 3u);
}

// Test eager return of empty slabs when one slab is empty and one slab has allocations.
TEST(SlabAllocatorTests, DeallocateSomeSlabs) {
    TestSlabAllocator<Foo> allocator(5 * sizeof(Foo));
    const uint32_t blocksPerSlab = allocator.GetBlocksPerSlabForTesting();

    // Allocate a number of objects.
    std::set<Foo*> objects;
    for (uint32_t i = 0; i < blocksPerSlab + 1; ++i) {
        EXPECT_TRUE(objects.insert(allocator.Allocate(i)).second);
    }

    // Deallocate all of the objects.
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }

    // Allocate a new object so one slab still has an allocation.
    Foo* object = allocator.Allocate(blocksPerSlab + 1);
    EXPECT_EQ(allocator.CountAllocatedSlabsForTesting(), 1u);
    EXPECT_EQ(allocator.GetMemoryBlockAllocatorForTesting()->GetRecycledBlockCountForTesting(), 1u);

    allocator.Deallocate(object);
}

// Test many allocations and deallocations. Meant to catch corner cases with partially
// empty slabs.
TEST(SlabAllocatorTests, AllocateDeallocateMany) {
    TestSlabAllocator<Foo> allocator(17 * sizeof(Foo));

    std::set<Foo*> objects;
    std::set<Foo*> set3;
    std::set<Foo*> set7;

    // Allocate many objects.
    for (uint32_t i = 0; i < 800; ++i) {
        Foo* object = allocator.Allocate(i);
        EXPECT_TRUE(objects.insert(object).second);

        if (i % 3 == 0) {
            set3.insert(object);
        } else if (i % 7 == 0) {
            set7.insert(object);
        }
    }

    // Deallocate every 3rd object.
    for (Foo* object : set3) {
        allocator.Deallocate(object);
        objects.erase(object);
    }

    // Allocate many more objects
    for (uint32_t i = 0; i < 800; ++i) {
        Foo* object = allocator.Allocate(i);
        EXPECT_TRUE(objects.insert(object).second);

        if (i % 7 == 0) {
            set7.insert(object);
        }
    }

    // Deallocate every 7th object from the first and second rounds of allocation.
    for (Foo* object : set7) {
        allocator.Deallocate(object);
        objects.erase(object);
    }

    // Allocate objects again
    for (uint32_t i = 0; i < 800; ++i) {
        Foo* object = allocator.Allocate(i);
        EXPECT_TRUE(objects.insert(object).second);
    }

    // Deallocate the rest of the objects
    for (Foo* object : objects) {
        allocator.Deallocate(object);
    }
}

// Regression test for https://issues.chromium.org/489482634 where a slab allocator with objects
// larger that the totalObjectBytes would allocate space for no objects but still attempt to fulfill
// requests.
TEST(SlabAllocatorTests, TotalObjectBytesTooSmall) {
    TestSlabAllocator<Foo> allocator(sizeof(Foo) - 1);

    Foo* obj = allocator.Allocate(4u);
    EXPECT_EQ(obj->value, 4u);

    allocator.Deallocate(obj);
}

TEST(SlabAllocatorDeathTest, AlignmentLargerThanMaxAlignT) {
    struct alignas(256) OverAlignedFoo : public Foo {
        using Foo::Foo;
    };
    EXPECT_DEATH_IF_SUPPORTED((TestSlabAllocator<OverAlignedFoo>(100)), "");
}

}  // anonymous namespace
}  // namespace dawn
