// Copyright 2021 The Dawn & Tint Authors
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

#ifndef SRC_DAWN_WIRE_BUFFERCONSUMER_H_
#define SRC_DAWN_WIRE_BUFFERCONSUMER_H_

#include <cstddef>
#include <new>

#include "partition_alloc/pointers/raw_ptr.h"
#include "src/dawn/common/Constants.h"
#include "src/dawn/common/Math.h"
#include "src/dawn/wire/WireResult.h"
#include "src/utils/compiler.h"
#include "src/utils/span.h"

namespace dawn::wire {

// Wire specific alignment helpers.
template <typename T>
constexpr size_t WireAlignSizeof() {
    return AlignSizeof<T, kWireBufferAlignment>();
}
template <typename T>
std::optional<size_t> WireAlignSizeofN(size_t n) {
    return AlignSizeofN<T, kWireBufferAlignment>(n);
}

// BufferConsumer is a utility class that allows reading bytes from a buffer
// while simultaneously decrementing the amount of remaining space by exactly
// the amount read. It helps prevent bugs where incrementing a pointer and
// decrementing a size value are not kept in sync.
// BufferConsumer also contains bounds checks to prevent reading out-of-bounds.
template <typename BufferT>
class BufferConsumer {
    // TODO(https://crbug.com/528027992): Assert that BufferT is std::byte.
    static_assert(sizeof(BufferT) == 1,
                  "BufferT must be 1-byte, but may have const/volatile qualifiers.");

  public:
    BufferConsumer(Span<BufferT> data) : mData(data) {}
    // TODO(https://crbug.com/528027992): Remove this constructor.
    BufferConsumer(BufferT* buffer, size_t size) : DAWN_UNSAFE_TODO(mData(buffer, size)) {}

    // TODO(https://crbug.com/528027992): Remove this accessor.
    BufferT* Buffer() const { return mData.data(); }
    size_t AvailableSize() const { return mData.size(); }

  protected:
    // Reads `count` objects of type T from the buffer and returns a span to
    // them. This helper mirrors concepts from Chromium's
    // base::subtle::reintepret_span.
    template <typename T>
    WireResult NextN(size_t count, Span<T>* out) {
        size_t byteCount = 0;
        WIRE_TRY(PeekNImpl(count, out, &byteCount));
        mData = mData.subspan(byteCount);
        return WireResult::Success;
    }

    template <typename T>
    WireResult Next(T** data) {
        Span<T> out;
        WIRE_TRY(NextN(1u, &out));
        *data = out.data();
        return WireResult::Success;
    }

    // Reads `count` objects of type T from the buffer and returns a span to
    // them. This helper mirrors concepts from Chromium's
    // base::subtle::reintepret_span. This helper does not increment the internal buffer pointer and
    // is used to facilitate the other helpers. The number of bytes that would be read is also
    // optionally returned in |byteCount|.
    template <typename T>
        requires(
            // Ensure we are not casting away constness.
            (!std::is_const_v<BufferT> || std::is_const_v<T>) &&
            // Ensure we are not casting away volatility.
            (!std::is_volatile_v<BufferT> || std::is_volatile_v<T>))
    WireResult PeekNImpl(size_t count, Span<T>* out, size_t* byteCount = nullptr) {
        // If size is zero then it indicates an overflow.
        auto size = WireAlignSizeofN<T>(count);
        if (!size || *size > mData.size()) {
            return WireResult::FatalError;
        }
        if (byteCount) {
            *byteCount = *size;
        }

        // In C++, one cannot simply reinterpret a span of bytes as a span of
        // `ElementType` and dereference it, unless an object of type `ElementType`
        // actually exists at that memory location.
        //
        // Per [intro.object], casting a pointer does not start the lifetime of an
        // object. Even if the bytes represent a valid object representation, strict
        // adherence to the standard requires explicit object creation. Dereferencing
        // a pointer to an object that hasn't been created is undefined behavior.
        //
        // The proper solution is C++23's `std::start_lifetime_as_array`
        // (see [obj.lifetime]), which explicitly blesses the memory as containing
        // objects of type `ElementType`.
        //
        // [intro.object]: https://eel.is/c++draft/intro.object
        // [obj.lifetime] https://eel.is/c++draft/obj.lifetime
        //
        // std::start_lifetime_as_array is part of C++23, but not yet implemented by
        // CLang as of January 2026. `std::launder` helps with pointer provenance
        // issues, but does not by itself start the lifetime of the object. However,
        // in practice, most compilers implicitly treat this pattern as valid de
        // facto, but it is technically not standard-compliant.
        auto* ptr = std::launder(reinterpret_cast<T*>(mData.subspan(0, *size).data()));
        // SAFETY: Size and alignment is checked above.
        *out = DAWN_UNSAFE_BUFFERS(Span<T>(ptr, count));
        return WireResult::Success;
    }

    // TODO(https://crbug.com/526537224): Use RawSpan instead of Span.
    Span<BufferT> mData;
};

class SerializeBuffer : public BufferConsumer<std::byte> {
  public:
    using BufferConsumer::BufferConsumer;
    // TODO(https://crbug.com/528027992): Remove this constructor.
    SerializeBuffer(void* buffer, size_t size)
        : BufferConsumer(reinterpret_cast<std::byte*>(buffer), size) {}

    using BufferConsumer::Next;
    using BufferConsumer::NextN;
};

class DeserializeBuffer : public BufferConsumer<const volatile std::byte> {
  public:
    using BufferConsumer::BufferConsumer;
    // TODO(https://crbug.com/528027992): Remove this constructor.
    DeserializeBuffer(const volatile void* buffer, size_t size)
        : BufferConsumer(reinterpret_cast<const volatile std::byte*>(buffer), size) {}

    template <typename T>
    WireResult Peek(const volatile T** data) {
        Span<const volatile T> out;
        WIRE_TRY(PeekNImpl(1u, &out));
        *data = out.data();
        return WireResult::Success;
    }

    template <typename T>
    WireResult ReadN(size_t count, Span<const volatile T>* out) {
        return NextN(count, out);
    }

    template <typename T>
    WireResult Read(const volatile T** data) {
        return Next(data);
    }
};

}  // namespace dawn::wire

#endif  // SRC_DAWN_WIRE_BUFFERCONSUMER_H_
