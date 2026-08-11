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

#ifndef SRC_DAWN_WIRE_INLINESHAREDMEMORYMANAGER_H_
#define SRC_DAWN_WIRE_INLINESHAREDMEMORYMANAGER_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "absl/container/flat_hash_map.h"
#include "dawn/wire/dawn_wire_export.h"
#include "src/dawn/common/MutexProtected.h"
#include "src/dawn/common/Ref.h"
#include "src/dawn/common/RefCounted.h"
#include "src/dawn/common/SystemHandle.h"
#include "src/utils/typed_integer.h"

namespace dawn::wire {

// Identifies a SharedMemory reference while it is in transit over the wire.
using SharedMemoryID = TypedInteger<struct SharedMemoryIDT, uint64_t>;

// A ref-counted handle to a platform-specific shared memory allocation. The mapping is torn down in
// the destructor, so holders of a Ref never need manual reference counting or locking.
class SharedMemory : public RefCounted {
  public:
    SharedMemory(SystemHandle handle, std::span<std::byte> data);

    // The mapped memory of the allocation.
    std::span<std::byte> GetSpan() const { return mData; }

    // The underlying OS handle of the allocation.
    SystemHandle::Handle GetHandle() const { return mHandle.Get(); }

  protected:
    ~SharedMemory() override;

  private:
    SystemHandle mHandle;
    std::span<std::byte> mData;
};

// Creates shared memory allocations and brokers transferring references to them across the wire.
// The tracking logic is platform-independent; only the underlying allocation (detail::CreateShmem)
// and teardown (detail::UnmapShmem) are OS-specific.
class InlineSharedMemoryManager {
  public:
    InlineSharedMemoryManager();
    ~InlineSharedMemoryManager();

    // Creates a new shared memory allocation of at least `size` bytes. Returns nullptr on failure.
    Ref<SharedMemory> CreateBuffer(size_t size);

    // Stores a reference to `memory` so it stays alive while it is in transit over the wire, and
    // returns the ID used to reacquire it on the receiving side.
    SharedMemoryID PutOnWireAndGetID(SharedMemory* memory);

    // Transfers ownership of the shared memory previously put on the wire under `id` back to the
    // caller, removing it from the in-transit set. Returns nullptr if `id` is unknown.
    Ref<SharedMemory> AcquireFromWire(SharedMemoryID id);

  private:
    struct State {
        absl::flat_hash_map<SharedMemoryID, Ref<SharedMemory>> onWire;
        SharedMemoryID nextId{1u};
    };
    MutexProtected<State> mState;
};

std::shared_ptr<InlineSharedMemoryManager> CreateInlineSharedMemoryManager();

namespace detail {

// Platform-specific. Allocates shared memory of at least `size` bytes and maps it into `*data`.
// Returns the OS handle for the allocation, or an invalid handle on failure (leaving `*data`
// empty).
SystemHandle CreateShmem(size_t size, std::span<std::byte>* data);

// Platform-specific. Unmaps memory previously mapped by CreateShmem.
void UnmapShmem(std::span<std::byte> data);

}  // namespace detail

}  // namespace dawn::wire

#endif  // SRC_DAWN_WIRE_INLINESHAREDMEMORYMANAGER_H_
