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

#ifndef SRC_TINT_LANG_CORE_TYPE_SWIZZLE_VIEW_H_
#define SRC_TINT_LANG_CORE_TYPE_SWIZZLE_VIEW_H_

#include <string>

#include "src/tint/lang/core/type/memory_view.h"
#include "src/tint/utils/containers/vector.h"

namespace tint::core::type {

/// A swizzle view type.
class SwizzleView final : public Castable<SwizzleView, MemoryView> {
  public:
    /// Constructor
    /// @param store_type the swizzle's result type
    /// @param object the innermost vector memory view
    /// @param indices the collapsed swizzle indices relative to the innermost vector
    SwizzleView(const Type* store_type,
                const core::type::MemoryView* object,
                tint::Vector<uint32_t, 4> indices);

    /// Destructor
    ~SwizzleView() override;

    /// @returns the innermost vector memory view
    const core::type::MemoryView* Object() const { return object_; }

    /// @returns the collapsed swizzle indices relative to the innermost vector
    const tint::Vector<uint32_t, 4>& Indices() const { return indices_; }

    /// @returns the number of elements in the object vector
    uint32_t FromSize() const;

    /// @returns the number of elements in the swizzle result
    uint32_t ToSize() const;

    /// @param other the other node to compare against
    /// @returns true if the this type is equal to @p other
    bool Equals(const UniqueNode& other) const override;

    /// @returns the name for this type that closely resembles how it would be
    /// declared in WGSL.
    std::string FriendlyName() const override;

    /// @param ctx the clone context
    /// @returns a clone of this type
    SwizzleView* Clone(CloneContext& ctx) const override;

  private:
    const core::type::MemoryView* const object_;
    const tint::Vector<uint32_t, 4> indices_;
};

}  // namespace tint::core::type

#endif  // SRC_TINT_LANG_CORE_TYPE_SWIZZLE_VIEW_H_
