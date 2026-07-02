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

// Verify AlignmentPaddingBytes returns the number of padding bytes needed to bring a member's
// compacted position onto the requested byte boundary, given the bits set below it.
TEST(D3D12AlignmentPaddingTest, PadsToSixteenByteBoundary) {
    // 5 set slots (20 bytes) precede the member -> need 12 padding bytes to reach 32 (a multiple of
    // 16). memberByteOffset 36 corresponds to bit 9.
    ImmediateMask mask;
    for (uint32_t i = 0; i < 5; ++i) {
        mask.set(ImmediateIndex(i));
    }
    EXPECT_EQ(AlignmentPaddingBytes(mask, /*memberByteOffset=*/36, /*alignmentBytes=*/16), 12u);

    // Already aligned (4 preceding set slots = 16 bytes) -> zero padding needed.
    ImmediateMask aligned;
    for (uint32_t i = 0; i < 4; ++i) {
        aligned.set(ImmediateIndex(i));
    }
    EXPECT_EQ(AlignmentPaddingBytes(aligned, /*memberByteOffset=*/36, /*alignmentBytes=*/16), 0u);
}

}  // anonymous namespace
}  // namespace dawn::native::d3d12
