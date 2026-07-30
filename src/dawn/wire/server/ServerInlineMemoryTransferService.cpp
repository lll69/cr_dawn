// Copyright 2019 The Dawn & Tint Authors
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

#include <cstdint>
#include <cstring>
#include <memory>

#include "dawn/wire/WireServer.h"
#include "src/dawn/wire/server/Server.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"
#include "src/utils/platform.h"

#if DAWN_PLATFORM_IS(WINDOWS)
#include "src/utils/windows_with_undefs.h"
#endif

namespace dawn::wire::server {

class InlineMemoryTransferService : public MemoryTransferService {
  public:
    class MemoryHandleImpl : public MemoryHandle {
      public:
        MemoryHandleImpl() {}
        ~MemoryHandleImpl() override = default;

        size_t GetSerializeDataUpdateSize(size_t offset, size_t size) const override {
            return size;
        }

        void SerializeDataUpdate(std::span<volatile std::byte> serializeData,
                                 size_t offset,
                                 size_t size,
                                 std::span<const std::byte> data) const override {
            DAWN_ASSERT(serializeData.size() == GetSerializeDataUpdateSize(offset, size));
            DAWN_ASSERT(data.size() == size);
            DAWN_ASSERT(serializeData.size() >= data.size());
            std::ranges::copy(data, serializeData.begin());
        }

        bool DeserializeDataUpdate(std::span<const std::byte> deserializeData,
                                   size_t offset,
                                   size_t size,
                                   std::span<std::byte> target) override {
            DAWN_ASSERT(target.size() == size);
            if (size > deserializeData.size()) {
                return false;
            }
            std::ranges::copy(deserializeData.subspan(0, size), target.begin());
            return true;
        }
    };

#if DAWN_PLATFORM_IS(WINDOWS)
    // TransferBuffer that owns the shared file mapping handle duplicated by the client into this
    // process and imports it as a WGPUSharedBufferMemory for zero-copy access on the server.
    class TransferBufferImpl : public TransferBuffer {
      public:
        TransferBufferImpl(HANDLE sharedMemoryHandle, uint64_t size)
            : mSharedMemoryHandle(sharedMemoryHandle), mSize(size) {}

        ~TransferBufferImpl() override { Release(); }

        void Release() override {
            if (mSharedMemoryHandle != nullptr) {
                CloseHandle(mSharedMemoryHandle);
                mSharedMemoryHandle = nullptr;
            }
        }

        bool IsEmpty() const override { return mSharedMemoryHandle == nullptr; }

        WGPUSharedBufferMemory CreateSharedBufferMemory(const DawnProcTable* procs,
                                                        WGPUDevice device) override {
            if (mSharedMemoryHandle == nullptr) {
                return nullptr;
            }

            WGPUSharedBufferMemoryFromWindowsHandleDescriptor handleDesc = {};
            handleDesc.chain.sType = WGPUSType_SharedBufferMemoryFromWindowsHandleDescriptor;
            handleDesc.handle = mSharedMemoryHandle.get();
            handleDesc.size = Align(mSize, kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment);

            WGPUSharedBufferMemoryDescriptor desc = {};
            desc.nextInChain = &handleDesc.chain;
            return procs->deviceImportSharedBufferMemory(device, &desc);
        }

      private:
        raw_ptr<void> mSharedMemoryHandle = nullptr;
        uint64_t mSize = 0;
    };
#endif  // DAWN_PLATFORM_IS(WINDOWS)

    InlineMemoryTransferService() {}
    ~InlineMemoryTransferService() override = default;

    std::unique_ptr<MemoryHandle> DeserializeMemoryHandle(
        std::span<const std::byte> creationData) override {
        if (!creationData.empty()) {
            return nullptr;
        }
        return std::make_unique<MemoryHandleImpl>();
    }

#if DAWN_PLATFORM_IS(WINDOWS)
    std::unique_ptr<TransferBuffer> DeserializeTransferBuffer(
        std::span<const std::byte> deserializeData,
        size_t bufferSize) override {
        if (deserializeData.size() != sizeof(HANDLE)) {
            return {};
        }

        HANDLE sharedMemoryHandle = nullptr;
        auto dst = std::as_writable_bytes(std::span{&sharedMemoryHandle, 1});
        std::ranges::copy(deserializeData, dst.begin());
        if (sharedMemoryHandle == nullptr) {
            return {};
        }

        return std::make_unique<TransferBufferImpl>(sharedMemoryHandle, bufferSize);
    }
#endif  // DAWN_PLATFORM_IS(WINDOWS)
};

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService() {
    return std::make_unique<InlineMemoryTransferService>();
}

}  // namespace dawn::wire::server
