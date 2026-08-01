// Copyright 2017 The Dawn & Tint Authors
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

#include <thread>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"
#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/Ref.h"
#include "src/dawn/common/RefCounted.h"

namespace dawn {
namespace {

template <typename Traits>
class RCTest : public RefCountedT<Traits> {
  public:
    RCTest() : RefCountedT<Traits>() {}

    explicit RCTest(uint64_t payload) : RefCountedT<Traits>(payload) {}

    explicit RCTest(bool* deleted) : mDeleted(deleted) {}

    ~RCTest() override {
        if (mDeleted != nullptr) {
            *mDeleted = true;
        }
    }

    RCTest* GetThis() { return this; }

  private:
    raw_ptr<bool> mDeleted = nullptr;
};

template <typename Traits>
struct RCTestDerived : public RCTest<Traits> {
    using RCTest<Traits>::RCTest;
};

using RefCountTraitsTypes =
    ::testing::Types<detail::AtomicRefCountTraits, detail::NonAtomicRefCountTraits>;

template <typename Traits>
class RefCount : public ::testing::Test {};
TYPED_TEST_SUITE(RefCount, RefCountTraitsTypes);

TYPED_TEST(RefCount, Increment) {
    RefCountT<TypeParam> refCount0(/*initCount=*/0, /*payload=*/0);
    // Previous count is 0
    EXPECT_TRUE(refCount0.Increment());
    // Previous count is 1
    EXPECT_FALSE(refCount0.Increment());

    EXPECT_FALSE(refCount0.Decrement());
    EXPECT_TRUE(refCount0.Decrement());

    RefCountT<TypeParam> refCount1(/*initCount=*/1, /*payload=*/0);
    // Previous count is 1
    EXPECT_FALSE(refCount1.Increment());

    EXPECT_FALSE(refCount1.Decrement());
    EXPECT_TRUE(refCount1.Decrement());
}

template <typename Traits>
class RefCounted : public ::testing::Test {};
TYPED_TEST_SUITE(RefCounted, RefCountTraitsTypes);

// Test that RCs start with one ref, and removing it destroys the object.
TYPED_TEST(RefCounted, StartsWithOneRef) {
    bool deleted = false;
    auto* test = new RCTest<TypeParam>(&deleted);

    test->Release();
    EXPECT_TRUE(deleted);
}

// Test adding refs keep the RC alive.
TYPED_TEST(RefCounted, AddingRefKeepsAlive) {
    bool deleted = false;
    auto* test = new RCTest<TypeParam>(&deleted);

    test->AddRef();
    test->Release();
    EXPECT_FALSE(deleted);

    test->Release();
    EXPECT_TRUE(deleted);
}

// Test that AddRef and Release atomically change the refcount. Only meaningful for the atomic
// traits; non-atomic refcounts aren't safe to touch from multiple threads.
TYPED_TEST(RefCounted, RaceOnAddRefRelease) {
    if constexpr (!std::is_same_v<TypeParam, detail::AtomicRefCountTraits>) {
        GTEST_SKIP();
    }

    bool deleted = false;
    auto* test = new RCTest<TypeParam>(&deleted);

    auto referenceManyTimes = [test] {
        for (uint32_t i = 0; i < 100000; ++i) {
            test->AddRef();
        }
    };
    std::thread t1(referenceManyTimes);
    std::thread t2(referenceManyTimes);

    t1.join();
    t2.join();
    EXPECT_EQ(test->GetRefCountForTesting(), 200001u);

    auto releaseManyTimes = [test] {
        for (uint32_t i = 0; i < 100000; ++i) {
            test->Release();
        }
    };

    std::thread t3(releaseManyTimes);
    std::thread t4(releaseManyTimes);
    t3.join();
    t4.join();
    EXPECT_EQ(test->GetRefCountForTesting(), 1u);

    test->Release();
    EXPECT_TRUE(deleted);
}

template <typename Traits>
class RefTest : public ::testing::Test {};
TYPED_TEST_SUITE(RefTest, RefCountTraitsTypes);

// Test Ref remove reference when going out of scope
TYPED_TEST(RefTest, EndOfScopeRemovesRef) {
    bool deleted = false;
    {
        Ref<RCTest<TypeParam>> test(new RCTest<TypeParam>(&deleted));
        test->Release();
    }
    EXPECT_TRUE(deleted);
}

// Test getting pointer out of the Ref
TYPED_TEST(RefTest, Gets) {
    RCTest<TypeParam>* original = new RCTest<TypeParam>;
    Ref<RCTest<TypeParam>> test(original);
    test->Release();

    EXPECT_EQ(test.Get(), original);
    EXPECT_EQ(test->GetThis(), original);
}

// Test Refs default to null
TYPED_TEST(RefTest, DefaultsToNull) {
    Ref<RCTest<TypeParam>> test;

    EXPECT_EQ(test.Get(), nullptr);
    // Can't check GetThis() returns nullptr, as it would be undefined behavior.
}

// Test Ref's copy constructor
TYPED_TEST(RefTest, CopyConstructor) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    Ref<RCTest<TypeParam>> destination(source);
    EXPECT_EQ(original->GetRefCountForTesting(), 3u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    EXPECT_EQ(source.Get(), original);
    EXPECT_EQ(destination.Get(), original);

    source = nullptr;
    EXPECT_FALSE(deleted);
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's copy assignment
TYPED_TEST(RefTest, CopyAssignment) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> source(original);
    original->Release();

    Ref<RCTest<TypeParam>> destination;
    destination = source;

    EXPECT_EQ(source.Get(), original);
    EXPECT_EQ(destination.Get(), original);

    source = nullptr;
    // This fails when address sanitizer is turned on
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's move constructor
TYPED_TEST(RefTest, MoveConstructor) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    Ref<RCTest<TypeParam>> destination(std::move(source));
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    EXPECT_EQ(destination.Get(), original);
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's move assignment
TYPED_TEST(RefTest, MoveAssignment) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    Ref<RCTest<TypeParam>> destination;
    destination = std::move(source);
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    EXPECT_EQ(destination.Get(), original);
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test move assigment where the destination and source
// point to the same underlying object.
TYPED_TEST(RefTest, MoveAssignmentSameObject) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    Ref<RCTest<TypeParam>>& referenceToSource = source;
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    referenceToSource = std::move(source);

    EXPECT_EQ(original->GetRefCountForTesting(), 1u);
    EXPECT_FALSE(deleted);

    source = nullptr;
    EXPECT_TRUE(deleted);
}

// Test the payload initial value is set correctly
TYPED_TEST(RefTest, InitialPayloadValue) {
    RCTest<TypeParam>* testDefaultConstructor = new RCTest<TypeParam>();
    EXPECT_EQ(testDefaultConstructor->GetRefCountPayload(), 0u);
    testDefaultConstructor->Release();

    RCTest<TypeParam>* testZero = new RCTest<TypeParam>(uint64_t(0ull));
    EXPECT_EQ(testZero->GetRefCountPayload(), 0u);
    testZero->Release();

    RCTest<TypeParam>* testOne = new RCTest<TypeParam>(1ull);
    EXPECT_EQ(testOne->GetRefCountPayload(), 1u);
    testOne->Release();
}

// Test that the payload can be modified with the FetchAnd and FetchOr functions
// Depends on the payload being >= 2 bits.
TYPED_TEST(RefTest, PayloadModifications) {
    RCTest<TypeParam>* rc = new RCTest<TypeParam>(0b10);
    EXPECT_EQ(rc->GetRefCountPayload(), uint64_t(0b10));

    rc->RefCountPayloadFetchOr(0b01);
    EXPECT_EQ(rc->GetRefCountPayload(), uint64_t(0b11));

    rc->RefCountPayloadFetchAnd(0b10);
    EXPECT_EQ(rc->GetRefCountPayload(), uint64_t(0b10));

    rc->Release();
}

// Test that the payload survives ref and release operations
TYPED_TEST(RefTest, PayloadUnchangedByRefCounting) {
    RCTest<TypeParam>* test = new RCTest<TypeParam>(1ull);
    EXPECT_EQ(test->GetRefCountPayload(), 1u);

    test->AddRef();
    EXPECT_EQ(test->GetRefCountPayload(), 1u);
    test->Release();
    EXPECT_EQ(test->GetRefCountPayload(), 1u);

    test->Release();
}

// Test that Detach pulls out the pointer and stops tracking it.
TYPED_TEST(RefTest, Detach) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    Ref<RCTest<TypeParam>> test(original);
    original->Release();

