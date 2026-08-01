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

#include "src/dawn/common/RefCounted.h"

#include <cstddef>
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#include <sanitizer/tsan_interface.h>
#endif
#endif

#include "src/utils/assert.h"

namespace dawn {

static constexpr size_t kPayloadBits = 2;
static constexpr uint64_t kPayloadMask = (uint64_t(1) << kPayloadBits) - 1;
static constexpr uint64_t kRefCountIncrement = (uint64_t(1) << kPayloadBits);

namespace detail {

void AtomicRefCountTraits::ThreadFenceAcquire(CountType& count) {
    // Note that on ARM64 this will generate a `dmb ish` instruction which is a global
    // memory barrier, when an acquire load on mRefCount (using the `ldar` instruction)
    // should be enough and could end up being faster.

    // https://github.com/google/sanitizers/issues/1415 There is false positive bug in TSAN
    // when using standalone fence.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
    __tsan_acquire(&count);
#endif
#endif
    std::atomic_thread_fence(std::memory_order_acquire);
}

}  // namespace detail

template <typename Traits>
RefCountT<Traits>::RefCountT(uint64_t initCount, uint64_t payload)
    : mRefCount(initCount * kRefCountIncrement + payload) {
    DAWN_RELEASE_ASSUME((payload & kPayloadMask) == payload);
}

template <typename Traits>
RefCountT<Traits>::RefCountT(uint64_t payload) : RefCountT(1, payload) {}

template <typename Traits>
uint64_t RefCountT<Traits>::GetValueForTesting() const {
    return Traits::Load(mRefCount, std::memory_order_relaxed) >> kPayloadBits;
}

template <typename Traits>
uint64_t RefCountT<Traits>::GetPayload() const {
    // We only care about the payload bits of the refcount. These can change after initialization
    // but external synchronization must be used so we can use the relaxed memory order. The order
    // doesn't guarantee anything except the atomicity of the load, which is enough since any past
    // values of the atomic will have the correct payload bits.
    return kPayloadMask & Traits::Load(mRefCount, std::memory_order_relaxed);
}

template <typename Traits>
uint64_t RefCountT<Traits>::PayloadFetchAnd(uint64_t arg) {
    DAWN_ASSERT((arg & kPayloadMask) == arg);

    // Relaxed memory order is used because modifying the payload does not affect the lifetime of
    // the object.
    return kPayloadMask &
           Traits::FetchAnd(mRefCount, arg | ~kPayloadMask, std::memory_order_relaxed);
}

template <typename Traits>
uint64_t RefCountT<Traits>::PayloadFetchOr(uint64_t arg) {
    DAWN_ASSERT((arg & kPayloadMask) == arg);

    // Same memory order reasoning as ::PayloadFetchAnd
    return kPayloadMask & Traits::FetchOr(mRefCount, arg, std::memory_order_relaxed);
}

template <typename Traits>
bool RefCountT<Traits>::Increment() {
    // The relaxed ordering guarantees only the atomicity of the update, which is enough here
    // because the reference we are copying from still exists and makes sure other threads
    // don't delete `this`.
    // See the explanation in the Boost documentation:
    //     https://www.boost.org/doc/libs/1_55_0/doc/html/atomic/usage_examples.html
    uint64_t previousValue =
        Traits::FetchAdd(mRefCount, kRefCountIncrement, std::memory_order_relaxed);

    return (previousValue & ~kPayloadMask) == 0;
}

template <typename Traits>
bool RefCountT<Traits>::TryIncrement() {
    uint64_t current = Traits::Load(mRefCount, std::memory_order_relaxed);
    bool success = false;
    do {
        if ((current & ~kPayloadMask) == 0u) {
            return false;
        }
        // The relaxed ordering guarantees only the atomicity of the update. This is fine because:
        //   - If another thread's decrement happens before this increment, the increment should
        //     fail.
        //   - If another thread's decrement happens after this increment, the decrement shouldn't
        //     delete the object, because the ref count > 0.
        // See Boost library for reference:
        //   https://github.com/boostorg/smart_ptr/blob/develop/include/boost/smart_ptr/detail/sp_counted_base_std_atomic.hpp#L62
        success = Traits::CompareExchangeWeak(mRefCount, current, current + kRefCountIncrement,
                                              std::memory_order_relaxed);
    } while (!success);
    return true;
}

template <typename Traits>
bool RefCountT<Traits>::Decrement() {
    DAWN_ASSERT((Traits::Load(mRefCount, std::memory_order_relaxed) & ~kPayloadMask) != 0);

    // The release fence here is to make sure all accesses to the object on a thread A
    // happen-before the object is deleted on a thread B. The release memory order ensures that
    // all accesses on thread A happen-before the refcount is decreased and the atomic variable
    // makes sure the refcount decrease in A happens-before the refcount decrease in B. Finally
    // the acquire fence in the destruction case makes sure the refcount decrease in B
    // happens-before the `delete this`.
    //
    // See the explanation in the Boost documentation:
    //     https://www.boost.org/doc/libs/1_55_0/doc/html/atomic/usage_examples.html
    uint64_t previousRefCount =
        Traits::FetchSub(mRefCount, kRefCountIncrement, std::memory_order_release);

    // Check that the previous reference count was strictly less than 2, ignoring payload bits.
    if (previousRefCount < 2 * kRefCountIncrement) {
        Traits::ThreadFenceAcquire(mRefCount);
        return true;
    }
    return false;
}

template <typename Traits>
RefCountedT<Traits>::RefCountedT(uint64_t payload) : mRefCount(payload) {}
template <typename Traits>
RefCountedT<Traits>::~RefCountedT() = default;

template <typename Traits>
uint64_t RefCountedT<Traits>::GetRefCountForTesting() const {
    return mRefCount.GetValueForTesting();
}

template <typename Traits>
uint64_t RefCountedT<Traits>::GetRefCountPayload() const {
    return mRefCount.GetPayload();
}

template <typename Traits>
uint64_t RefCountedT<Traits>::RefCountPayloadFetchAnd(uint64_t arg) {
    return mRefCount.PayloadFetchAnd(arg);
}

template <typename Traits>
uint64_t RefCountedT<Traits>::RefCountPayloadFetchOr(uint64_t arg) {
    return mRefCount.PayloadFetchOr(arg);
}

template <typename Traits>
void RefCountedT<Traits>::AddRef() {
    bool result = mRefCount.Increment();
    // Never increase ref count from 0.
    DAWN_ASSERT(!result);
}

template <typename Traits>
void RefCountedT<Traits>::Release() {
    if (mRefCount.Decrement()) {
        DeleteThis();
    }
}

template <typename Traits>
bool RefCountedT<Traits>::TryAddRef() {
    return mRefCount.TryIncrement();
}

template <typename Traits>
void RefCountedT<Traits>::ReleaseAndLockBeforeDestroy() {
    if (mRefCount.Decrement()) {
        LockAndDeleteThis();
    }
}

template <typename Traits>
void RefCountedT<Traits>::DeleteThis() {
    delete this;
}

template <typename Traits>
void RefCountedT<Traits>::LockAndDeleteThis() {
    DeleteThis();
}

template class RefCountT<detail::AtomicRefCountTraits>;
template class RefCountT<detail::NonAtomicRefCountTraits>;
template class RefCountedT<detail::AtomicRefCountTraits>;
template class RefCountedT<detail::NonAtomicRefCountTraits>;

}  // namespace dawn
