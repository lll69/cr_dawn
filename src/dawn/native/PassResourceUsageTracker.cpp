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

#include "src/dawn/native/PassResourceUsageTracker.h"

#include <algorithm>
#include <utility>

#include "src/dawn/common/MatchVariant.h"
#include "src/dawn/native/BindGroup.h"
#include "src/dawn/native/Buffer.h"
#include "src/dawn/native/Device.h"
#include "src/dawn/native/EnumMaskIterator.h"
#include "src/dawn/native/ExternalTexture.h"
#include "src/dawn/native/Format.h"
#include "src/dawn/native/QuerySet.h"
#include "src/dawn/native/TexelBufferView.h"
#include "src/dawn/native/Texture.h"

namespace dawn::native {

void SyncScopeUsageTracker::Storage::ClearRetainingCapacity() {
    bufferRecords.clear();
    textureRecords.clear();
    textureMergeRecords.clear();
    externalTextureUsages.clear();
    usedResourceTables.clear();
}

SyncScopeUsageTracker::SyncScopeUsageTracker() = default;

SyncScopeUsageTracker::SyncScopeUsageTracker(DeviceBase* device)
    : mStorage(device->AcquireSyncScopeUsageTrackerStorage()), mDevice(device) {}

SyncScopeUsageTracker::SyncScopeUsageTracker(SyncScopeUsageTracker&& other)
    : mStorage(std::move(other.mStorage)), mDevice(other.mDevice) {
    other.mDevice = nullptr;
}

SyncScopeUsageTracker::~SyncScopeUsageTracker() {
    ReleaseStorage();
}

SyncScopeUsageTracker& SyncScopeUsageTracker::operator=(SyncScopeUsageTracker&& other) {
    if (this != &other) {
        ReleaseStorage();
        mStorage = std::move(other.mStorage);
        mDevice = other.mDevice;
        other.mDevice = nullptr;
    }
    return *this;
}

void SyncScopeUsageTracker::ReleaseStorage() {
    if (mDevice) {
        mDevice->ReleaseSyncScopeUsageTrackerStorage(std::move(mStorage));
        mDevice = nullptr;
    }
}

void SyncScopeUsageTracker::BufferUsedAs(BufferBase* buffer,
                                         wgpu::BufferUsage usage,
                                         wgpu::ShaderStage shaderStages) {
    mStorage.bufferRecords.push_back(BufferRecord{buffer, usage, shaderStages});
}

void SyncScopeUsageTracker::TextureViewUsedAs(TextureViewBase* view,
                                              wgpu::TextureUsage usage,
                                              wgpu::ShaderStage shaderStages) {
    TextureRangeUsedAs(view->GetTexture(), view->GetSubresourceRange(), usage, shaderStages);
}

void SyncScopeUsageTracker::TextureRangeUsedAs(TextureBase* texture,
                                               const SubresourceRange& range,
                                               wgpu::TextureUsage usage,
                                               wgpu::ShaderStage shaderStages) {
    mStorage.textureRecords.push_back(TextureRecord{texture, range, usage, shaderStages});
}

void SyncScopeUsageTracker::MergeResourceUsages(const SyncScopeResourceUsage& usages) {
    for (uint32_t i = 0; i < usages.buffers.size(); ++i) {
        BufferUsedAs(usages.buffers[i], usages.bufferSyncInfos[i].usage,
                     usages.bufferSyncInfos[i].shaderStages);
    }

    for (uint32_t i = 0; i < usages.textures.size(); ++i) {
        // `usages` (typically a RenderBundle's resource usage) must outlive this tracker's
        // AcquireSyncScopeUsage() call. Render bundles are kept alive via Ref in the command
        // allocator for the whole pass, so this holds.
        mStorage.textureMergeRecords.push_back(
            TextureMergeRecord{usages.textures[i], &usages.textureSyncInfos[i]});
    }

    for (ExternalTextureBase* t : usages.externalTextures) {
        mStorage.externalTextureUsages.push_back(t);
    }

    for (ResourceTableBase* t : usages.usedResourceTables) {
        mStorage.usedResourceTables.push_back(t);
    }
}

void SyncScopeUsageTracker::AddBindGroup(BindGroupBase* group) {
    const auto* layout = group->GetLayout();

    for (BindingIndex i : layout->GetBufferIndices()) {
        const BindingInfo& bindingInfo = group->GetLayout()->GetBindingInfo(i);
        const BufferBindingInfo& bufferInfo =
            std::get<BufferBindingInfo>(bindingInfo.bindingLayout);

        wgpu::BufferUsage usage;
        switch (bufferInfo.type) {
            case wgpu::BufferBindingType::Uniform:
                usage = wgpu::BufferUsage::Uniform;
                break;
            case wgpu::BufferBindingType::Storage:
                usage = wgpu::BufferUsage::Storage;
                break;
            case kInternalStorageBufferBinding:
                usage = kInternalStorageBuffer;
                break;
            case wgpu::BufferBindingType::ReadOnlyStorage:
            case kInternalReadOnlyStorageBufferBinding:
                usage = kReadOnlyStorageBuffer;
                break;
            case wgpu::BufferBindingType::BindingNotUsed:
            case wgpu::BufferBindingType::Undefined:
                DAWN_UNREACHABLE();
        }

        BufferBase* buffer = group->GetBindingAsBuffer(i);
        BufferUsedAs(buffer, usage, bindingInfo.visibility);
    }

    for (BindingIndex i : layout->GetSampledTextureIndices()) {
        const BindingInfo& bindingInfo = group->GetLayout()->GetBindingInfo(i);
        const TextureBindingInfo& textureInfo =
            std::get<TextureBindingInfo>(bindingInfo.bindingLayout);

        wgpu::TextureUsage usage;
        switch (textureInfo.sampleType) {
            case kInternalResolveAttachmentSampleType:
                usage = kResolveAttachmentLoadingUsage;
                break;
            default:
                usage = wgpu::TextureUsage::TextureBinding;
                break;
        }

        TextureViewBase* view = group->GetBindingAsTextureView(i);
        TextureViewUsedAs(view, usage, bindingInfo.visibility);
    }

    for (BindingIndex i : layout->GetStorageTextureIndices()) {
        const BindingInfo& bindingInfo = group->GetLayout()->GetBindingInfo(i);
        const StorageTextureBindingInfo& textureInfo =
            std::get<StorageTextureBindingInfo>(bindingInfo.bindingLayout);

        wgpu::TextureUsage usage;
        switch (textureInfo.access) {
            case wgpu::StorageTextureAccess::WriteOnly:
                usage = kWriteOnlyStorageTexture;
                break;
            case wgpu::StorageTextureAccess::ReadWrite:
                usage = wgpu::TextureUsage::StorageBinding;
                break;
            case wgpu::StorageTextureAccess::ReadOnly:
                usage = kReadOnlyStorageTexture;
                break;
            case wgpu::StorageTextureAccess::BindingNotUsed:
            case wgpu::StorageTextureAccess::Undefined:
                DAWN_UNREACHABLE();
        }

        TextureViewBase* view = group->GetBindingAsTextureView(i);
        TextureViewUsedAs(view, usage, bindingInfo.visibility);
    }

    for (BindingIndex i : layout->GetTexelBufferIndices()) {
        const BindingInfo& bindingInfo = group->GetLayout()->GetBindingInfo(i);
        const TexelBufferBindingInfo& texelInfo =
            std::get<TexelBufferBindingInfo>(bindingInfo.bindingLayout);

        wgpu::BufferUsage usage = wgpu::BufferUsage::None;
        switch (texelInfo.access) {
            case wgpu::TexelBufferAccess::ReadOnly:
                usage = kReadOnlyTexelBuffer;
                break;
            case wgpu::TexelBufferAccess::ReadWrite:
                usage = wgpu::BufferUsage::Storage;
                break;
            case wgpu::TexelBufferAccess::Undefined:
                DAWN_UNREACHABLE();
        }

        BufferBase* buffer = group->GetBindingAsTexelBufferView(i)->GetBuffer();
        BufferUsedAs(buffer, usage, bindingInfo.visibility);
    }

    for (const Ref<ExternalTextureBase>& externalTexture : group->GetBoundExternalTextures()) {
        // The ref of bound external texture can be null.
        if (externalTexture) {
            mStorage.externalTextureUsages.push_back(externalTexture.Get());
        }
    }
}

void SyncScopeUsageTracker::AddResourceTableUsage(ResourceTableBase* table) {
    mStorage.usedResourceTables.push_back(table);
}

namespace {
// Sorts `records` by the given key (a resource pointer), then calls `emit(uniqueRecordsBegin,
// uniqueRecordsEnd)` once per contiguous run sharing the same key, in sorted (not insertion)
// order.
template <typename Record, typename KeyFn, typename EmitFn>
void ForEachUniqueSorted(std::vector<Record>& records, KeyFn&& key, EmitFn&& emit) {
    std::sort(records.begin(), records.end(),
              [&](const Record& a, const Record& b) { return key(a) < key(b); });

    auto groupBegin = records.begin();
    while (groupBegin != records.end()) {
        auto groupEnd = groupBegin + 1;
        while (groupEnd != records.end() && key(*groupEnd) == key(*groupBegin)) {
            ++groupEnd;
        }
        emit(groupBegin, groupEnd);
        groupBegin = groupEnd;
    }
}

template <typename T, typename KeyFn>
void SortUnique(std::vector<T>& v, KeyFn&& key) {
    std::sort(v.begin(), v.end(), [&](const T& a, const T& b) { return key(a) < key(b); });
    v.erase(std::unique(v.begin(), v.end()), v.end());
}
}  // anonymous namespace

SyncScopeResourceUsage SyncScopeUsageTracker::AcquireSyncScopeUsage() {
    SyncScopeResourceUsage result =
        mDevice ? mDevice->AcquireSyncScopeResourceUsage() : SyncScopeResourceUsage{};

    // Buffers: sort by pointer, OR-merge usage/shaderStages across each resource's records.
    ForEachUniqueSorted(
        mStorage.bufferRecords, [](const BufferRecord& r) { return r.buffer; },
        [&](auto begin, auto end) {
            BufferSyncInfo syncInfo{wgpu::BufferUsage::None, wgpu::ShaderStage::None};
            for (auto it = begin; it != end; ++it) {
                syncInfo.usage |= it->usage;
                syncInfo.shaderStages |= it->shaderStages;
            }
            result.buffers.push_back(begin->buffer);
            result.bufferSyncInfos.push_back(syncInfo);
        });
    mStorage.bufferRecords.clear();

    // Textures: sort range-update records by texture pointer. For each unique texture, build one
    // SubresourceStorage and replay Update() per record (order doesn't matter, the updates are
    // commutative ORs), then Merge() any bundle-provided TextureMergeRecords for that texture.
    auto& textureRecords = mStorage.textureRecords;
    auto& textureMergeRecords = mStorage.textureMergeRecords;
    std::sort(textureRecords.begin(), textureRecords.end(),
              [](const TextureRecord& a, const TextureRecord& b) { return a.texture < b.texture; });
    std::sort(textureMergeRecords.begin(), textureMergeRecords.end(),
              [](const TextureMergeRecord& a, const TextureMergeRecord& b) {
                  return a.texture < b.texture;
              });

    auto rangeIt = textureRecords.begin();
    auto mergeIt = textureMergeRecords.begin();
    while (rangeIt != textureRecords.end() || mergeIt != textureMergeRecords.end()) {
        TextureBase* texture = (mergeIt == textureMergeRecords.end() ||
                                (rangeIt != textureRecords.end() && rangeIt->texture < mergeIt->texture))
                                   ? rangeIt->texture
                                   : mergeIt->texture;

        TextureSubresourceSyncInfo textureSyncInfo(
            texture->GetFormat().aspects, texture->GetArrayLayers(), texture->GetNumMipLevels(),
            TextureSyncInfo{wgpu::TextureUsage::None, wgpu::ShaderStage::None});

        while (rangeIt != textureRecords.end() && rangeIt->texture == texture) {
            wgpu::TextureUsage usage = rangeIt->usage;
            wgpu::ShaderStage shaderStages = rangeIt->shaderStages;
            textureSyncInfo.Update(rangeIt->range, [usage, shaderStages](const SubresourceRange&,
                                                                          TextureSyncInfo* data) {
                data->usage |= usage;
                data->shaderStages |= shaderStages;
            });
            ++rangeIt;
        }

        while (mergeIt != textureMergeRecords.end() && mergeIt->texture == texture) {
            textureSyncInfo.Merge(*mergeIt->syncInfo,
                                  [](const SubresourceRange&, TextureSyncInfo* data,
                                     const TextureSyncInfo& added) {
                                      DAWN_ASSERT((added.usage & wgpu::TextureUsage::RenderAttachment) ==
                                                  0);
                                      data->usage |= added.usage;
                                      data->shaderStages |= added.shaderStages;
                                  });
            ++mergeIt;
        }

        result.textures.push_back(texture);
        result.textureSyncInfos.push_back(std::move(textureSyncInfo));
    }
    textureRecords.clear();
    textureMergeRecords.clear();

    // Moved (not copied): only the result side is pooled, the tracker's own external-texture and
    // resource-table vectors aren't reused across passes, so there's no capacity worth keeping.
    SortUnique(mStorage.externalTextureUsages, [](ExternalTextureBase* t) { return t; });
    result.externalTextures = std::move(mStorage.externalTextureUsages);
    mStorage.externalTextureUsages.clear();  // moved-from state is unspecified; ensure it's empty

    SortUnique(mStorage.usedResourceTables, [](ResourceTableBase* t) { return t; });
    result.usedResourceTables = std::move(mStorage.usedResourceTables);
    mStorage.usedResourceTables.clear();  // moved-from state is unspecified; ensure it's empty

    return result;
}

ComputePassResourceUsageTracker::ComputePassResourceUsageTracker() = default;

ComputePassResourceUsageTracker::~ComputePassResourceUsageTracker() = default;

void ComputePassResourceUsageTracker::AddDispatch(SyncScopeResourceUsage scope) {
    mUsage.dispatchUsages.push_back(std::move(scope));
}

void ComputePassResourceUsageTracker::AddReferencedBuffer(BufferBase* buffer) {
    mUsage.referencedBuffers.insert(buffer);
}

void ComputePassResourceUsageTracker::AddReferencedResourceTable(ResourceTableBase* table) {
    mUsage.referencedResourceTables.insert(table);
}

void ComputePassResourceUsageTracker::AddResourcesReferencedByBindGroup(BindGroupBase* group) {
    const auto* layout = group->GetLayout();

    for (BindingIndex i : layout->GetBufferIndices()) {
        mUsage.referencedBuffers.insert(group->GetBindingAsBuffer(i));
    }

    for (BindingIndex i : layout->GetTextureIndices()) {
        mUsage.referencedTextures.insert(group->GetBindingAsTextureView(i)->GetTexture());
    }

    for (BindingIndex i : layout->GetTexelBufferIndices()) {
        mUsage.referencedBuffers.insert(group->GetBindingAsTexelBufferView(i)->GetBuffer());
    }

    for (const Ref<ExternalTextureBase>& externalTexture : group->GetBoundExternalTextures()) {
        // The ref of bound external texture can be null.
        if (externalTexture) {
            mUsage.referencedExternalTextures.insert(externalTexture.Get());
        }
    }
}

ComputePassResourceUsage ComputePassResourceUsageTracker::AcquireResourceUsage() {
    return std::move(mUsage);
}

RenderPassResourceUsageTracker::RenderPassResourceUsageTracker() = default;

RenderPassResourceUsageTracker::RenderPassResourceUsageTracker(DeviceBase* device)
    : SyncScopeUsageTracker(device) {}

RenderPassResourceUsageTracker::RenderPassResourceUsageTracker(RenderPassResourceUsageTracker&&) =
    default;

RenderPassResourceUsageTracker::~RenderPassResourceUsageTracker() = default;

RenderPassResourceUsageTracker& RenderPassResourceUsageTracker::operator=(
    RenderPassResourceUsageTracker&&) = default;

void RenderPassResourceUsageTracker::MarkFramebufferFetchUsed() {
    mFramebufferFetchUsed = true;
}

RenderPassResourceUsage RenderPassResourceUsageTracker::AcquireResourceUsage() {
    RenderPassResourceUsage result;
    static_cast<SyncScopeResourceUsage&>(result) = AcquireSyncScopeUsage();

    result.querySets.reserve(mQueryAvailabilities.size());
    result.queryAvailabilities.reserve(mQueryAvailabilities.size());

    for (auto& it : mQueryAvailabilities) {
        result.querySets.push_back(it.first);
        result.queryAvailabilities.push_back(std::move(it.second));
    }

    mQueryAvailabilities.clear();

    result.usesFramebufferFetch = mFramebufferFetchUsed;

    return result;
}

void RenderPassResourceUsageTracker::TrackQueryAvailability(QuerySetBase* querySet,
                                                            QueryIndex queryIndex) {
    // The query availability only needs to be tracked again on render passes for checking
    // query overwrite on render pass and resetting query sets on the Vulkan backend.
    DAWN_ASSERT(querySet != nullptr);

    // Gets the iterator for that querySet or create a new vector of bool set to false
    // if the querySet wasn't registered.
    auto it = mQueryAvailabilities.try_emplace(querySet, querySet->GetQueryCount()).first;
    it->second[queryIndex] = true;
}

const QueryAvailabilityMap& RenderPassResourceUsageTracker::GetQueryAvailabilityMap() const {
    return mQueryAvailabilities;
}

}  // namespace dawn::native