    RCTest<TypeParam>* detached = test.Detach();
    EXPECT_EQ(detached, original);
    EXPECT_EQ(detached->GetRefCountForTesting(), 1u);
    EXPECT_EQ(test.Get(), nullptr);

    detached->Release();
    EXPECT_TRUE(deleted);
}

// Test constructor passed a derived pointer
TYPED_TEST(RefTest, DerivedPointerConstructor) {
    bool deleted = false;
    {
        Ref<RCTest<TypeParam>> test(new RCTestDerived<TypeParam>(&deleted));
        test->Release();
    }
    EXPECT_TRUE(deleted);
}

// Test copy constructor of derived class
TYPED_TEST(RefTest, DerivedCopyConstructor) {
    bool deleted = false;
    Ref<RCTestDerived<TypeParam>> testDerived(new RCTestDerived<TypeParam>(&deleted));
    testDerived->Release();

    {
        Ref<RCTest<TypeParam>> testBase(testDerived);
        EXPECT_EQ(testBase->GetRefCountForTesting(), 2u);
        EXPECT_EQ(testDerived->GetRefCountForTesting(), 2u);
    }

    EXPECT_EQ(testDerived->GetRefCountForTesting(), 1u);
}

// Test Ref constructed with nullptr
TYPED_TEST(RefTest, ConstructedWithNullptr) {
    Ref<RCTest<TypeParam>> test(nullptr);
    EXPECT_EQ(test.Get(), nullptr);
}

// Test Ref's copy assignment with derived class
TYPED_TEST(RefTest, CopyAssignmentDerived) {
    bool deleted = false;

    RCTestDerived<TypeParam>* original = new RCTestDerived<TypeParam>(&deleted);
    Ref<RCTestDerived<TypeParam>> source(original);
    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    Ref<RCTest<TypeParam>> destination;
    destination = source;
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    EXPECT_EQ(source.Get(), original);
    EXPECT_EQ(destination.Get(), original);

    source = nullptr;
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's move constructor with derived class
TYPED_TEST(RefTest, MoveConstructorDerived) {
    bool deleted = false;
    RCTestDerived<TypeParam>* original = new RCTestDerived<TypeParam>(&deleted);

    Ref<RCTestDerived<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    Ref<RCTest<TypeParam>> destination(std::move(source));
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    EXPECT_EQ(destination.Get(), original);
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's move assignment with derived class
TYPED_TEST(RefTest, MoveAssignmentDerived) {
    bool deleted = false;
    RCTestDerived<TypeParam>* original = new RCTestDerived<TypeParam>(&deleted);

    Ref<RCTestDerived<TypeParam>> source(original);
    EXPECT_EQ(original->GetRefCountForTesting(), 2u);

    original->Release();
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    Ref<RCTest<TypeParam>> destination;
    destination = std::move(source);

    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    EXPECT_EQ(destination.Get(), original);
    EXPECT_FALSE(deleted);

    destination = nullptr;
    EXPECT_TRUE(deleted);
}

// Test Ref's InitializeInto.
TYPED_TEST(RefTest, InitializeInto) {
    bool deleted = false;
    RCTest<TypeParam>* original = new RCTest<TypeParam>(&deleted);

    // InitializeInto acquires the ref.
    Ref<RCTest<TypeParam>> ref;
    *ref.InitializeInto() = original;
    EXPECT_EQ(original->GetRefCountForTesting(), 1u);

    ref = nullptr;
    EXPECT_TRUE(deleted);
}

}  // anonymous namespace
}  // namespace dawn
