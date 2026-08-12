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
#include <new>
#include <utility>

#include "dawn/wire/WireClient.h"
#include "src/dawn/wire/InlineSharedMemoryManager.h"
#include "src/dawn/wire/client/Client.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"
#include "src/utils/heap_array.h"
#include "src/utils/numeric.h"

namespace dawn::wire::client {

class InlineMemoryTransferService : public MemoryTransferService {
    class MemoryHandleImpl : public MemoryHandle {
      public:
        explicit MemoryHandleImpl(HeapArray<std::byte> stagingData)
            : mStagingData(std::move(stagingData)) {
            DAWN_ASSERT(mStagingData);
        }

        ~MemoryHandleImpl() override = default;

        size_t GetSerializeCreateSize() const override { return sizeof(MemoryHandleType); }
        void SerializeCreate(std::span<volatile std::byte> serializeSpace) const override {
            DAWN_ASSERT(serializeSpace.size() == GetSerializeCreateSize());
            MemoryHandleType type = MemoryHandleType::kStagingData;
            auto typeBytes = std::as_bytes(std::span<const MemoryHandleType, 1>(&type, 1));
            for (size_t i = 0; i < typeBytes.size(); ++i) {
                serializeSpace[i] = typeBytes[i];
            }
        }

        std::span<std::byte> GetData() const override { return mStagingData; }

        size_t GetSerializeDataUpdateSize(size_t offset, size_t size) const override {
            DAWN_ASSERT(offset <= mStagingData.size());
            DAWN_ASSERT(size <= mStagingData.size() - offset);
            return size;
        }

        void SerializeDataUpdate(std::span<volatile std::byte> serializeData,
                                 size_t offset,
                                 size_t size) const override {
            DAWN_ASSERT(serializeData.size() == GetSerializeDataUpdateSize(offset, size));
            DAWN_ASSERT(offset <= mStagingData.size());
            DAWN_ASSERT(size <= mStagingData.size() - offset);

            auto src = GetData().subspan(offset, serializeData.size());
            std::ranges::copy(src, serializeData.begin());
        }

        bool DeserializeDataUpdate(std::span<const std::byte> deserializeData,
                                   size_t offset,
                                   size_t size) override {
            if (offset > mStagingData.size() ||
                deserializeData.size() > mStagingData.size() - offset) {
                return false;
            }

            std::ranges::copy(deserializeData, GetData().begin() + sign_cast(offset));
            return true;
        }

        // Return false as `mStagingData` is not shared with the inline memory transfer service in
        // wire server.
        bool IsDataSharedWithServer() const override { return false; }

      private:
        HeapArray<std::byte> mStagingData;
    };

    // A memory handle backed by a shared transfer buffer. The buffer memory is directly shared with
    // the server, so data updates don't need to be serialized; only the TransferBufferHandle
    // identifying the buffer is serialized on creation.
    class MemoryHandleWithTransferBuffer : public MemoryHandle {
      public:
        MemoryHandleWithTransferBuffer(
            std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager,
            uint64_t bufferId)
            : mSharedMemoryManager(std::move(sharedMemoryManager)),
              mBufferId(bufferId),
              mSize(mSharedMemoryManager->GetBufferSize(bufferId)) {}

        ~MemoryHandleWithTransferBuffer() override {
            mSharedMemoryManager->ReleaseBuffer(mBufferId);
        }

        size_t GetSerializeCreateSize() const override {
            return sizeof(MemoryHandleType) + sizeof(TransferBufferHandle);
        }
        void SerializeCreate(std::span<volatile std::byte> serializeSpace) const override {
            DAWN_ASSERT(serializeSpace.size() == GetSerializeCreateSize());
            MemoryHandleType type = MemoryHandleType::kTransferBuffer;
            auto typeBytes = std::as_bytes(std::span<const MemoryHandleType, 1>(&type, 1));
            for (size_t i = 0; i < typeBytes.size(); ++i) {
                serializeSpace[i] = typeBytes[i];
            }
            TransferBufferHandle handle{mBufferId, mSize};
            auto handleBytes = std::as_bytes(std::span<const TransferBufferHandle, 1>(&handle, 1));
            for (size_t i = 0; i < handleBytes.size(); ++i) {
                serializeSpace[sizeof(MemoryHandleType) + i] = handleBytes[i];
            }
            mSharedMemoryManager->AddBufferRef(mBufferId);
        }

        std::span<std::byte> GetData() const override {
            return std::as_writable_bytes(mSharedMemoryManager->GetBufferPointer(mBufferId));
        }

        size_t GetSerializeDataUpdateSize(size_t offset, size_t size) const override { return 0; }
        void SerializeDataUpdate(std::span<volatile std::byte> serializeData,
                                 size_t offset,
                                 size_t size) const override {
            DAWN_ASSERT(serializeData.size() == GetSerializeDataUpdateSize(offset, size));
        }

        bool DeserializeDataUpdate(std::span<const std::byte> deserializeData,
                                   size_t offset,
                                   size_t size) override {
            return deserializeData.empty();
        }

      private:
        std::shared_ptr<InlineSharedMemoryManager> mSharedMemoryManager;
        uint64_t mBufferId;
        size_t mSize;
    };

  public:
    InlineMemoryTransferService() {}
    explicit InlineMemoryTransferService(
        std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager)
        : mSharedMemoryManager(std::move(sharedMemoryManager)) {}
    ~InlineMemoryTransferService() override = default;

    std::unique_ptr<MemoryHandle> CreateMemoryHandle(size_t size, MemoryHandleType type) override {
        auto stagingData = HeapArray<std::byte>(size, std::nothrow);
        if (!stagingData) {
            return nullptr;
        }

        switch (type) {
            case MemoryHandleType::kStagingData:
                return std::make_unique<MemoryHandleImpl>(std::move(stagingData));
            case MemoryHandleType::kTransferBuffer: {
                uint64_t bufferId = mSharedMemoryManager->CreateBuffer(size);
                if (bufferId == 0) {
                    return {};
                }
                return std::make_unique<MemoryHandleWithTransferBuffer>(mSharedMemoryManager,
                                                                        bufferId);
            }
            default:
                DAWN_UNREACHABLE();
                return {};
        }
    }

    std::shared_ptr<InlineSharedMemoryManager> mSharedMemoryManager;
};

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService() {
    return std::make_unique<InlineMemoryTransferService>();
}

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService(
    std::shared_ptr<InlineSharedMemoryManager> sharedMemoryManager) {
    return std::make_unique<InlineMemoryTransferService>(std::move(sharedMemoryManager));
}

}  // namespace dawn::wire::client
