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

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>
#include <vector>

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/LinkedList.h"
#include "src/dawn/common/MutexProtected.h"
#include "src/dawn/native/IntegerTypes.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"
#include "src/utils/non_copyable.h"
#include "src/utils/span.h"

namespace dawn::native {

// Recycles fixed-size blocks of std::byte to avoid repeated heap allocation
// and deallocation overhead.
//
// All pooled blocks are uniformly kBlockSize (defaults to 16 KB). Requests larger than
// kBlockSize bypass the pool entirely: allocated and freed directly, unpooled.
//
// Block retention is tracked via an internal tick serial: every call to Tick() increments
// mTickSerial by 1, and blocks whose age exceeds kKeepAliveWindow are evicted.
//
// To eliminate dynamic allocation overhead for free list nodes, we embed an intrusive doubly linked
// list (`FreeBlock`) directly inside the raw memory buffer of freed blocks (`block.data()`),
// using `LinkedList<FreeBlock>` (`where FreeBlock : public LinkNode<FreeBlock>`).
// We use a doubly linked list instead of a singly linked list to support popping from the back
// (`tail`, the most recently deallocated block) so that the memory might still be hot in the CPU
// cache, while appending to the back naturally keeps the oldest blocks at the front (`head`) for
// fast early-terminating eviction in Tick().
template <size_t BlockSize = 16384, uint64_t KeepAliveWindow = 10>
class PoolAllocator : public dawn::NonCopyable {
  public:
    static constexpr size_t kBlockSize = BlockSize;
    static constexpr ExecutionSerial kKeepAliveWindow = ExecutionSerial(KeepAliveWindow);

    PoolAllocator() = default;
    ~PoolAllocator() { Clear(); }

    // Returns a block of size >= minimumSize. If minimumSize <= kBlockSize, reuses a pooled
    // block when available, or allocates a new block; otherwise allocates directly at the
    // exact requested size, unpooled.
    Span<std::byte> Allocate(size_t minimumSize);

    // Takes ownership of blocks. Blocks whose size() is <= kBlockSize are pooled stamped with
    // the current mTickSerial; blocks larger than kBlockSize are freed directly, unpooled.
    void Deallocate(std::vector<Span<std::byte>> blocks);

    // Increments mTickSerial by 1 and frees blocks not reused within kKeepAliveWindow.
    // Called from DeviceBase::Tick.
    void Tick();

    // Frees everything. All previous raw_ptr pointing at the allocations must have been reset.
    void Clear();

    size_t GetRecycledBlockCountForTesting();

  private:
    struct FreeBlock : public LinkNode<FreeBlock> {
        ExecutionSerial lastKnownSerial;
    };
    static_assert(sizeof(FreeBlock) <= BlockSize,
                  "BlockSize must be able to hold FreeBlock header");

    static Span<std::byte> AllocNewBlock(size_t size);
    static void DeallocateBlock(std::byte* ptr);

    std::byte* PopFreeBlock(LinkedList<FreeBlock>& freeList);
    void PushFreeBlock(LinkedList<FreeBlock>& freeList, Span<std::byte> block);

    // Iterates through the free list from oldest (head) to newest (tail) up to maxSerial
    // and invokes processBlock on each FreeBlock.
    // Stops iteration immediately when block->lastKnownSerial > maxSerial.
    // If processBlock returns false, the block is removed from the list and deallocated.
    // If processBlock returns true, the block remains in the free list.
    template <typename Fn>
    void IterateFreeBlocks(LinkedList<FreeBlock>& freeList,
                           ExecutionSerial maxSerial,
                           Fn&& processBlock);

