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

#ifndef SRC_DAWN_NATIVE_COMMANDBLOCKPOOL_H_
#define SRC_DAWN_NATIVE_COMMANDBLOCKPOOL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

#include "src/dawn/common/Math.h"
#include "src/dawn/common/MutexProtected.h"
#include "src/dawn/native/IntegerTypes.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"
#include "src/utils/heap_array.h"

namespace dawn::native {

// The lists of blocks CommandAllocator/CommandIterator use, and that CommandBlockPool
// allocates/recycles. Should not be used directly, only through those two classes.
using BlockDef = HeapArray<std::byte>;
using CommandBlocks = std::vector<BlockDef>;

// Recycles the fixed-size blocks that CommandAllocator uses to store commands, so that steady-
// state command recording (record -> submit -> destroy -> record) does not allocate and free
// block memory every time.
//
// Blocks are bucketed by size (bucket i holds blocks of size kMinBlockSize * 2^i), reused MRU,
// and evicted LRU by ExecutionSerial staleness once unused for mKeepWindow serials. Requests
// larger than kMaxBlockSize bypass the pool entirely: allocated and freed directly, unpooled.
//
// kMinBlockSize/kGrowthFactor/kMaxBlockSize are public so CommandAllocator's doubling schedule is
// defined directly in terms of them instead of declaring an independent, driftable copy.
class CommandBlockPool {
  public:
    static constexpr size_t kMinBlockSize = 4096;
    static constexpr size_t kGrowthFactor = 2;
    static constexpr size_t kMaxBuckets = 3;
    static constexpr size_t kMaxBlockSize = kMinBlockSize << (kMaxBuckets - 1);  // 16384
    static_assert(kGrowthFactor == 2, "kMaxBlockSize's shift assumes a growth factor of 2");

    CommandBlockPool() = default;
    ~CommandBlockPool() = default;

    CommandBlockPool(const CommandBlockPool&) = delete;
    CommandBlockPool& operator=(const CommandBlockPool&) = delete;

    // Returns a block of size >= minimumSize. If minimumSize <= kMaxBlockSize, reuses a pooled
    // block when available (rounding up to a bucket size) or allocates a bucket-sized one;
    // otherwise allocates directly at the exact requested size, unpooled.
    inline BlockDef Allocate(size_t minimumSize) {
        if (minimumSize > kMaxBlockSize) [[unlikely]] {
            // SAFETY: This is a pool allocation that will be initialized when it's suballocated,
            // same as CommandAllocator's own direct allocation path.
            return DAWN_UNSAFE_BUFFERS(BlockDef::Uninit(minimumSize));
        }

        const size_t firstBucket = CeilBucket(minimumSize);
        BlockDef found = mBuckets.Use([&](auto buckets) {
            for (size_t b = firstBucket; b < kMaxBuckets; b++) {
                if (!(*buckets)[b].empty()) {
                    BlockDef block = std::move((*buckets)[b].back().block);
                    (*buckets)[b].pop_back();  // back = most recently used
                    return block;
                }
            }
            return BlockDef();
        });
        if (found.data() != nullptr) {
            return found;
        }
        return DAWN_UNSAFE_BUFFERS(BlockDef::Uninit(BucketSize(firstBucket)));
    }

    // Takes ownership of all blocks. Blocks whose size() is <= kMaxBlockSize (and therefore, by
    // construction of Allocate, exactly a bucket size) are pooled, stamped with
    // lastSubmittedSerial; blocks larger than kMaxBlockSize are freed directly, unpooled.
    inline void Deallocate(CommandBlocks&& blocks, ExecutionSerial lastSubmittedSerial) {
        std::vector<BlockDef> toFree;  // freed outside the lock
        mBuckets.Use([&](auto buckets) {
            for (BlockDef& block : blocks) {
                if (block.size() > kMaxBlockSize) {
                    toFree.push_back(std::move(block));
                    continue;
                }
                (*buckets)[BucketIndex(block.size())].push_back(
                    {std::move(block), lastSubmittedSerial});
            }
        });
    }

    // Frees blocks not reused since `completedSerial - mKeepWindow`. Called from DeviceBase::Tick.
    inline void Tick(ExecutionSerial completedSerial) {
        std::vector<BlockDef> toFree;
        mBuckets.Use([&](auto buckets) {
            for (auto& bucket : *buckets) {
                while (!bucket.empty() &&
                       IsStale(bucket.front().lastUsedSerial, completedSerial, mKeepWindow)) {
                    toFree.push_back(std::move(bucket.front().block));
                    bucket.pop_front();  // front = coldest
                }
            }
        });
    }

    // Frees everything. Called from DeviceBase::ReduceMemoryUsage and device destruction.
    inline void Clear() {
        std::array<std::deque<Entry>, kMaxBuckets> dropped;
        mBuckets.Use([&](auto buckets) { dropped = std::move(*buckets); });
        // dropped destructs here, outside the lock. *buckets is left in its moved-from state,
        // which for std::array<std::deque<...>> is each deque emptied, not filled with garbage.
    }

    size_t GetPooledBlockCountForTesting() const {
        return mBuckets.Use([&](auto buckets) {
            size_t total = 0;
            for (auto& bucket : *buckets) {
                total += bucket.size();
            }
            return total;
        });
    }

    size_t GetPooledBlockCountForTesting(size_t minSize) const {
        if (minSize > kMaxBlockSize) {
            return 0;
        }
        size_t bucket = CeilBucket(minSize);
        return mBuckets.Use([&](auto buckets) { return (*buckets)[bucket].size(); });
    }

    void SetKeepWindowForTesting(uint64_t window) { mKeepWindow = window; }

  private:
    static constexpr uint64_t kDefaultKeepWindow = 60;  // serials

    static constexpr size_t BucketSize(size_t index) { return kMinBlockSize * Pow2(index); }

    // Smallest bucket index whose size is >= size.
    static size_t CeilBucket(size_t size) {
        DAWN_ASSERT(size <= kMaxBlockSize);
        if (size <= kMinBlockSize) {
            return 0;
        }
        return Log2Ceil(static_cast<uint64_t>((size + kMinBlockSize - 1) / kMinBlockSize));
    }

    static size_t BucketIndex(size_t size) {
        DAWN_CHECK(size >= kMinBlockSize && size <= kMaxBlockSize);
        DAWN_CHECK(size % kMinBlockSize == 0);
        size_t factor = size / kMinBlockSize;
        DAWN_CHECK(IsPowerOfTwo(factor));
        return Log2(static_cast<uint64_t>(factor));
    }

    static bool IsStale(ExecutionSerial lastUsedSerial,
                        ExecutionSerial completedSerial,
                        uint64_t keepWindow) {
        return static_cast<uint64_t>(lastUsedSerial) + keepWindow <
               static_cast<uint64_t>(completedSerial);
    }

    struct Entry {
        BlockDef block;
        ExecutionSerial lastUsedSerial;
    };
    // Each deque is LRU-ordered: back = most recently used, front = coldest.
    MutexProtected<std::array<std::deque<Entry>, kMaxBuckets>> mBuckets;
    uint64_t mKeepWindow = kDefaultKeepWindow;
};

}  // namespace dawn::native

#endif  // SRC_DAWN_NATIVE_COMMANDBLOCKPOOL_H_
