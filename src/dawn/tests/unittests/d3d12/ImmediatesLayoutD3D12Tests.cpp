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

#include "gtest/gtest.h"
#include "src/dawn/native/d3d12/ImmediatesLayoutD3D12.h"

namespace dawn::native::d3d12 {
namespace {

// Verify AlignmentPaddingSlots returns the number of padding slots needed to bring a member's
// compacted position (the popcount of set bits below it) onto an alignSlots boundary.
TEST(D3D12AlignmentPaddingTest, PadsToFourSlotBoundary) {
    // 5 set bits precede the member -> need 3 padding slots to reach the next multiple of 4.
    ImmediateMask mask;
    for (uint32_t i = 0; i < 5; ++i) {
        mask.set(ImmediateIndex(i));
    }
    EXPECT_EQ(AlignmentPaddingSlots(mask, /*memberBit=*/9, /*alignSlots=*/4), 3u);

    // Already aligned (4 preceding set bits) -> zero padding needed.
    ImmediateMask aligned;
    for (uint32_t i = 0; i < 4; ++i) {
        aligned.set(ImmediateIndex(i));
    }
    EXPECT_EQ(AlignmentPaddingSlots(aligned, /*memberBit=*/9, /*alignSlots=*/4), 0u);
}

}  // anonymous namespace
}  // namespace dawn::native::d3d12
