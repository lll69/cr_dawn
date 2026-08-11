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

#include "src/utils/windows_with_undefs.h"

#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <utility>

#include "src/dawn/common/Constants.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/common/MutexProtected.h"
#include "src/dawn/common/SystemHandle.h"
#include "src/dawn/wire/InlineSharedMemoryManager.h"
#include "src/utils/span.h"

namespace dawn::wire {

class SharedMemoryManagerImpl_Win : public InlineSharedMemoryManager {
  public:
    SharedMemoryManagerImpl_Win() = default;

    ~SharedMemoryManagerImpl_Win() override {
        mState.Use([](auto state) {
            for (auto& [id, buffer] : state->buffers) {
                if (buffer.data.data() != nullptr) {
                    UnmapViewOfFile(buffer.data.data());
                }
                if (buffer.handle.IsValid()) {
                    buffer.handle.Close();
                }
            }
            state->buffers.clear();
        });
    }

    uint64_t CreateBuffer(size_t size) override {
        const uint64_t alignedSize = Align(static_cast<uint64_t>(size),
                                           kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment);
        HANDLE rawHandle = CreateFileMappingW(
            INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(alignedSize >> 32),
            static_cast<DWORD>(alignedSize & 0xFFFFFFFF), nullptr);
        if (rawHandle == nullptr) {
            return 0;
        }
        SystemHandle handle = SystemHandle::Acquire(rawHandle);

        void* pointer = MapViewOfFile(rawHandle, FILE_MAP_ALL_ACCESS, 0, 0, size);
        if (pointer == nullptr) {
            return 0;
        }

        return mState.Use([&](auto state) {
            uint64_t id = state->nextId++;
            state->buffers.emplace(
                id, Buffer{std::move(handle),
                           // SAFETY: The pointer is always valid and points to a memory region of
                           // at least `size` bytes.
                           DAWN_UNSAFE_BUFFERS(Span<uint8_t>{static_cast<uint8_t*>(pointer), size}),
                           1});
            return id;
        });
    }

    bool HasBuffer(uint64_t id) const override {
        return mState.ConstUse([&](auto state) { return state->buffers.contains(id); });
    }

    void AddBufferRef(uint64_t id) override {
        mState.Use([&](auto state) {
            auto it = state->buffers.find(id);
            if (it != state->buffers.end()) {
                ++it->second.refCount;
            }
        });
    }

    void ReleaseBuffer(uint64_t id) override {
        mState.Use([&](auto state) {
            auto it = state->buffers.find(id);
            if (it == state->buffers.end()) {
                return;
            }
            if (--it->second.refCount == 0) {
                UnmapViewOfFile(it->second.data.data());
                it->second.handle.Close();
                state->buffers.erase(it);
            }
        });
    }

    uint32_t GetBufferRef(uint64_t id) const override {
        return mState.ConstUse([&](auto state) -> uint32_t {
            auto it = state->buffers.find(id);
            if (it == state->buffers.end()) {
                return 0;
            }
            return it->second.refCount;
        });
    }

    std::span<uint8_t> GetBufferSpan(uint64_t id) const override {
        return mState.ConstUse([&](auto state) -> std::span<uint8_t> {
            auto it = state->buffers.find(id);
            if (it == state->buffers.end()) {
                return {};
            }
            return it->second.data;
        });
    }

    SystemHandle::Handle GetBufferHandle(uint64_t id) const override {
        return mState.ConstUse([&](auto state) {
            auto it = state->buffers.find(id);
            if (it == state->buffers.end()) {
                return SystemHandle::Handle();
            }
            return it->second.handle.Get();
        });
    }

  private:
    struct Buffer {
        SystemHandle handle;
        // TODO(526537224): Use RawSpan when available.
        Span<uint8_t> data;
        uint32_t refCount = 0;
    };

    struct State {
        std::unordered_map<uint64_t, Buffer> buffers;
        uint64_t nextId = 1;
    };
    MutexProtected<State> mState;
};

std::shared_ptr<InlineSharedMemoryManager> CreateInlineSharedMemoryManager() {
    return std::make_shared<SharedMemoryManagerImpl_Win>();
}

}  // namespace dawn::wire
