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

#ifndef SRC_DAWN_TESTS_DRMUTILS_H_
#define SRC_DAWN_TESTS_DRMUTILS_H_

#include <cstdint>
#include <string_view>

#include "src/dawn/common/SystemHandle.h"

namespace dawn {

// Returns true if the name has the form used by a DRM render node.
bool IsDRMRenderNodeName(std::string_view nodeName);

// Returns true if the node name and device properties identify the requested
// DRM render node.
bool IsMatchingDRMRenderNode(std::string_view nodeName,
                             bool isCharacterDevice,
                             uint64_t nodeMajor,
                             uint64_t nodeMinor,
                             uint64_t renderMajor,
                             uint64_t renderMinor);

// Opens the DRM render node with the requested device number. Returns an
// invalid handle if the matching node cannot be opened.
SystemHandle OpenDRMRenderNode(uint64_t renderMajor, uint64_t renderMinor);

}  // namespace dawn

#endif  // SRC_DAWN_TESTS_DRMUTILS_H_
