// Copyright 2023 The Dawn & Tint Authors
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

#include "src/dawn/native/d3d11/CommandRecordingContextD3D11.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

#include "dawn/native/D3DBackend.h"
#include "dawn/platform/DawnPlatform.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/native/d3d/D3DError.h"
#include "src/dawn/native/d3d11/BufferD3D11.h"
#include "src/dawn/native/d3d11/DeviceD3D11.h"
#include "src/dawn/native/d3d11/Forward.h"
#include "src/dawn/native/d3d11/ImmediatesLayoutD3D11.h"
#include "src/dawn/native/d3d11/PhysicalDeviceD3D11.h"
#include "src/dawn/native/d3d11/PipelineLayoutD3D11.h"
#include "src/dawn/native/d3d11/UtilsD3D11.h"
#include "src/dawn/platform/tracing/TraceEvent.h"
#include "src/utils/compiler.h"
#include "src/utils/span.h"

namespace dawn::native::d3d11 {

namespace {
// XSSetConstantBuffers1()'s FirstConstant/NumConstants are counted in units of one "constant",
// i.e. 16 bytes (a float4).
constexpr uint32_t kConstantSizeBytes = 16;
// The FirstConstant/NumConstants values themselves must be multiples of 16 constants, i.e. the
// byte range must be 256-byte aligned.
constexpr uint32_t kConstantBufferOffsetAlignment = 16 * kConstantSizeBytes;
}  // namespace

MaybeError InternalUniformBufferTracker::Initialize(Device* device) {
    constexpr uint32_t kMaxImmediateSizeD3D11 =
        std::max(sizeof(RenderImmediates), sizeof(ComputeImmediates));
    mChunkSize = Align(kMaxImmediateSizeD3D11, kConstantBufferOffsetAlignment);
    mData.resize(mChunkSize);

    if (!device->GetDeviceInfo().supportsMapNoOverwriteDynamicBuffers) {
        mChunkCount = 1;
    }

    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = mChunkSize * mChunkCount;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    DAWN_TRY(CheckHRESULT(device->GetD3D11Device()->CreateBuffer(&desc, nullptr, &mBuffer),
                          "D3D11 create internal uniform buffer"));
    SetDebugName(device, mBuffer.Get(), "Dawn_InternalUniformBuffer", "");
    return {};
}

void InternalUniformBufferTracker::Destroy(ID3D11DeviceContext3* context) {
    if (context) {
        ID3D11Buffer* nullBuffer = nullptr;
        context->VSSetConstantBuffers(PipelineLayout::kReservedConstantBufferSlot, 1, &nullBuffer);
        context->PSSetConstantBuffers(PipelineLayout::kReservedConstantBufferSlot, 1, &nullBuffer);
        context->CSSetConstantBuffers(PipelineLayout::kReservedConstantBufferSlot, 1, &nullBuffer);
    }
    mBuffer = nullptr;
    mBoundChunkOffset = PerStage<uint32_t>{kNotBound};
    mNeedsDiscard = true;
    mDirty = true;
    mNextChunkOffset = 0;
    mCurrentChunkOffset = 0;
}

void InternalUniformBufferTracker::WriteRange(uint32_t offset, Span<const std::byte> data) {
    Span<std::byte>(mData).subspan(offset, data.size()).CopyFrom(data);
    mDirty = true;
}

MaybeError InternalUniformBufferTracker::Flush(
    const ScopedSwapStateCommandRecordingContext* commandContext,
    wgpu::ShaderStage stages) {
    if (mDirty) {
        // MAP_WRITE_DISCARD renames the whole buffer, so a wrap is the only point at which chunks
        // that might still be referenced by in-flight GPU commands get reused.
        const bool discard =
            mNeedsDiscard || mNextChunkOffset + mChunkSize > mChunkSize * mChunkCount;
        if (discard) {
            mNextChunkOffset = 0;
        }

        D3D11_MAPPED_SUBRESOURCE mapped;
        DAWN_TRY(CheckHRESULT(
            commandContext->Map(mBuffer.Get(), 0,
                                discard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE, 0,
                                &mapped),
            "D3D11 map internal uniform buffer"));

        // SAFETY: the mapped subresource is mChunkSize * mChunkCount bytes (see Initialize()),
        // and mNextChunkOffset + mChunkSize <= mChunkSize * mChunkCount is ensured above.
        Span<std::byte> dst = DAWN_UNSAFE_BUFFERS(
            Span<std::byte>{static_cast<std::byte*>(mapped.pData) + mNextChunkOffset, mChunkSize});
        dst.CopyFrom(Span<const std::byte>(mData));
        commandContext->Unmap(mBuffer.Get(), 0);

        mNeedsDiscard = false;
        mCurrentChunkOffset = mNextChunkOffset;
        mNextChunkOffset += mChunkSize;
        mDirty = false;
    }
    Bind(commandContext->GetD3D11DeviceContext3(), stages);
    return {};
}

void InternalUniformBufferTracker::Bind(ID3D11DeviceContext3* context, wgpu::ShaderStage stages) {
    const UINT firstConstant = mCurrentChunkOffset / kConstantSizeBytes;
    const UINT numConstants = mChunkSize / kConstantSizeBytes;
    constexpr UINT slot = PipelineLayout::kReservedConstantBufferSlot;
    ID3D11Buffer* buffer = mBuffer.Get();

    for (SingleShaderStage stage : IterateStages(stages)) {
        if (mBoundChunkOffset[stage] == mCurrentChunkOffset) {
            continue;
        }
        mBoundChunkOffset[stage] = mCurrentChunkOffset;
        switch (stage) {
            case SingleShaderStage::Vertex:
                context->VSSetConstantBuffers1(slot, 1, &buffer, &firstConstant, &numConstants);
                break;
            case SingleShaderStage::Fragment:
                context->PSSetConstantBuffers1(slot, 1, &buffer, &firstConstant, &numConstants);
                break;
            case SingleShaderStage::Compute:
                context->CSSetConstantBuffers1(slot, 1, &buffer, &firstConstant, &numConstants);
                break;
        }
    }
}

ScopedCommandRecordingContext::ScopedCommandRecordingContext(CommandRecordingContext::Guard&& guard,
                                                             bool lockD3D11Scope)
    : mGuard(std::move(guard)),
      mLockD3D11Scope(lockD3D11Scope && this->Get() && this->Get()->mD3D11Multithread) {
    if (mLockD3D11Scope) {
        DAWN_ASSERT(this->Get());
        DAWN_ASSERT(this->Get()->mD3D11Multithread);
        this->Get()->mD3D11Multithread->Enter();
    }

    DAWN_ASSERT(Get()->mIsOpen);
}

ScopedCommandRecordingContext::ScopedCommandRecordingContext(ScopedCommandRecordingContext&& other)
    : mGuard(std::move(other.mGuard)), mLockD3D11Scope(other.mLockD3D11Scope) {
    other.mLockD3D11Scope = false;
}

ScopedCommandRecordingContext& ScopedCommandRecordingContext::operator=(
    ScopedCommandRecordingContext&& other) {
    if (this != &other) {
        // Release the current lock if we hold one
        if (mLockD3D11Scope) {
            DAWN_ASSERT(this->Get());
            DAWN_ASSERT(this->Get()->mD3D11Multithread);
            this->Get()->mD3D11Multithread->Leave();
        }

        // Move the guard and lock state
        mGuard = std::move(other.mGuard);
        mLockD3D11Scope = other.mLockD3D11Scope;
        other.mLockD3D11Scope = false;
    }
    return *this;
}

ScopedCommandRecordingContext::~ScopedCommandRecordingContext() {
    if (mLockD3D11Scope) {
        DAWN_ASSERT(this->Get());
        DAWN_ASSERT(this->Get()->mD3D11Multithread);
        this->Get()->mD3D11Multithread->Leave();
    }
}

Device* ScopedCommandRecordingContext::GetDevice() const {
    return Get()->mDevice.Get();
}

void ScopedCommandRecordingContext::UpdateSubresource1(ID3D11Resource* pDstResource,
                                                       UINT DstSubresource,
                                                       const D3D11_BOX* pDstBox,
                                                       const void* pSrcData,
                                                       UINT SrcRowPitch,
                                                       UINT SrcDepthPitch,
                                                       UINT CopyFlags) const {
    Get()->mD3D11DeviceContext3->UpdateSubresource1(pDstResource, DstSubresource, pDstBox, pSrcData,
                                                    SrcRowPitch, SrcDepthPitch, CopyFlags);
}

void ScopedCommandRecordingContext::CopyResource(ID3D11Resource* pDstResource,
                                                 ID3D11Resource* pSrcResource) const {
    Get()->mD3D11DeviceContext3->CopyResource(pDstResource, pSrcResource);
}

void ScopedCommandRecordingContext::CopySubresourceRegion(ID3D11Resource* pDstResource,
                                                          UINT DstSubresource,
                                                          UINT DstX,
                                                          UINT DstY,
                                                          UINT DstZ,
                                                          ID3D11Resource* pSrcResource,
                                                          UINT SrcSubresource,
                                                          const D3D11_BOX* pSrcBox) const {
    Get()->mD3D11DeviceContext3->CopySubresourceRegion(pDstResource, DstSubresource, DstX, DstY,
                                                       DstZ, pSrcResource, SrcSubresource, pSrcBox);
}

void ScopedCommandRecordingContext::ClearRenderTargetView(ID3D11RenderTargetView* pRenderTargetView,
                                                          const FLOAT ColorRGBA[4]) const {
    Get()->mD3D11DeviceContext3->ClearRenderTargetView(pRenderTargetView, ColorRGBA);
}

void ScopedCommandRecordingContext::ClearDepthStencilView(ID3D11DepthStencilView* pDepthStencilView,
                                                          UINT ClearFlags,
                                                          FLOAT Depth,
                                                          UINT8 Stencil) const {
    Get()->mD3D11DeviceContext3->ClearDepthStencilView(pDepthStencilView, ClearFlags, Depth,
                                                       Stencil);
}

HRESULT ScopedCommandRecordingContext::Map(ID3D11Resource* pResource,
                                           UINT Subresource,
                                           D3D11_MAP MapType,
                                           UINT MapFlags,
                                           D3D11_MAPPED_SUBRESOURCE* pMappedResource) const {
    return Get()->mD3D11DeviceContext3->Map(pResource, Subresource, MapType, MapFlags,
                                            pMappedResource);
}

void ScopedCommandRecordingContext::Unmap(ID3D11Resource* pResource, UINT Subresource) const {
    Get()->mD3D11DeviceContext3->Unmap(pResource, Subresource);
}

HRESULT ScopedCommandRecordingContext::Signal(ID3D11Fence* pFence, UINT64 Value) const {
    DAWN_ASSERT(Get()->mD3D11DeviceContext4);
    return Get()->mD3D11DeviceContext4->Signal(pFence, Value);
}

HRESULT ScopedCommandRecordingContext::Wait(ID3D11Fence* pFence, UINT64 Value) const {
    DAWN_ASSERT(Get()->mD3D11DeviceContext4);
    return Get()->mD3D11DeviceContext4->Wait(pFence, Value);
}

HRESULT ScopedCommandRecordingContext::GetData(ID3D11Query* pQuery,
                                               void* pResult,
                                               UINT size,
                                               UINT flags) const {
    return Get()->mD3D11DeviceContext3->GetData(pQuery, pResult, size, flags);
}

void ScopedCommandRecordingContext::End(ID3D11Query* pQuery) const {
    Get()->mD3D11DeviceContext3->End(pQuery);
}

void ScopedCommandRecordingContext::Flush() const {
    return Get()->mD3D11DeviceContext3->Flush();
}

void ScopedCommandRecordingContext::Flush1(D3D11_CONTEXT_TYPE ContextType, HANDLE hEvent) const {
    return Get()->mD3D11DeviceContext3->Flush1(ContextType, hEvent);
}

void ScopedCommandRecordingContext::WriteUniformBufferRange(uint32_t offset,
                                                            Span<const std::byte> data) const {
    Get()->mUniformTracker.WriteRange(offset, data);
}

MaybeError ScopedCommandRecordingContext::AcquireKeyedMutex(Ref<d3d::KeyedMutex> keyedMutex) const {
    if (!Get()->mAcquiredKeyedMutexes.contains(keyedMutex)) {
        DAWN_TRY(keyedMutex->AcquireKeyedMutex());
        Get()->mAcquiredKeyedMutexes.emplace(std::move(keyedMutex));
    }
    return {};
}

void ScopedCommandRecordingContext::SetNeedsFence() const {
    Get()->mNeedsFence = true;
}

void ScopedCommandRecordingContext::AddBufferForSyncingWithCPU(GPUUsableBuffer* buffer) const {
    Get()->mBuffersToSyncWithCPU.push_back(buffer);
}

MaybeError ScopedCommandRecordingContext::FlushBuffersForSyncingWithCPU() const {
    for (auto buffer : Get()->mBuffersToSyncWithCPU) {
        DAWN_TRY(buffer->SyncGPUWritesToStaging(this));
    }
    Get()->mBuffersToSyncWithCPU.clear();
    return {};
}

// Since the states are changed in this scope, we need to lock D3D11 to ensure states are set
// together correctly.
ScopedSwapStateCommandRecordingContext::ScopedSwapStateCommandRecordingContext(
    CommandRecordingContext::Guard&& guard)
    : ScopedCommandRecordingContext(std::move(guard), /*lockD3D11Scope*/ true) {
    Get()->mD3D11DeviceContext3->SwapDeviceContextState(Get()->mD3D11DeviceContextState.Get(),
                                                        &mPreviousState);
}

ScopedSwapStateCommandRecordingContext::ScopedSwapStateCommandRecordingContext(
    ScopedSwapStateCommandRecordingContext&& other)
    : ScopedCommandRecordingContext(std::move(other)),
      mPreviousState(std::move(other.mPreviousState)) {}

ScopedSwapStateCommandRecordingContext& ScopedSwapStateCommandRecordingContext::operator=(
    ScopedSwapStateCommandRecordingContext&& other) {
    if (this != &other) {
        // Restore previous state if we have one
        if (mPreviousState) {
            Get()->mD3D11DeviceContext3->SwapDeviceContextState(mPreviousState.Get(), nullptr);
        }

        // Call base class move assignment
        ScopedCommandRecordingContext::operator=(std::move(other));

        // Move the previous state
        mPreviousState = std::move(other.mPreviousState);
    }
    return *this;
}

ScopedSwapStateCommandRecordingContext::~ScopedSwapStateCommandRecordingContext() {
    if (mPreviousState) {
        Get()->mD3D11DeviceContext3->SwapDeviceContextState(mPreviousState.Get(), nullptr);
    }
}

ID3D11Device* ScopedSwapStateCommandRecordingContext::GetD3D11Device() const {
    return Get()->mD3D11Device.Get();
}

ID3D11DeviceContext3* ScopedSwapStateCommandRecordingContext::GetD3D11DeviceContext3() const {
    return Get()->mD3D11DeviceContext3.Get();
}

ID3DUserDefinedAnnotation* ScopedSwapStateCommandRecordingContext::GetD3DUserDefinedAnnotation()
    const {
    return Get()->mD3DUserDefinedAnnotation.Get();
}

MaybeError ScopedSwapStateCommandRecordingContext::FlushUniformBuffer(
    wgpu::ShaderStage stages) const {
    return Get()->mUniformTracker.Flush(this, stages);
}

MaybeError CommandRecordingContext::Initialize(Device* device) {
    DAWN_ASSERT(!mIsOpen);
    DAWN_ASSERT(device);
    mDevice = device;

    ID3D11Device3* d3d11Device = device->GetD3D11Device3();

    {
        const D3D_FEATURE_LEVEL featureLevels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};

        HRESULT hr = S_OK;
        // Try all possible ID3D11Device* interfaces from highest to lowest.
        for (auto devUUID : {__uuidof(ID3D11Device5), __uuidof(ID3D11Device3)}) {
            hr = d3d11Device->CreateDeviceContextState(
                /*Flags=*/0, featureLevels, std::size(featureLevels), D3D11_SDK_VERSION, devUUID,
                nullptr, &mD3D11DeviceContextState);
            if (SUCCEEDED(hr)) {
                break;
            }
        }
        DAWN_TRY(CheckHRESULT(hr, "D3D11: create device context state"));
    }

