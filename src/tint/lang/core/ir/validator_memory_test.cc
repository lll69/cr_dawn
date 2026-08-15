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

#include <string>
#include <tuple>

#include "gtest/gtest.h"
#include "src/tint/lang/core/enums.h"
#include "src/tint/lang/core/ir/builder.h"
#include "src/tint/lang/core/ir/validator.h"
#include "src/tint/lang/core/ir/validator_test.h"
#include "src/tint/lang/core/number.h"
#include "src/tint/lang/core/type/manager.h"
#include "src/tint/lang/core/type/memory_view.h"

namespace tint::core::ir {

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

TEST_F(IR_ValidatorTest, Load_NotPointer) {
    auto* f = b.Function("foo", ty.void_());
    auto* p = b.FunctionParam("p", ty.vec4u());
    f->SetParams({p});
    b.Append(f->Block(), [&] {
        b.Load(p);
        b.Return(f);
    });

    auto res = ir::Validate(mod);
    ASSERT_NE(res, Success);
    EXPECT_THAT(res.Failure().reason, testing::HasSubstr(R"(from must have a pointer type)"));
}

TEST_F(IR_ValidatorTest, Store_NotPointer) {
    auto* f = b.Function("foo", ty.void_());
    auto* p = b.FunctionParam("p", ty.vec4u());
    f->SetParams({p});
    b.Append(f->Block(), [&] {
        b.Store(p, b.Zero(ty.vec4u()));
        b.Return(f);
    });

    auto res = ir::Validate(mod);
    ASSERT_NE(res, Success);
    EXPECT_THAT(res.Failure().reason, testing::HasSubstr(R"(to must have a pointer type)"));
}

TEST_F(IR_ValidatorTest, LoadVectorElement_NotPointer) {
    auto* f = b.Function("foo", ty.void_());
    auto* p = b.FunctionParam("p", ty.vec4u());
    f->SetParams({p});
    b.Append(f->Block(), [&] {
        auto* v = b.Var("v", ty.ptr(function, ty.vec4u()));
        auto* lve = b.LoadVectorElement(v, 0_u);
        lve->SetOperand(0, p);
        b.Return(f);
    });

    auto res = ir::Validate(mod);
    ASSERT_NE(res, Success);
    EXPECT_THAT(res.Failure().reason, testing::HasSubstr(R"(from must have a pointer type)"));
}

TEST_F(IR_ValidatorTest, StoreVectorElement_NotPointer) {
    auto* f = b.Function("foo", ty.void_());
    auto* p = b.FunctionParam("p", ty.vec4u());
    f->SetParams({p});
    b.Append(f->Block(), [&] {
        auto* v = b.Var("v", ty.ptr(function, ty.vec4u()));
        auto* sve = b.StoreVectorElement(v, 0_u, b.Zero(ty.u32()));
        sve->SetOperand(0, p);
        b.Return(f);
    });

    auto res = ir::Validate(mod);
    ASSERT_NE(res, Success);
    EXPECT_THAT(res.Failure().reason, testing::HasSubstr(R"(to must have a pointer type)"));
}

}  // namespace tint::core::ir
