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

#include "src/tint/lang/core/type/swizzle_view.h"

#include <utility>

#include "src/tint/lang/core/type/manager.h"
#include "src/tint/lang/core/type/vector.h"
#include "src/tint/utils/math/hash.h"
#include "src/tint/utils/text/string_stream.h"

TINT_INSTANTIATE_TYPEINFO(tint::core::type::SwizzleView);

namespace tint::core::type {

SwizzleView::SwizzleView(const type::Type* store_type,
                         const core::type::MemoryView* object,
                         tint::Vector<uint32_t, 4> indices)
    : Base(Hash(tint::TypeCode::Of<SwizzleView>().bits, object, indices),
           object->AddressSpace(),
           store_type,
           object->Access()),
      object_(object),
      indices_(std::move(indices)) {
    TINT_ASSERT(object_ != nullptr);
    TINT_ASSERT(object_->StoreType()->Is<core::type::Vector>());
    TINT_ASSERT(2 <= indices_.Length() && indices_.Length() <= 4);
}

bool SwizzleView::Equals(const UniqueNode& other) const {
    if (auto* o = other.As<SwizzleView>()) {
        return o->Object() == Object() && o->Indices() == Indices();
    }
    return false;
}

uint32_t SwizzleView::FromSize() const {
    return object_->StoreType()->As<core::type::Vector>()->Width();
}

uint32_t SwizzleView::ToSize() const {
    return static_cast<uint32_t>(indices_.Length());
}

std::string SwizzleView::FriendlyName() const {
    StringStream out;
    out << "swizzle<";
    if (AddressSpace() != core::AddressSpace::kUndefined) {
        out << AddressSpace() << ", ";
    }
    out << StoreType()->FriendlyName() << ", " << Access();
    out << ", " << FromSize();
    out << ", " << ToSize();
    out << ">";
    return out.str();
}

SwizzleView::~SwizzleView() = default;

SwizzleView* SwizzleView::Clone(CloneContext& ctx) const {
    auto* ty = StoreType()->Clone(ctx);
    auto* obj = object_->Clone(ctx)->As<core::type::MemoryView>();
    return ctx.dst.mgr->Get<SwizzleView>(ty, obj, indices_);
}

}  // namespace tint::core::type