    ComPtr<ID3D11DeviceContext> d3d11DeviceContext;
    device->GetD3D11Device()->GetImmediateContext(&d3d11DeviceContext);

    ComPtr<ID3D11DeviceContext3> d3d11DeviceContext3;
    DAWN_TRY(CheckHRESULT(d3d11DeviceContext.As(&d3d11DeviceContext3),
                          "D3D11 querying immediate context for ID3D11DeviceContext3 interface"));

    ComPtr<ID3D11DeviceContext4> d3d11DeviceContext4;
    if (!device->IsToggleEnabled(Toggle::D3D11DisableFence)) {
        // This interface only adds methods related to fences. We only need it for Signal()/Wait().
        DAWN_TRY(
            CheckHRESULT(d3d11DeviceContext.As(&d3d11DeviceContext4),
                         "D3D11 querying immediate context for ID3D11DeviceContext4 interface"));
    }

    DAWN_TRY(
        CheckHRESULT(d3d11DeviceContext3.As(&mD3DUserDefinedAnnotation),
                     "D3D11 querying immediate context for ID3DUserDefinedAnnotation interface"));

    if (device->HasFeature(Feature::D3D11MultithreadProtected)) {
        DAWN_TRY(CheckHRESULT(d3d11DeviceContext.As(&mD3D11Multithread),
                              "D3D11 querying immediate context for ID3D11Multithread interface"));
        mD3D11Multithread->SetMultithreadProtected(TRUE);
    }

