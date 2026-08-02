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

#ifndef SRC_DAWN_NATIVE_PASSRESOURCEUSAGETRACKER_H_
#define SRC_DAWN_NATIVE_PASSRESOURCEUSAGETRACKER_H_

#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/container/flat_hash_set.h"
#include "partition_alloc/pointers/raw_ptr.h"
#include "partition_alloc/pointers/raw_ptr_exclusion.h"
#include "src/dawn/common/ityp_vector.h"
#include "src/dawn/native/IntegerTypes.h"
#include "src/dawn/native/PassResourceUsage.h"
#include "src/dawn/native/dawn_platform.h"

namespace dawn::native {

class BindGroupBase;
class BufferBase;
class DeviceBase;
class ExternalTextureBase;
class QuerySetBase;
class TextureBase;

using QueryAvailabilityMap = absl::flat_hash_map<QuerySetBase*, ityp::vector<QueryIndex, bool>>;

// Helper class to build SyncScopeResourceUsages
class SyncScopeUsageTracker {
  private:
    // Appended one record per call; deduplicated and merged in AcquireSyncScopeUsage().
    // Kept as flat vectors (instead of hash maps) so that clear() is guaranteed to retain
    // capacity, which matters since these are pooled and reused frame-to-frame.
    // RAW_PTR_EXCLUSION: hot, high-volume per-record fields (one record per BufferUsedAs /
    // TextureRangeUsedAs call during encoding); the pointees are kept alive by the caller for
    // the duration of encoding, same lifetime guarantee as the SyncScopeResourceUsage vectors
    // these get merged into.
    struct BufferRecord {
        RAW_PTR_EXCLUSION BufferBase* buffer;
        wgpu::BufferUsage usage;
        wgpu::ShaderStage shaderStages;
    };
    struct TextureRecord {
        RAW_PTR_EXCLUSION TextureBase* texture;
        SubresourceRange range;
        wgpu::TextureUsage usage;
        wgpu::ShaderStage shaderStages;
    };
    // From MergeResourceUsages (render bundles): the bundle's already-merged per-texture sync
    // info, applied on top of the range records for that texture in AcquireSyncScopeUsage().
    struct TextureMergeRecord {
        RAW_PTR_EXCLUSION TextureBase* texture;
        RAW_PTR_EXCLUSION const TextureSubresourceSyncInfo* syncInfo;
    };

  public:
    // All the tracker's growable storage, bundled so it can be pooled on DeviceBase and reused
    // across passes/frames instead of being allocated and freed each time.
    struct Storage {
        std::vector<BufferRecord> bufferRecords;
        std::vector<TextureRecord> textureRecords;
        std::vector<TextureMergeRecord> textureMergeRecords;
        std::vector<ExternalTextureBase*> externalTextureUsages;
        std::vector<ResourceTableBase*> usedResourceTables;

        void ClearRetainingCapacity();
    };

    // Un-pooled: storage is allocated fresh and discarded on destruction. Used where the tracker
    // isn't reused frame-to-frame (e.g. render bundles).
    SyncScopeUsageTracker();
    // Pooled: storage is acquired from the device's pool and returned to it on destruction (or
    // on move-assignment overwriting this tracker).
    explicit SyncScopeUsageTracker(DeviceBase* device);
    SyncScopeUsageTracker(SyncScopeUsageTracker&&);
    ~SyncScopeUsageTracker();

    SyncScopeUsageTracker& operator=(SyncScopeUsageTracker&&);

    void BufferUsedAs(BufferBase* buffer,
                      wgpu::BufferUsage usage,
                      wgpu::ShaderStage shaderStages = wgpu::ShaderStage::None);
    void TextureViewUsedAs(TextureViewBase* texture,
                           wgpu::TextureUsage usage,
                           wgpu::ShaderStage shaderStages = wgpu::ShaderStage::None);
    void TextureRangeUsedAs(TextureBase* texture,
                            const SubresourceRange& range,
                            wgpu::TextureUsage usage,
                            wgpu::ShaderStage shaderStages = wgpu::ShaderStage::None);

    // Add all usages referenced to this tracker.
    void MergeResourceUsages(const SyncScopeResourceUsage& usages);

    // Walks the bind groups and tracks all its resources.
    void AddBindGroup(BindGroupBase* group);

    void AddResourceTableUsage(ResourceTableBase* table);

    // Returns the per-pass usage for use by backends for APIs with explicit barriers. Pulls the
    // result from the device's SyncScopeResourceUsage pool if this tracker is pooled.
    SyncScopeResourceUsage AcquireSyncScopeUsage();

  private:
    // Returns mStorage to the device pool (if pooled) and nulls mDevice. Called on destruction
    // and before a move-assignment overwrites an existing pooled storage.
    void ReleaseStorage();

    Storage mStorage;
    raw_ptr<DeviceBase> mDevice = nullptr;
};

// Helper class to build ComputePassResourceUsages
class ComputePassResourceUsageTracker {
  public:
    ComputePassResourceUsageTracker();
    ~ComputePassResourceUsageTracker();

    void AddDispatch(SyncScopeResourceUsage scope);
    void AddReferencedBuffer(BufferBase* buffer);
    void AddResourcesReferencedByBindGroup(BindGroupBase* group);
    void AddReferencedResourceTable(ResourceTableBase* table);

    ComputePassResourceUsage AcquireResourceUsage();

  private:
    ComputePassResourceUsage mUsage;
};

// Helper class to build RenderPassResourceUsages
class RenderPassResourceUsageTracker : public SyncScopeUsageTracker {
  public:
    RenderPassResourceUsageTracker();
    explicit RenderPassResourceUsageTracker(DeviceBase* device);
    RenderPassResourceUsageTracker(RenderPassResourceUsageTracker&&);
    ~RenderPassResourceUsageTracker();

    RenderPassResourceUsageTracker& operator=(RenderPassResourceUsageTracker&&);

    void TrackQueryAvailability(QuerySetBase* querySet, QueryIndex queryIndex);
    const QueryAvailabilityMap& GetQueryAvailabilityMap() const;

    void MarkFramebufferFetchUsed();

    RenderPassResourceUsage AcquireResourceUsage();

  private:
    // Hide AcquireSyncScopeUsage since users of this class should use AcquireResourceUsage
    // instead.
    using SyncScopeUsageTracker::AcquireSyncScopeUsage;

    // Tracks queries used in the render pass to validate that they aren't written twice.
    QueryAvailabilityMap mQueryAvailabilities;

    bool mFramebufferFetchUsed = false;
};

}  // namespace dawn::native

#endif  // SRC_DAWN_NATIVE_PASSRESOURCEUSAGETRACKER_H_
