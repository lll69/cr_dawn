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

#include <cstring>
#include <memory>
#include <utility>

#include "dawn/wire/WireServer.h"
#include "src/dawn/wire/InlineSharedMemoryManager.h"
#include "src/dawn/wire/server/Server.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"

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
    class TransferBufferImpl : public TransferBuffer {
      public:
        TransferBufferImpl(std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager,
                           const TransferBufferHandle& handle,
                           const DawnProcTable* procs,
                           WGPUDevice device)
            : mSharedMemoryManager(std::move(sharedMemoryManager)), mHandle(handle) {
            // The TransferBuffer keeps the buffer alive on the server side even if the wire client
            // destroys it.
            [[maybe_unused]] uint32_t refCount = mSharedMemoryManager->GetBufferRef(mHandle.id);
            DAWN_ASSERT(refCount == 1u || refCount == 2u);
            mSharedBufferMemory = CreateSharedBufferMemory(procs, device);
        }

        ~TransferBufferImpl() override {
            if (mSharedBufferMemory != nullptr) {
                mProcs->sharedBufferMemoryRelease(mSharedBufferMemory);
            }
            mSharedMemoryManager->ReleaseBuffer(mHandle.id);
        }

      private:
        WGPUSharedBufferMemory CreateSharedBufferMemory(const DawnProcTable* procs,
                                                        WGPUDevice device) {
            WGPUSharedBufferMemoryFromWindowsHandleDescriptor windowsHandleDesc = {};
            windowsHandleDesc.chain.sType = WGPUSType_SharedBufferMemoryFromWindowsHandleDescriptor;
            windowsHandleDesc.handle = mSharedMemoryManager->GetBufferHandle(mHandle.id);
            windowsHandleDesc.size = Align(static_cast<uint64_t>(mHandle.size),
                                           kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment);

            WGPUSharedBufferMemoryDescriptor desc = {};
            desc.nextInChain = &windowsHandleDesc.chain;

            mProcs = procs;
            return procs->deviceImportSharedBufferMemory(device, &desc);
        }

        std::shared_ptr<InlineSharedMemoryManager> mSharedMemoryManager;
        TransferBufferHandle mHandle;
        raw_ptr<const DawnProcTable> mProcs = nullptr;
    };
#endif  // DAWN_PLATFORM_IS(WINDOWS)

    InlineMemoryTransferService() {}
    explicit InlineMemoryTransferService(
        std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager)
        : mSharedMemoryManager(std::move(sharedMemoryManager)) {}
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
        size_t bufferSize,
        const DawnProcTable* procs,
        WGPUDevice device) override {
        if (mSharedMemoryManager == nullptr) {
            return nullptr;
        }
        if (deserializeData.size() < sizeof(TransferBufferHandle)) {
            return nullptr;
        }

        TransferBufferHandle handle;
        std::ranges::copy(
            deserializeData.subspan(0, sizeof(TransferBufferHandle)),
            std::as_writable_bytes(std::span<TransferBufferHandle, 1>(&handle, 1)).begin());

        if (!mSharedMemoryManager->HasBuffer(handle.id)) {
            return nullptr;
        }

        return std::make_unique<TransferBufferImpl>(mSharedMemoryManager, handle, procs, device);
    }
#endif  // DAWN_PLATFORM_IS(WINDOWS)

  private:
    std::shared_ptr<InlineSharedMemoryManager> mSharedMemoryManager;
};

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService() {
    return std::make_unique<InlineMemoryTransferService>();
}

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService(
    std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager) {
    return std::make_unique<InlineMemoryTransferService>(std::move(sharedMemoryManager));
}

}  // namespace dawn::wire::server