    DAWN_TRY(mUniformTracker.Initialize(device));

    mD3D11Device = d3d11Device;
    mD3D11DeviceContext3 = std::move(d3d11DeviceContext3);
    mD3D11DeviceContext4 = std::move(d3d11DeviceContext4);
    mIsOpen = true;
    return {};
}

bool CommandRecordingContext::IsValid() const {
    return mIsOpen;
}

void CommandRecordingContext::Destroy() {
    // mDevice could be null due to failure of initialization.
    DAWN_ASSERT(!mDevice || mDevice->IsLockedByCurrentThreadIfNeeded());

    mIsOpen = false;
    mUniformTracker.Destroy(mD3D11DeviceContext3.Get());
    mDevice = nullptr;

    ReleaseKeyedMutexes();

    mD3D11DeviceContextState = nullptr;
    mD3D11DeviceContext3 = nullptr;
    mD3D11DeviceContext4 = nullptr;
    mD3D11Device = nullptr;
}

void CommandRecordingContext::ReleaseKeyedMutexes() {
    for (auto& keyedMutex : mAcquiredKeyedMutexes) {
        keyedMutex->ReleaseKeyedMutex();
    }
    mAcquiredKeyedMutexes.clear();
}

bool CommandRecordingContext::AcquireNeedsFence() {
    bool needsFence = mNeedsFence;
    mNeedsFence = false;
    return needsFence;
}

}  // namespace dawn::native::d3d11
