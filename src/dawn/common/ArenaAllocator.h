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

#ifndef SRC_DAWN_COMMON_ARENAALLOCATOR_H_
#define SRC_DAWN_COMMON_ARENAALLOCATOR_H_

#include <cstddef>
#include <utility>

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/utils/heap_array.h"
#include "src/utils/non_copyable.h"
#include "src/utils/span.h"

namespace dawn {

class MemoryBlockAllocator;

// ArenaAllocator is a fast bump allocator backed by fixed-size blocks acquired from
// MemoryBlockAllocator.
//
// When destroyed, all standard-sized blocks are returned to MemoryBlockAllocator's free list
// pool in bulk for reuse. The arena does NOT invoke destructors (~T) for individual New<T>
// allocations upon destruction.
class ArenaAllocator : public NonCopyable {
  public:
    explicit ArenaAllocator(MemoryBlockAllocator* pool);
    ArenaAllocator(ArenaAllocator&& rhs) noexcept;
    ArenaAllocator& operator=(ArenaAllocator&& rhs) noexcept;
    ~ArenaAllocator();

    // Placement-new a T. Arena does not invoke ~T() on destruction.
    template <typename T, typename... Args>
    T* New(Args&&... args) {
        void* mem = AllocateBytes(sizeof(T), alignof(T));
        return new (mem) T(std::forward<Args>(args)...);
    }

    void* AllocateBytes(size_t size, size_t alignment);

  private:
    void AllocateNewBlock(size_t size, size_t alignment);

    struct BlockHeader {
        HeapArray<std::byte> allocation;
        raw_ptr<BlockHeader> next = nullptr;
    };

    raw_ptr<MemoryBlockAllocator> mPool = nullptr;
    raw_ptr<BlockHeader> mHeadBlock = nullptr;
    Span<std::byte> mCurrentBlockRemaining;
};

// STL-compatible allocator adapter so that std and absl containers can allocate memory from an
// ArenaAllocator.
template <typename T>
class ArenaStlAllocator {
  public:
    using value_type = T;

    explicit ArenaStlAllocator(ArenaAllocator* arena) : mArena(arena) {}

    template <typename U>
    ArenaStlAllocator(const ArenaStlAllocator<U>& other) : mArena(other.mArena) {}

    T* allocate(size_t n) {
        return static_cast<T*>(mArena->AllocateBytes(n * sizeof(T), alignof(T)));
    }

    void deallocate(T*, size_t) noexcept {}

    template <typename U>
    bool operator==(const ArenaStlAllocator<U>& other) const {
        return mArena == other.mArena;
    }
    template <typename U>
    bool operator!=(const ArenaStlAllocator<U>& other) const {
        return mArena != other.mArena;
    }

    raw_ptr<ArenaAllocator> mArena = nullptr;
};

}  // namespace dawn

#endif  // SRC_DAWN_COMMON_ARENAALLOCATOR_H_
