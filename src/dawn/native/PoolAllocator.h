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

#ifndef SRC_DAWN_NATIVE_POOLALLOCATOR_H_
#define SRC_DAWN_NATIVE_POOLALLOCATOR_H_

#include <deque>
#include <utility>
#include <vector>

#include "src/dawn/common/MutexProtected.h"
#include "src/dawn/native/IntegerTypes.h"
#include "src/utils/heap_array.h"
#include "src/utils/non_copyable.h"

namespace dawn::native {

// PoolAllocator is a header-only generic pool allocator that recycles fixed-size memory blocks
// (`HeapArray<std::byte>`).
//
// All pooled blocks are uniformly kBlockSize (e.g. 16 KB). Requests larger than kBlockSize
// bypass the pool entirely: allocated and freed directly, unpooled.
//
// Block retention is tracked via an internal tick serial: every call to Tick() increments
// mTickSerial by 1, and blocks whose age exceeds kKeepAliveWindow are evicted.
//
// We use std::deque<FreeBlock> protected by MutexProtected to store recycled blocks.
// Popping from the back (`back()` / `pop_back()`) provides LIFO / MRU allocation order so that
// returned blocks remain warm in CPU cache. Pushing to the back (`push_back()`) naturally keeps
// the oldest blocks at the front (`front()`) for ultra-fast, early-terminating eviction in Tick().
// TODO(crbug.com/533386841): Consider using intrusive linked list to avoid additional deque memory.
template <size_t BlockSize, uint64_t KeepAliveWindow>
class PoolAllocator : public dawn::NonCopyable {
  public:
    static constexpr size_t kBlockSize = BlockSize;
    static constexpr ExecutionSerial kKeepAliveWindow = ExecutionSerial(KeepAliveWindow);

    PoolAllocator() = default;
    ~PoolAllocator() { Clear(); }

    HeapArray<std::byte> Allocate(size_t minimumSize);
    void Return(std::vector<HeapArray<std::byte>>&& blocks);
    void Tick();
    void Clear();
    size_t GetRecycledBlockCountForTesting();

  private:
    struct FreeBlock {
        ExecutionSerial lastKnownSerial;
        HeapArray<std::byte> block;
    };

    MutexProtected<std::deque<FreeBlock>> mFreeList;
    ExecutionSerial mTickSerial = ExecutionSerial(0u);
};

using DefaultBlockAllocator = PoolAllocator<16384, 60>;

template <size_t BlockSize, uint64_t KeepAliveWindow>
HeapArray<std::byte> PoolAllocator<BlockSize, KeepAliveWindow>::Allocate(size_t minimumSize) {
    if (minimumSize > kBlockSize) [[unlikely]] {
        // SAFETY: caller is responsible for initializing the memory
        return DAWN_UNSAFE_BUFFERS(HeapArray<std::byte>::Uninit(minimumSize));
    }

    HeapArray<std::byte> block = mFreeList.Use([&](auto freeList) -> HeapArray<std::byte> {
        if (freeList->empty()) {
            return {};
        }
        HeapArray<std::byte> result = std::move(freeList->back().block);
        freeList->pop_back();
        return result;
    });

    if (!block.empty()) {
        return block;
    }
    // SAFETY: caller is responsible for initializing the memory
    return DAWN_UNSAFE_BUFFERS(HeapArray<std::byte>::Uninit(kBlockSize));
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Return(std::vector<HeapArray<std::byte>>&& blocks) {
    mFreeList.Use([&](auto freeList) {
        for (HeapArray<std::byte>& block : blocks) {
            if (block.size() <= kBlockSize) {
                freeList->push_back({mTickSerial, std::move(block)});
            }
        }
    });
    blocks.clear();
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Tick() {
    mFreeList.Use([&](auto freeList) {
        mTickSerial++;
        if (mTickSerial < kKeepAliveWindow) {
            return;
        }
        ExecutionSerial maxSerial = mTickSerial - kKeepAliveWindow;
        while (!freeList->empty() && freeList->front().lastKnownSerial <= maxSerial) {
            freeList->pop_front();
        }
    });
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Clear() {
    mFreeList.Use([&](auto freeList) { std::deque<FreeBlock>().swap(*freeList); });
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
size_t PoolAllocator<BlockSize, KeepAliveWindow>::GetRecycledBlockCountForTesting() {
    return mFreeList.Use([&](auto freeList) { return freeList->size(); });
}

}  // namespace dawn::native

#endif  // SRC_DAWN_NATIVE_POOLALLOCATOR_H_
