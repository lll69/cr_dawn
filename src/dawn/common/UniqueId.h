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

#ifndef SRC_DAWN_COMMON_UNIQUEID_H_
#define SRC_DAWN_COMMON_UNIQUEID_H_

#include <atomic>
#include <cstdint>
#include <utility>

#include "src/utils/assert.h"
#include "src/utils/non_copyable.h"
#include "src/utils/typed_integer.h"

namespace dawn {

// 0 is reserved for "invalid / nothing".
using UniqueIdType = TypedInteger<struct UniqueIdTag, uint64_t>;

// A monotonic, never-reused identity, seeded from a shared atomic counter. Useful for caching
// "which object is currently bound" as a plain comparable/hashable value instead of a pointer or
// a ref, so that redundant-state-change checks don't need to keep the referenced object alive.
class UniqueId : NonCopyable {
  public:
    // Default-constructed: invalid, id() == 0.
    UniqueId() = default;

    explicit UniqueId(std::atomic<uint64_t>& seeder)
        : mId(UniqueIdType(seeder.fetch_add(1, std::memory_order_relaxed) + 1)) {
        DAWN_CHECK(mId != UniqueIdType(0u));
    }

    // Moved-from object becomes invalid again, preserving "id() != 0 => exactly one owner".
    UniqueId(UniqueId&& other) : mId(std::exchange(other.mId, UniqueIdType(0u))) {}
    UniqueId& operator=(UniqueId&& other) {
        mId = std::exchange(other.mId, UniqueIdType(0u));
        return *this;
    }

    UniqueIdType GetUniqueId() const { return mId; }
    bool IsValidId() const { return mId != UniqueIdType(0u); }

  private:
    UniqueIdType mId;
};

}  // namespace dawn

#endif  // SRC_DAWN_COMMON_UNIQUEID_H_
