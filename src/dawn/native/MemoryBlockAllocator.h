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

#ifndef SRC_DAWN_NATIVE_MEMORYBLOCKALLOCATOR_H_
#define SRC_DAWN_NATIVE_MEMORYBLOCKALLOCATOR_H_

#include <cstdint>
#include <utility>
#include <vector>

#include "src/dawn/common/LinkedList.h"
#include "src/dawn/common/MutexProtected.h"
#include "src/utils/heap_array.h"
#include "src/utils/non_copyable.h"
#include "src/utils/non_movable.h"

namespace dawn::native {

// MemoryBlockAllocator is a pool allocator that recycles fixed-size memory blocks
// (`HeapArray<std::byte>`).
//
// All pooled blocks are uniformly block size (defaults to 16 KB). Requests larger than the block
// size bypass the pool entirely: allocated and freed directly, unpooled.
//
// Block retention is tracked via an internal tick serial: every call to Tick() increments
// mTickSerial by 1, and blocks whose age exceeds the keep alive window are evicted.
//
// Recycled blocks are stored as an intrusive LinkedList<FreeBlock>, protected by MutexProtected.
// Each FreeBlock node is placement-new'd directly inside the (otherwise idle) memory block it
// describes, so recycling a block requires no separate allocation. Appending to the tail
// (`Append()`) and popping from the tail provides LIFO / MRU allocation order so that returned
// blocks remain warm in CPU cache. Since new nodes are always appended at the tail, the oldest
// blocks remain at the head for early-terminating eviction in Tick().
class MemoryBlockAllocator : public dawn::NonCopyable {
  public:
    explicit MemoryBlockAllocator(size_t blockSize = 16384, uint64_t keepAliveWindow = 60);
    ~MemoryBlockAllocator();

    HeapArray<std::byte> Allocate(size_t minimumSize);
    void Return(std::vector<HeapArray<std::byte>>&& blocks);
    void Tick();
    void TrimMemory();
    size_t GetRecycledBlockCountForTesting();
    size_t GetBlockSize() const;

  private:
    // A FreeBlock is placement-new'd into the HeapArray it describes (mSelfBlock.data() == this),
    // so that recycling a block needs no separate node allocation.
    class FreeBlock : public LinkNode<FreeBlock>, public dawn::NonMovable {
      public:
        static FreeBlock* ConvertFromHeapArray(uint64_t serial, HeapArray<std::byte> block);
        HeapArray<std::byte> UnlinkAndSalvageHeapArray();

        uint64_t GetLastKnownSerial() const { return mLastKnownSerial; }

      private:
        FreeBlock(uint64_t serial, HeapArray<std::byte> block);
        ~FreeBlock() = default;

        uint64_t mLastKnownSerial;
        // Technically redundant: the pointer always equals `this` FreeBlock, and the size always
        // equals the owning MemoryBlockAllocator's mBlockSize (only exact-size blocks are
        // pooled, see Return()). We still store the HeapArray itself, rather than reconstructing
        // one from those two facts on demand, because reconstruction requires HeapArray's raw
        // pointer+count constructor, which is DAWN_UNSAFE_BUFFER_USAGE and equivalent to a
        // reinterpret_cast from FreeBlock* back to std::byte* -- exactly what we want to avoid
        // since it's unsafe and technically disallowed, as that constructor is private to
        // HeapArray.
        HeapArray<std::byte> mSelfBlock;
    };

    // Required so that a FreeBlock can be placement-new'd into a `new std::byte[]` allocation
    // (see heap_array.h): array-new only guarantees alignment up to alignof(std::max_align_t).
    static_assert(alignof(FreeBlock) <= alignof(std::max_align_t));

    const size_t mBlockSize;
    const uint64_t mKeepAliveWindow;
    MutexProtected<LinkedList<FreeBlock>> mFreeList;
    uint64_t mTickSerial = 0;
};

}  // namespace dawn::native

#endif  // SRC_DAWN_NATIVE_MEMORYBLOCKALLOCATOR_H_
