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
#include "src/dawn/common/Constants.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/wire/client/Client.h"
#include "src/utils/assert.h"
#include "src/utils/compiler.h"
#include "src/utils/heap_array.h"
#include "src/utils/numeric.h"
#include "src/utils/platform.h"

#if DAWN_PLATFORM_IS(WINDOWS)
#include "src/utils/windows_with_undefs.h"
#endif

namespace dawn::wire::client {

class InlineMemoryTransferService : public MemoryTransferService {
    class MemoryHandleImpl : public MemoryHandle {
      public:
        explicit MemoryHandleImpl(HeapArray<std::byte> stagingData)
            : mStagingData(std::move(stagingData)) {
            DAWN_ASSERT(mStagingData);
        }

        ~MemoryHandleImpl() override = default;

        size_t GetSerializeCreateSize() const override { return 0; }
        void SerializeCreate(std::span<volatile std::byte> serializeSpace) const override {
            DAWN_ASSERT(serializeSpace.size() == GetSerializeCreateSize());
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

      private:
        HeapArray<std::byte> mStagingData;
    };

#if DAWN_PLATFORM_IS(WINDOWS)
    // TransferBuffer backed by a Windows shared file mapping created with CreateFileMappingA. The
    // handle is shareable with the server so it can open the same memory (e.g. via D3D12's
    // OpenExistingHeapFromFileMapping), which requires the size to be aligned to
    // kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment.
    class TransferBufferImpl : public TransferBuffer {
      public:
        TransferBufferImpl(HANDLE sharedMemoryHandle, void* mappedPointer, size_t size)
            : mSharedMemoryHandle(sharedMemoryHandle),
              mMappedSpan(std::span<std::byte>(static_cast<std::byte*>(mappedPointer), size)) {}

        ~TransferBufferImpl() override { Release(); }

        void Release() override {
            if (mMappedSpan.data() != nullptr) {
                UnmapViewOfFile(mMappedSpan.data());
                mMappedSpan = {};
            }
            if (mSharedMemoryHandle != nullptr) {
                CloseHandle(mSharedMemoryHandle);
                mSharedMemoryHandle = nullptr;
            }
        }

        size_t SerializeCreateSize() const override { return sizeof(HANDLE); }

        void SerializeCreate(std::span<volatile std::byte> serializeSpace) const override {
            DAWN_ASSERT(serializeSpace.size() == SerializeCreateSize());
            HANDLE clientHandle = mSharedMemoryHandle.get();

            HANDLE serverHandle = nullptr;
            // Use the same desired access in `//base/memory/platform_shared_memory_region_win.cc`
            // in Chromium.
            DWORD desiredAccess = FILE_MAP_READ | FILE_MAP_WRITE | SECTION_QUERY | READ_CONTROL;
            if (!DuplicateHandle(GetCurrentProcess(), clientHandle, GetCurrentProcess(),
                                 &serverHandle, desiredAccess, FALSE, 0)) {
                serverHandle = nullptr;
            }

            auto src = std::as_bytes(std::span{&serverHandle, 1});
            std::ranges::copy(src, serializeSpace.begin());
        }

        bool IsEmpty() const override { return mMappedSpan.empty(); }

        std::span<std::byte> GetData() const override { return mMappedSpan; }

      private:
        raw_ptr<void> mSharedMemoryHandle = nullptr;
        std::span<std::byte> mMappedSpan;
    };

    class MemoryHandleWithTransferBufferImpl : public MemoryHandle {
      public:
        explicit MemoryHandleWithTransferBufferImpl(TransferBuffer* transferBuffer)
            : mTransferBuffer(transferBuffer) {
            DAWN_ASSERT(mTransferBuffer != nullptr && !mTransferBuffer->IsEmpty());
        }

        ~MemoryHandleWithTransferBufferImpl() override = default;

        size_t GetSerializeCreateSize() const override {
            return mTransferBuffer->SerializeCreateSize();
        }

        void SerializeCreate(std::span<volatile std::byte> serializeSpace) const override {
            mTransferBuffer->SerializeCreate(serializeSpace);
        }

        std::span<std::byte> GetData() const override { return mTransferBuffer->GetData(); }

        bool IsDataSharedWithServer() const override { return true; }

        // We don't need to serialize or deserialize anything as the data has already been in the
        // shared memory in mTransferBuffer.
        size_t GetSerializeDataUpdateSize(size_t offset, size_t size) const override { return 0; }

        void SerializeDataUpdate(std::span<volatile std::byte> serializeData,
                                 size_t offset,
                                 size_t size) const override {}

        bool DeserializeDataUpdate(std::span<const std::byte> deserializeData,
                                   size_t offset,
                                   size_t size) override {
            return true;
        }

      private:
        raw_ptr<TransferBuffer> mTransferBuffer;
    };
#endif  // DAWN_PLATFORM_IS(WINDOWS)

  public:
    InlineMemoryTransferService() {}
    ~InlineMemoryTransferService() override = default;

    std::unique_ptr<MemoryHandle> CreateMemoryHandle(size_t size) override {
        auto stagingData = HeapArray<std::byte>(size, std::nothrow);
        if (!stagingData) {
            return nullptr;
        }

        return std::make_unique<MemoryHandleImpl>(std::move(stagingData));
    }

#if DAWN_PLATFORM_IS(WINDOWS)
    std::unique_ptr<TransferBuffer> CreateTransferBuffer(size_t size) override {
        uint64_t alignedSize = Align(static_cast<uint64_t>(size),
                                     kD3D12SharedBufferMemoryFileMappingHandleSizeAlignment);

        HANDLE sharedMemoryHandle = CreateFileMappingA(
            INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(alignedSize >> 32),
            static_cast<DWORD>(alignedSize & 0xFFFFFFFF), nullptr);
        if (sharedMemoryHandle == nullptr) {
            return {};
        }

        void* mappedPointer = MapViewOfFile(sharedMemoryHandle, FILE_MAP_ALL_ACCESS, 0, 0, 0);
        if (mappedPointer == nullptr) {
            CloseHandle(sharedMemoryHandle);
            return {};
        }

        return std::make_unique<TransferBufferImpl>(sharedMemoryHandle, mappedPointer, size);
    }

    std::unique_ptr<MemoryHandle> CreateMemoryHandleWithTransferBuffer(
        TransferBuffer* transferBuffer) override {
        return std::make_unique<MemoryHandleWithTransferBufferImpl>(transferBuffer);
    }

#endif  // DAWN_PLATFORM_IS(WINDOWS)
};

std::unique_ptr<MemoryTransferService> CreateInlineMemoryTransferService() {
    return std::make_unique<InlineMemoryTransferService>();
}

}  // namespace dawn::wire::client
