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

#ifndef SRC_DAWN_NATIVE_D3D11_COMUTILS_H_
#define SRC_DAWN_NATIVE_D3D11_COMUTILS_H_

#include <utility>

#include "src/dawn/common/Ref.h"
#include "src/dawn/common/RefCounted.h"
#include "src/dawn/native/d3d/d3d_platform.h"

namespace dawn::native::d3d11 {

// Wraps a single ComPtr<T> behind Dawn's non-atomic refcounting. Only safe for objects whose
// AddRef/Release calls are all externally synchronized (D3D11 command recording is serialized
// under the device lock).
template <typename T>
class LiteComPtr final : public NonAtomicRefCounted {
  public:
    static Ref<LiteComPtr<T>> Create() { return AcquireRef(new LiteComPtr<T>()); }
    static Ref<LiteComPtr<T>> Create(ComPtr<T> obj) {
        return AcquireRef(new LiteComPtr<T>(std::move(obj)));
    }

    LiteComPtr() = default;

    LiteComPtr& operator=(ComPtr<T> obj) {
        mObj = std::move(obj);
        return *this;
    }

    // Supports e.g. assigning a ComPtr<ID3D11UnorderedAccessView1> into a
    // LiteComPtr<ID3D11UnorderedAccessView>, matching the upcast + one extra COM AddRef that
    // WRL's ComPtr converting constructor does.
    template <typename U>
    LiteComPtr& operator=(ComPtr<U> obj) {
        mObj = std::move(obj);
        return *this;
    }

    T* Get() const { return mObj.Get(); }
    T* operator->() const { return mObj.Get(); }
    T* const* GetAddressOf() const { return mObj.GetAddressOf(); }

  private:
    explicit LiteComPtr(ComPtr<T> obj) : mObj(std::move(obj)) {}

    ComPtr<T> mObj;
};

}  // namespace dawn::native::d3d11

#endif  // SRC_DAWN_NATIVE_D3D11_COMUTILS_H_
