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

#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <unordered_map>
#include <utility>

#include "src/utils/platform.h"

#if DAWN_PLATFORM_IS(WINDOWS)
#include "src/utils/windows_with_undefs.h"

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/Constants.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/common/SystemHandle.h"
#endif  // DAWN_PLATFORM_IS(WINDOWS)

namespace dawn::wire {

InlineSharedMemoryManager::InlineSharedMemoryManager() = default;
InlineSharedMemoryManager::~InlineSharedMemoryManager() = default;

#if DAWN_PLATFORM_IS(WINDOWS)

class SharedMemoryManagerImpl_Win : public InlineSharedMemoryManager {
  public:
    SharedMemoryManagerImpl_Win() = default;

    ~SharedMemoryManagerImpl_Win() override {
        std::lock_guard<std::mutex> lock(mMutex);
        for (auto& [id, buffer] : mBuffers) {
            if (buffer.pointer != nullptr) {
                UnmapViewOfFile(buffer.pointer);
            }
            if (buffer.handle.IsValid()) {
                buffer.handle.Close();
            }
        }
        mBuffers.clear();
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

        uint64_t id = 0;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            id = mNextId++;
            mBuffers.emplace(id,
                             Buffer{std::move(handle), static_cast<uint8_t*>(pointer), size, 1});
        }
        return id;
    }

    bool HasBuffer(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        return mBuffers.contains(id);
    }

    void AddBufferRef(uint64_t id) override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it != mBuffers.end()) {
            ++it->second.refCount;
        }
    }

    void ReleaseBuffer(uint64_t id) override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return;
        }
        if (--it->second.refCount == 0) {
            UnmapViewOfFile(it->second.pointer.get());
            it->second.handle.Close();
            mBuffers.erase(it);
        }
    }

    uint32_t GetBufferRef(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return 0;
        }
        return it->second.refCount;
    }

    std::span<uint8_t> GetBufferPointer(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return {};
        }
        return {it->second.pointer.get(), it->second.size};
    }

    size_t GetBufferSize(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return 0;
        }
        return it->second.size;
    }

    SystemHandle::Handle GetBufferHandle(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return SystemHandle::Handle();
        }
        return it->second.handle.Get();
    }

  private:
    struct Buffer {
        SystemHandle handle;
        raw_ptr<uint8_t> pointer = nullptr;
        size_t size = 0;
        uint32_t refCount = 0;
    };

    mutable std::mutex mMutex;
    std::unordered_map<uint64_t, Buffer> mBuffers;
    uint64_t mNextId = 1;
};

#endif  // DAWN_PLATFORM_IS(WINDOWS)

class NullSharedMemoryManager : public InlineSharedMemoryManager {
  public:
    NullSharedMemoryManager() = default;
    ~NullSharedMemoryManager() override = default;

    uint64_t CreateBuffer(size_t) override { return 0; }
    bool HasBuffer(uint64_t) const override { return false; }
    void AddBufferRef(uint64_t) override {}
    void ReleaseBuffer(uint64_t) override {}
    uint32_t GetBufferRef(uint64_t) const override { return 0; }
    std::span<uint8_t> GetBufferPointer(uint64_t) const override { return {}; }
    size_t GetBufferSize(uint64_t) const override { return 0; }
    SystemHandle::Handle GetBufferHandle(uint64_t) const override { return SystemHandle::Handle(); }
};

std::shared_ptr<InlineSharedMemoryManager> CreateInlineSharedMemoryManager() {
#if DAWN_PLATFORM_IS(WINDOWS)
    return std::make_shared<SharedMemoryManagerImpl_Win>();
#else
    return std::make_shared<NullSharedMemoryManager>();
#endif
}

}  // namespace dawn::wire
