// Copyright 2021 The Dawn & Tint Authors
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

#include "dawn/wire/Wire.h"

#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

#include "src/utils/platform.h"

#if DAWN_PLATFORM_IS(WINDOWS)
#include "src/utils/windows_with_undefs.h"

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/Constants.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/common/SystemHandle.h"
#endif

namespace dawn::wire {

CommandSerializer::CommandSerializer() = default;
CommandSerializer::~CommandSerializer() = default;

void CommandSerializer::OnSerializeError() {}

CommandHandler::CommandHandler() = default;
CommandHandler::~CommandHandler() = default;

TransferBufferManager::TransferBufferManager() = default;
TransferBufferManager::~TransferBufferManager() = default;

#if DAWN_PLATFORM_IS(WINDOWS)

namespace {

// Manages a set of transfer buffers backed by Windows shared memory file mappings. Each buffer is
// identified by an id and is reference counted. The buffers are stored in a map that is protected
// by a mutex so that the manager can be used from multiple threads.
class TransferBufferManagerImpl final : public TransferBufferManager {
  public:
    TransferBufferManagerImpl() = default;

    ~TransferBufferManagerImpl() override {
        std::lock_guard<std::mutex> lock(mMutex);
        for (auto& [id, buffer] : mBuffers) {
            if (buffer.pointer != nullptr) {
                UnmapViewOfFile(buffer.pointer);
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
        dawn::utils::SystemHandle handle = dawn::utils::SystemHandle::Acquire(rawHandle);

        void* pointer = MapViewOfFile(rawHandle, FILE_MAP_ALL_ACCESS, 0, 0, size);
        if (pointer == nullptr) {
            return 0;
        }

        std::lock_guard<std::mutex> lock(mMutex);
        const uint64_t id = mNextId++;
        mBuffers.emplace(id, Buffer{std::move(handle), static_cast<uint8_t*>(pointer), size, 1});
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
            it->second.refCount++;
        }
    }

    uint32_t GetBufferRef(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it != mBuffers.end()) {
            return it->second.refCount;
        }
        return 0;
    }

    void ReleaseBuffer(uint64_t id) override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return;
        }
        DAWN_ASSERT(it->second.refCount > 0);
        it->second.refCount--;
        if (it->second.refCount == 0) {
            if (it->second.pointer != nullptr) {
                UnmapViewOfFile(it->second.pointer);
            }
            mBuffers.erase(it);
        }
    }

    std::span<uint8_t> GetBufferPointer(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return {};
        }
        return std::span<uint8_t>(it->second.pointer.get(), it->second.size);
    }

    size_t GetBufferSize(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return 0;
        }
        return it->second.size;
    }

    void* GeBufferHandle(uint64_t id) const override {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mBuffers.find(id);
        if (it == mBuffers.end()) {
            return nullptr;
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

}  // anonymous namespace

std::shared_ptr<TransferBufferManager> CreateTransferBufferManager() {
    return std::make_shared<TransferBufferManagerImpl>();
}

#else

namespace {

class NullTransferBufferManager final : public TransferBufferManager {
  public:
    uint64_t CreateBuffer(size_t) override { return 0; }
    bool HasBuffer(uint64_t) const override { return false; }
    void AddBufferRef(uint64_t) override {}
    void ReleaseBuffer(uint64_t) override {}
    uint32_t GetBufferRef(uint64_t) const override { return 0; }
    std::span<uint8_t> GetBufferPointer(uint64_t) const override { return {}; }
    size_t GetBufferSize(uint64_t) const override { return 0; }
    void* GeBufferHandle(uint64_t) const override { return nullptr; }
};

}  // anonymous namespace

std::shared_ptr<TransferBufferManager> CreateTransferBufferManager() {
    return std::make_shared<NullTransferBufferManager>();
}

#endif  // DAWN_PLATFORM_IS(WINDOWS)

}  // namespace dawn::wire
