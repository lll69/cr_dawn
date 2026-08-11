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

#include "src/dawn/wire/InlineSharedMemoryManager.h"

#include <memory>
#include <span>
#include <utility>

#include "src/dawn/common/Ref.h"

namespace dawn::wire {

SharedMemory::SharedMemory(SystemHandle handle, std::span<std::byte> data)
    : mHandle(std::move(handle)), mData(data) {}

SharedMemory::~SharedMemory() {
    detail::UnmapShmem(mData);
}

InlineSharedMemoryManager::InlineSharedMemoryManager() = default;
InlineSharedMemoryManager::~InlineSharedMemoryManager() = default;

Ref<SharedMemory> InlineSharedMemoryManager::CreateBuffer(size_t size) {
    std::span<std::byte> data;
    SystemHandle handle = detail::CreateShmem(size, &data);
    if (!handle.IsValid()) {
        return nullptr;
    }
    return AcquireRef(new SharedMemory(std::move(handle), data));
}

SharedMemoryID InlineSharedMemoryManager::PutOnWireAndGetID(SharedMemory* memory) {
    return mState.Use([&](auto state) {
        SharedMemoryID id = state->nextId++;
        state->onWire.emplace(id, memory);
        return id;
    });
}

Ref<SharedMemory> InlineSharedMemoryManager::AcquireFromWire(SharedMemoryID id) {
    return mState.Use([&](auto state) -> Ref<SharedMemory> {
        auto it = state->onWire.find(id);
        if (it == state->onWire.end()) {
            return nullptr;
        }
        Ref<SharedMemory> memory = std::move(it->second);
        state->onWire.erase(it);
        return memory;
    });
}

std::shared_ptr<InlineSharedMemoryManager> CreateInlineSharedMemoryManager() {
    return std::make_shared<InlineSharedMemoryManager>();
}

}  // namespace dawn::wire
