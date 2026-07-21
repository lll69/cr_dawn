// Copyright 2020 The Dawn & Tint Authors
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

#include "src/dawn/native/metal/QuerySetMTL.h"

#include "src/dawn/common/Math.h"
#include "src/dawn/native/metal/DeviceMTL.h"
#include "src/dawn/native/metal/UtilsMetal.h"
#include "src/utils/platform.h"

namespace dawn::native::metal {

namespace {

ResultOrError<id<MTLCounterSampleBuffer>> CreateCounterSampleBuffer(Device* device,
                                                                    NSString* label,
                                                                    MTLCommonCounterSet counterSet,
                                                                    QueryIndex count) {
    NSRef<MTLCounterSampleBufferDescriptor> descriptorRef =
        AcquireNSRef([MTLCounterSampleBufferDescriptor new]);
    MTLCounterSampleBufferDescriptor* descriptor = descriptorRef.Get();
    descriptor.label = label;

    // To determine which counters are available from a device, we need to iterate through
    // the counterSets property of a MTLDevice. Then configure which counters will be
    // sampled by creating a MTLCounterSampleBufferDescriptor and setting its counterSet
    // property to the matched one of the available set.
    for (id<MTLCounterSet> set in device->GetMTLDevice().counterSets) {
        if ([set.name isEqualToString:counterSet]) {
            descriptor.counterSet = set;
            break;
        }
    }
    DAWN_ASSERT(descriptor.counterSet != nullptr);

    descriptor.sampleCount = NSUInteger{std::max(count, QueryIndex(1u))};
    descriptor.storageMode = MTLStorageModePrivate;
    if (device->IsToggleEnabled(Toggle::MetalUseSharedModeForCounterSampleBuffer)) {
        descriptor.storageMode = MTLStorageModeShared;
    }

    NSError* error = nullptr;
    id<MTLCounterSampleBuffer> counterSampleBuffer =
        [device->GetMTLDevice() newCounterSampleBufferWithDescriptor:descriptor error:&error];
    if (error != nullptr) {
        return DAWN_OUT_OF_MEMORY_ERROR(std::string("Error creating query set: ") +
                                        [error.localizedDescription UTF8String]);
    }

    return counterSampleBuffer;
}
}  // namespace

CounterSampleBufferAllocator::CounterSampleBufferAllocator(Device* device) : mDevice(device) {}

CounterSampleBufferAllocator::~CounterSampleBufferAllocator() {
    std::lock_guard<std::mutex> lock(mMutex);
    for (auto& poolBuffer : mPool) {
        [poolBuffer.buffer release];
    }
    mPool.clear();
}

ResultOrError<CounterSampleBufferAllocator::Allocation> CounterSampleBufferAllocator::Allocate(
    uint32_t count) {
    std::lock_guard<std::mutex> lock(mMutex);

    // Try to find an existing pool buffer with a contiguous block of 'count' free elements
    for (auto& poolBuffer : mPool) {
        uint32_t run = 0;
        for (uint32_t i = 0; i < poolBuffer.occupied.size(); ++i) {
            if (!poolBuffer.occupied[i]) {
                run++;
                if (run == count) {
                    uint32_t firstIndex = i - count + 1;
                    for (uint32_t j = 0; j < count; ++j) {
                        poolBuffer.occupied[firstIndex + j] = true;
                    }
                    return Allocation{poolBuffer.buffer, firstIndex};
                }
            } else {
                run = 0;
            }
        }
    }

    // Allocate a new pool buffer. Max/default size is 4096 (which is max sample count for
    // MTLCounterSampleBuffer).
    uint32_t poolBufferSize = std::max(count, 4096u);
    NSRef<NSString> label =
        MakeDebugName(mDevice.get(), "Dawn_QuerySet_TimestampCounterSampleBuffer", "Pooled");

    id<MTLCounterSampleBuffer> newBuffer = nil;
    auto result = CreateCounterSampleBuffer(
        mDevice.get(), label.Get(), MTLCommonCounterSetTimestamp, QueryIndex(poolBufferSize));
    if (result.IsError()) {
        // If 4096 fails, try allocating with the exact requested count as a fallback.
        if (poolBufferSize > count) {
            result = CreateCounterSampleBuffer(mDevice.get(), label.Get(),
                                               MTLCommonCounterSetTimestamp, QueryIndex(count));
            if (!result.IsError()) {
                newBuffer = result.AcquireSuccess();
                poolBufferSize = count;
            }
        }
        if (newBuffer == nil) {
            return result.AcquireError();
        }
    } else {
        newBuffer = result.AcquireSuccess();
    }

    // Keep a strong reference in the pool
    PoolBuffer poolBuffer;
    poolBuffer.buffer = newBuffer;
    poolBuffer.occupied.resize(poolBufferSize, false);

    // Allocate from the new buffer
    for (uint32_t j = 0; j < count; ++j) {
        poolBuffer.occupied[j] = true;
    }

    mPool.push_back(std::move(poolBuffer));
    return Allocation{newBuffer, 0};
}

void CounterSampleBufferAllocator::Deallocate(const Allocation& allocation, uint32_t count) {
    std::lock_guard<std::mutex> lock(mMutex);

    for (auto it = mPool.begin(); it != mPool.end(); ++it) {
        if (it->buffer == allocation.buffer) {
            for (uint32_t i = 0; i < count; ++i) {
                it->occupied[allocation.baseIndex + i] = false;
            }

            // If the buffer is completely unoccupied, release it.
            bool anyOccupied = false;
            for (bool b : it->occupied) {
                if (b) {
                    anyOccupied = true;
                    break;
                }
            }
            if (!anyOccupied) {
                [it->buffer release];
                mPool.erase(it);
            }
            return;
        }
    }
}

// static
ResultOrError<Ref<QuerySet>> QuerySet::Create(Device* device,
                                              const QuerySetDescriptor* descriptor) {
    Ref<QuerySet> queryset = AcquireRef(new QuerySet(device, descriptor));
    DAWN_TRY(queryset->Initialize());
    return queryset;
}

QuerySet::QuerySet(DeviceBase* dev, const QuerySetDescriptor* desc) : QuerySetBase(dev, desc) {}

MaybeError QuerySet::Initialize() {
    Device* device = ToBackend(GetDevice());

    switch (GetQueryType()) {
        case wgpu::QueryType::Occlusion: {
            // Create buffer for writing 64-bit results.
            NSUInteger bufferSize = std::max(ToQueryStorageSize(GetQueryCount()), 4u);
            mVisibilityBuffer = AcquireNSPRef([device->GetMTLDevice()
                newBufferWithLength:bufferSize
                            options:MTLResourceStorageModePrivate]);
            SetDebugName(GetDevice(), mVisibilityBuffer.Get(), "Dawn_QuerySet_VisibilityBuffer",
                         GetLabel());

            if (mVisibilityBuffer == nil) {
                return DAWN_OUT_OF_MEMORY_ERROR("Failed to allocate query set.");
            }
            break;
        }
        case wgpu::QueryType::Timestamp: {
            DAWN_TRY_ASSIGN(mCounterSampleBufferAllocation,
                            device->GetCounterSampleBufferAllocator()->Allocate(
                                static_cast<uint32_t>(GetQueryCount())));
        } break;
        default:
            DAWN_UNREACHABLE();
            break;
    }

    return {};
}

id<MTLBuffer> QuerySet::GetVisibilityBuffer() const {
    return mVisibilityBuffer.Get();
}

id<MTLCounterSampleBuffer> QuerySet::GetCounterSampleBuffer() const {
    return mCounterSampleBufferAllocation.buffer;
}

uint32_t QuerySet::GetQueryBufferBaseIndex() const {
    return mCounterSampleBufferAllocation.baseIndex;
}

QuerySet::~QuerySet() = default;

void QuerySet::DestroyImpl(DestroyReason reason) {
    // TODO(crbug.com/dawn/831): DestroyImpl is called from two places.
    // - It may be called if the query set is explicitly destroyed with APIDestroy.
    //   This case is NOT thread-safe and needs proper synchronization with other
    //   simultaneous uses of the query set.
    // - It may be called when the last ref to the query set is dropped andit
    //   is implicitly destroyed. This case is thread-safe because there are no
    //   other threads using the query set since there are no other live refs.
    QuerySetBase::DestroyImpl(reason);

    mVisibilityBuffer = nullptr;

    if (mCounterSampleBufferAllocation.buffer != nil) {
        Device* device = ToBackend(GetDevice());
        device->GetCounterSampleBufferAllocator()->Deallocate(
            mCounterSampleBufferAllocation, static_cast<uint32_t>(GetQueryCount()));
        mCounterSampleBufferAllocation.buffer = nil;
        mCounterSampleBufferAllocation.baseIndex = 0;
    }
}

}  // namespace dawn::native::metal
