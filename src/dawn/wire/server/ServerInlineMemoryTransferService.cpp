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
    class MemoryHandleWithTransferBuffer : public MemoryHandle {
      public:
        bool UseTransferBuffer() const override { return true; }

        MemoryHandleWithTransferBuffer(
            std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager,
            const TransferBufferHandle& handle)
            : mSharedMemoryManager(std::move(sharedMemoryManager)), mHandle(handle) {
            // Keep the buffer alive on the server side even if the wire client destroys it.
            [[maybe_unused]] uint32_t refCount = mSharedMemoryManager->GetBufferRef(mHandle.id);
            DAWN_ASSERT(refCount == 1u || refCount == 2u);
        }

        ~MemoryHandleWithTransferBuffer() override {
            if (mSharedBufferMemory != nullptr) {
                mProcs->sharedBufferMemoryRelease(mSharedBufferMemory);
            }
            mSharedMemoryManager->ReleaseBuffer(mHandle.id);
        }

        // Nothing needs to be serialized as the buffer memory is directly shared with the client.
        size_t GetSerializeDataUpdateSize(size_t offset, size_t size) const override { return 0; }

        void SerializeDataUpdate(std::span<volatile std::byte> serializeData,
                                 size_t offset,
                                 size_t size,
                                 std::span<const std::byte> data) const override {}

        bool DeserializeDataUpdate(std::span<const std::byte> deserializeData,
                                   size_t offset,
                                   size_t size,
                                   std::span<std::byte> target) override {
            return true;
        }

        WGPUBuffer TryWrapInBuffer(const DawnProcTable* procs,
                                   WGPUDevice device,
                                   const WGPUBufferDescriptor* descriptor) override {
            WGPUSharedBufferMemoryFromWindowsHandleDescriptor windowsHandleDesc = {};
            windowsHandleDesc.chain.sType = WGPUSType_SharedBufferMemoryFromWindowsHandleDescriptor;
            windowsHandleDesc.handle = mSharedMemoryManager->GetBufferHandle(mHandle.id);
            windowsHandleDesc.size = Align(static_cast<uint64_t>(mHandle.size),
                                           kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment);

            WGPUSharedBufferMemoryDescriptor desc = {};
            desc.nextInChain = &windowsHandleDesc.chain;

            mProcs = procs;
            mSharedBufferMemory = procs->deviceImportSharedBufferMemory(device, &desc);
            if (mSharedBufferMemory == nullptr) {
                return nullptr;
            }

            WGPUBuffer buffer =
                procs->sharedBufferMemoryCreateBuffer(mSharedBufferMemory, descriptor);
            if (buffer == nullptr) {
                return nullptr;
            }

            WGPUSharedBufferMemoryBeginAccessDescriptor beginAccessDesc = {};
            beginAccessDesc.initialized = true;
            beginAccessDesc.fenceCount = 0;
            if (procs->sharedBufferMemoryBeginAccess(mSharedBufferMemory, buffer,
                                                     &beginAccessDesc) != WGPUStatus_Success) {
                procs->bufferRelease(buffer);
                return nullptr;
            }

            return buffer;
        }

      private:
        std::shared_ptr<InlineSharedMemoryManager> mSharedMemoryManager;
        TransferBufferHandle mHandle;
        WGPUSharedBufferMemory mSharedBufferMemory = nullptr;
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
        if (creationData.size() < sizeof(MemoryHandleType)) {
            return nullptr;
        }
        MemoryHandleType type = {};
        std::ranges::copy(creationData.subspan(0, sizeof(MemoryHandleType)),
                          std::as_writable_bytes(std::span<MemoryHandleType, 1>(&type, 1)).begin());
        switch (type) {
            case MemoryHandleType::kStagingData:
                return std::make_unique<MemoryHandleImpl>();
            case MemoryHandleType::kTransferBuffer:
#if DAWN_PLATFORM_IS(WINDOWS)
                auto payload = creationData.subspan(sizeof(MemoryHandleType));
                if (mSharedMemoryManager != nullptr &&
                    payload.size() == sizeof(TransferBufferHandle)) {
                    TransferBufferHandle handle;
                    std::ranges::copy(
                        payload.subspan(0, sizeof(TransferBufferHandle)),
                        std::as_writable_bytes(std::span<TransferBufferHandle, 1>(&handle, 1))
                            .begin());
                    if (mSharedMemoryManager->HasBuffer(handle.id)) {
                        return std::make_unique<MemoryHandleWithTransferBuffer>(
                            mSharedMemoryManager, handle);
                    }
                }
#endif
                return nullptr;
        }
        return nullptr;
    }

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
