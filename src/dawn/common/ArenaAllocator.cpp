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

#include "src/dawn/common/ArenaAllocator.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "src/dawn/common/Math.h"
#include "src/dawn/common/MemoryBlockAllocator.h"
#include "src/utils/assert.h"

namespace dawn {

ArenaAllocator::ArenaAllocator(MemoryBlockAllocator* pool) : mPool(pool) {}

ArenaAllocator::ArenaAllocator(ArenaAllocator&& rhs) noexcept
    : mPool(std::exchange(rhs.mPool, nullptr)),
      mHeadBlock(std::exchange(rhs.mHeadBlock, nullptr)),
      mCurrentBlockRemaining(std::exchange(rhs.mCurrentBlockRemaining, {})) {}

ArenaAllocator& ArenaAllocator::operator=(ArenaAllocator&& rhs) noexcept {
    if (this != &rhs) {
        std::swap(mPool, rhs.mPool);
        std::swap(mHeadBlock, rhs.mHeadBlock);
        std::swap(mCurrentBlockRemaining, rhs.mCurrentBlockRemaining);
    }
    return *this;
}

ArenaAllocator::~ArenaAllocator() {
    BlockHeader* curr = mHeadBlock;
    while (curr != nullptr) {
        BlockHeader* next = curr->next;
        HeapArray<std::byte> allocation = std::move(curr->allocation);
        curr->~BlockHeader();
        if (mPool) {
            mPool->Return(std::move(allocation));
        }
        curr = next;
    }
}

void ArenaAllocator::AllocateNewBlock(size_t size, size_t alignment) {
    size_t minRequired = sizeof(BlockHeader) + alignment + size;
    size_t blockSize = std::max(mPool->GetBlockSize(), minRequired);

    HeapArray<std::byte> block = mPool->Allocate(blockSize);
    Span<std::byte> usableSlice = Span<std::byte>(block).subspan(sizeof(BlockHeader));
    std::byte* blockData = block.data();
    mHeadBlock = new (blockData) BlockHeader{std::move(block), mHeadBlock};
    mCurrentBlockRemaining = usableSlice;
}

void* ArenaAllocator::AllocateBytes(size_t size, size_t alignment) {
    DAWN_ASSERT(mPool != nullptr);
    if (size == 0) {
        return nullptr;
    }
    DAWN_ASSERT(IsPowerOfTwo(alignment));

    auto TryAlignAllocation =
        [size, alignment](Span<std::byte> span) -> std::optional<std::pair<std::byte*, size_t>> {
        if (span.size() < size) {
            return std::nullopt;
        }
        std::byte* ptr = AlignPtr(span.data(), alignment);
        size_t padding = static_cast<size_t>(ptr - span.data());
        if (span.size() < size + padding) {
            return std::nullopt;
        }
        return std::pair(ptr, padding);
    };

    auto alloc = TryAlignAllocation(mCurrentBlockRemaining);
    if (!alloc.has_value()) {
        AllocateNewBlock(size, alignment);
        alloc = TryAlignAllocation(mCurrentBlockRemaining);
    }

    auto [alignedPtr, padding] = *alloc;
    mCurrentBlockRemaining = mCurrentBlockRemaining.subspan(padding + size);
    return alignedPtr;
}

}  // namespace dawn