    MutexProtected<LinkedList<FreeBlock>> mFreeList;
    ExecutionSerial mTickSerial = ExecutionSerial(0u);
};

using DefaultBlockAllocator = PoolAllocator<16384, 10>;

template <size_t BlockSize, uint64_t KeepAliveWindow>
Span<std::byte> PoolAllocator<BlockSize, KeepAliveWindow>::AllocNewBlock(size_t size) {
    std::byte* ptr = new std::byte[size];
    return DAWN_UNSAFE_BUFFERS(Span<std::byte>(ptr, size));
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::DeallocateBlock(std::byte* ptr) {
    delete[] ptr;
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
std::byte* PoolAllocator<BlockSize, KeepAliveWindow>::PopFreeBlock(
    LinkedList<FreeBlock>& freeList) {
    if (freeList.empty()) {
        return nullptr;
    }
    FreeBlock* first = freeList.tail()->value();
    first->RemoveFromList();
    return reinterpret_cast<std::byte*>(first);
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::PushFreeBlock(LinkedList<FreeBlock>& freeList,
                                                              Span<std::byte> block) {
    DAWN_ASSERT(block.size() <= kBlockSize);
    FreeBlock* freeBlock = new (block.data()) FreeBlock();
    freeBlock->lastKnownSerial = mTickSerial;
    freeList.Append(freeBlock);
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
template <typename Fn>
void PoolAllocator<BlockSize, KeepAliveWindow>::IterateFreeBlocks(LinkedList<FreeBlock>& freeList,
                                                                  ExecutionSerial maxSerial,
                                                                  Fn&& processBlock) {
    for (auto linkNode : freeList) {
        FreeBlock* block = linkNode->value();
        if (block->lastKnownSerial > maxSerial) {
            break;
        }
        if (!processBlock(block)) {
            block->RemoveFromList();
            DeallocateBlock(reinterpret_cast<std::byte*>(block));
        }
    }
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
Span<std::byte> PoolAllocator<BlockSize, KeepAliveWindow>::Allocate(size_t minimumSize) {
    if (minimumSize > kBlockSize) [[unlikely]] {
        return AllocNewBlock(minimumSize);
    }

    std::byte* ptr =
        mFreeList.Use([&](auto freeList) -> std::byte* { return PopFreeBlock(*freeList); });

    if (ptr != nullptr) {
        return DAWN_UNSAFE_BUFFERS(Span<std::byte>(ptr, kBlockSize));
    }
    return AllocNewBlock(kBlockSize);
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Deallocate(std::vector<Span<std::byte>> blocks) {
    mFreeList.Use([&](auto freeList) {
        for (Span<std::byte> block : blocks) {
            if (block.size() <= kBlockSize) {
                PushFreeBlock(*freeList, block);
            } else {
                DeallocateBlock(block.data());
            }
        }
    });
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Tick() {
    mFreeList.Use([&](auto freeList) {
        mTickSerial++;
        if (mTickSerial < kKeepAliveWindow) {
            return;
        }
        ExecutionSerial maxSerial = mTickSerial - kKeepAliveWindow;
        IterateFreeBlocks(*freeList, maxSerial, /*processBlock=*/[](const FreeBlock* block) {
            return /*keep alive=*/false;
        });
    });
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
void PoolAllocator<BlockSize, KeepAliveWindow>::Clear() {
    mFreeList.Use([&](auto freeList) {
        IterateFreeBlocks(
            *freeList, kMaxExecutionSerial,
            /*processBlock=*/[](const FreeBlock* block) { return /*keep alive=*/false; });
    });
}

template <size_t BlockSize, uint64_t KeepAliveWindow>
size_t PoolAllocator<BlockSize, KeepAliveWindow>::GetRecycledBlockCountForTesting() {
    return mFreeList.Use([&](auto freeList) {
        size_t count = 0;
        IterateFreeBlocks(*freeList, kMaxExecutionSerial,
                          /*processBlock=*/[&](const FreeBlock* block) {
                              count++;
                              return true;
                          });
        return count;
    });
}

}  // namespace dawn::native

#endif  // SRC_DAWN_NATIVE_POOLALLOCATOR_H_
