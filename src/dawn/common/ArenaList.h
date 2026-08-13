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

#ifndef SRC_DAWN_COMMON_ARENALIST_H_
#define SRC_DAWN_COMMON_ARENALIST_H_

#include <array>
#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/ArenaAllocator.h"
#include "src/utils/assert.h"
#include "src/utils/non_copyable.h"
#include "src/utils/span.h"

namespace dawn {

// An arena-backed chunked linked list that only supports insertion.
// Elements are stored in contiguous chunks to minimize pointer overhead and maximize cache
// locality during iteration.
template <typename T, size_t ChunkCapacity = 128>
class ArenaList : public NonCopyable {
    static_assert(ChunkCapacity > 0, "ChunkCapacity must be greater than 0");

    struct Chunk;

  public:
    template <typename ElementType, typename ChunkType>
    class Iterator {
      public:
        Iterator(ChunkType* chunk, size_t index) : mChunk(chunk), mIndex(index) {}

        Iterator& operator++();

        bool operator!=(const Iterator& other) const {
            return mChunk != other.mChunk || mIndex != other.mIndex;
        }

        bool operator==(const Iterator& other) const { return !(*this != other); }

        ElementType& operator*() const;
        ElementType* operator->() const;

      private:
        raw_ptr<ChunkType> mChunk = nullptr;
        size_t mIndex = 0;
    };

    using iterator = Iterator<T, Chunk>;
    using const_iterator = Iterator<const T, const Chunk>;

    explicit ArenaList(ArenaAllocator* arena) : mArena(arena) {}

    ArenaList(ArenaList&& other) noexcept : mArena(other.mArena), mHead(other.mHead) {
        other.mHead = nullptr;
    }

    ArenaList& operator=(ArenaList&& other) noexcept {
        if (this != &other) {
            Destruct();
            mArena = other.mArena;
            mHead = other.mHead;
            other.mHead = nullptr;
        }
        return *this;
    }

    ~ArenaList() { Destruct(); }

    template <typename... Args>
    T& Insert(Args&&... args);

    iterator begin() { return iterator(mHead, 0); }
    iterator end() { return iterator(nullptr, 0); }
    const_iterator begin() const { return const_iterator(mHead, 0); }
    const_iterator end() const { return const_iterator(nullptr, 0); }
    const_iterator cbegin() const { return const_iterator(mHead, 0); }
    const_iterator cend() const { return const_iterator(nullptr, 0); }

  private:
    void Destruct() {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (T& elem : *this) {
                elem.~T();
            }
        }
    }

    struct Chunk {
        alignas(T) std::array<std::byte, sizeof(T) * ChunkCapacity> storage;
        raw_ptr<Chunk> next = nullptr;
        size_t count = 0;

        T* Get(size_t index) {
            DAWN_CHECK(index < count);
            Span<std::byte> s(storage);
            Span<std::byte> elemSpan = s.subspan(index * sizeof(T), sizeof(T));
            // SAFETY: `index` is bounds-checked against `count`. `Insert()` guarantees that all
            // elements at indices less than `count` reside within the chunk and have been properly
            // constructed in place.
            return DAWN_UNSAFE_BUFFERS(ReinterpretSpan<T>(elemSpan)).data();
        }
        const T* Get(size_t index) const {
            DAWN_CHECK(index < count);
            Span<const std::byte> s(storage);
            Span<const std::byte> elemSpan = s.subspan(index * sizeof(T), sizeof(T));
            // SAFETY: `index` is bounds-checked against `count`. `Insert()` guarantees that all
            // elements at indices less than `count` reside within the chunk and have been properly
            // constructed in place.
            return DAWN_UNSAFE_BUFFERS(ReinterpretSpan<const T>(elemSpan)).data();
        }
    };

    raw_ptr<ArenaAllocator> mArena = nullptr;
    raw_ptr<Chunk> mHead = nullptr;
};

template <typename T, size_t ChunkCapacity>
template <typename... Args>
T& ArenaList<T, ChunkCapacity>::Insert(Args&&... args) {
    if (mHead == nullptr || mHead->count == ChunkCapacity) {
        Chunk* newChunk = mArena->New<Chunk>();
        newChunk->next = mHead;
        mHead = newChunk;
    }
    mHead->count++;
    T* elem = mHead->Get(mHead->count - 1);
    new (elem) T(std::forward<Args>(args)...);
    return *elem;
}

template <typename T, size_t ChunkCapacity>
template <typename ElementType, typename ChunkType>
typename ArenaList<T, ChunkCapacity>::template Iterator<ElementType, ChunkType>&
ArenaList<T, ChunkCapacity>::Iterator<ElementType, ChunkType>::operator++() {
    ++mIndex;
    if (mIndex == mChunk->count) {
        mChunk = mChunk->next;
        mIndex = 0;
    }
    return *this;
}

template <typename T, size_t ChunkCapacity>
template <typename ElementType, typename ChunkType>
ElementType& ArenaList<T, ChunkCapacity>::Iterator<ElementType, ChunkType>::operator*() const {
    return *mChunk->Get(mIndex);
}

template <typename T, size_t ChunkCapacity>
template <typename ElementType, typename ChunkType>
ElementType* ArenaList<T, ChunkCapacity>::Iterator<ElementType, ChunkType>::operator->() const {
    return mChunk->Get(mIndex);
}

}  // namespace dawn

#endif  // SRC_DAWN_COMMON_ARENALIST_H_
