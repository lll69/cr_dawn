// Copyright 2026 The Dawn & Tint Authors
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

#ifndef SRC_DAWN_NATIVE_D3D12_IMMEDIATESLAYOUTD3D12_H_
#define SRC_DAWN_NATIVE_D3D12_IMMEDIATESLAYOUTD3D12_H_

#include "src/dawn/common/Constants.h"
#include "src/dawn/native/ImmediatesLayout.h"

namespace dawn::native::d3d12 {

// Define D3D12 immediates layout. Append members to expand layouts.
// NOTE: 'offsetof' doesn't support non-standard-layout structs. So use aggregate instead of
// inheritance for RenderImmediates and ComputeImmediates. Wrap userImmediates to fit offsetof logic
// in UserImmediatesTrackerBase.
DAWN_ENABLE_STRUCT_PADDING_WARNINGS
// firstVertex and firstInstance are always set together in the immediate mask (firstVertex leads),
// so group them so callers reference the pair instead of risking setting only one of them.
struct FirstIndexOffset {
    uint32_t firstVertex;
    uint32_t firstInstance;
};

struct DynamicStorageBufferLengths {
    uint32_t storageBufferDynamicLengths[kMaxDynamicStorageBuffersPerPipelineLayout];
};

struct DynamicStorageBufferOffsets {
    uint32_t storageBufferDynamicOffsets[kMaxDynamicStorageBuffersPerPipelineLayout];
};

// Define render pipeline immediates layout. Append members to expand the layout.
struct RenderImmediates {
    UserImmediates userImmediates;

    FirstIndexOffset firstIndexOffset;

    // The dynamic storage buffer arrays are emitted by Tint as array<vec4<u32>>, whose HLSL
    // constant-buffer elements require 16-byte alignment. These padding members reserve the slots
    // whose mask bits are set at pipeline creation to push the following member onto a 16-byte
    // (4-slot) boundary in the compacted immediate layout.
    uint32_t lengthsAlignmentPadding[4];

    DynamicStorageBufferLengths storageBufferDynamicLengths;

    uint32_t offsetsAlignmentPadding[4];

    DynamicStorageBufferOffsets storageBufferDynamicOffsets;
};

// Define compute pipeline immediates layout. Append members to expand the layout.
struct ComputeImmediates {
    UserImmediates userImmediates;

    NumWorkgroupsDimensions numWorkgroups;

    // See RenderImmediates: reserve slots to 16-byte-align the following array in the compacted
    // immediate layout. uint32_t[4] to keep offsetof consistent with the immediate mask bits.
    uint32_t lengthsAlignmentPadding[4];

    DynamicStorageBufferLengths storageBufferDynamicLengths;

    uint32_t offsetsAlignmentPadding[4];

    DynamicStorageBufferOffsets storageBufferDynamicOffsets;
};
DAWN_DISABLE_STRUCT_PADDING_WARNINGS

static_assert(sizeof(ComputeImmediates) <= kMaxImmediateMaskBits * kImmediateElementByteSize,
              "ComputeImmediates must fit within the immediate mask budget.");
static_assert(sizeof(RenderImmediates) <= kMaxImmediateMaskBits * kImmediateElementByteSize,
              "RenderImmediates must fit within the immediate mask budget.");

// Returns the immediate mask bits for a member that must be aligned in the compacted layout,
// together with the padding bits that precede it. The member's compacted position is determined by
// the set bits below it, so this reserves just enough leading padding (in the paddingByteOffset
// member) to advance the member onto an alignmentBytes boundary, then adds the member's own bits.
//
// `currentMask` must be the mask with all lower-offset members already set, since the padding
// amount depends on how many bits precede the member.
inline ImmediateMask GetImmediateBlockBitsWithPadding(const ImmediateMask& currentMask,
                                                      uint32_t paddingByteOffset,
                                                      uint32_t memberByteOffset,
                                                      uint32_t memberByteSize,
                                                      uint32_t alignmentBytes) {
    const uint32_t memberBit = memberByteOffset / kImmediateElementByteSize;
    const ImmediateMask precedingMask =
        currentMask & ImmediateMask((static_cast<uint64_t>(1) << memberBit) - 1u);
    const uint32_t precedingBytes = precedingMask.count() * kImmediateElementByteSize;
    const uint32_t paddingBytes =
        (alignmentBytes - (precedingBytes % alignmentBytes)) % alignmentBytes;
    return GetImmediateBlockBits(paddingByteOffset, paddingBytes) |
           GetImmediateBlockBits(memberByteOffset, memberByteSize);
}

}  // namespace dawn::native::d3d12

#endif  // SRC_DAWN_NATIVE_D3D12_IMMEDIATESLAYOUTD3D12_H_
