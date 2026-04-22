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

#ifndef SRC_DAWN_NATIVE_D3D11_UNIQUECOMPTRD3D11_H_
#define SRC_DAWN_NATIVE_D3D11_UNIQUECOMPTRD3D11_H_

#include <atomic>
#include <utility>

#include "src/dawn/common/UniqueId.h"
#include "src/dawn/native/d3d/d3d_platform.h"
#include "src/utils/assert.h"

namespace dawn::native::d3d11 {

// A COM object paired with a monotonic identity. Unlike the underlying ComPtr's address, which
// the D3D11 runtime/driver can reuse after the object is released, the id is guaranteed unique
// for as long as this process runs.
template <typename T>
class UniqueComPtr : public UniqueId {
  public:
    // Default-constructed: null, id() == 0.
    UniqueComPtr() = default;
    UniqueComPtr(std::nullptr_t) {}

    UniqueComPtr(std::atomic<uint64_t>& seeder, ComPtr<T> object)
        : UniqueId(seeder), mObject(std::move(object)) {
        DAWN_ASSERT(mObject != nullptr);
    }

    UniqueComPtr(UniqueComPtr&&) = default;
    UniqueComPtr& operator=(UniqueComPtr&&) = default;

    T* Get() const { return mObject.Get(); }
    T* operator->() const { return mObject.Get(); }
    explicit operator bool() const { return mObject != nullptr; }
    T* const* GetAddressOf() const { return mObject.GetAddressOf(); }

  private:
    ComPtr<T> mObject;
};

}  // namespace dawn::native::d3d11

#endif  // SRC_DAWN_NATIVE_D3D11_UNIQUECOMPTRD3D11_H_
