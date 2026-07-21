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

#include "src/tint/lang/core/ir/transform/simplify_non_hostshareable_structs.h"

#include "src/tint/lang/core/ir/function.h"
#include "src/tint/lang/core/ir/transform/helper_test.h"

namespace tint::core::ir::transform {
namespace {

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

using IR_SimplifyNonHostshareableStructsTest = TransformTest;

TEST_F(IR_SimplifyNonHostshareableStructsTest, NoChangeWorkgroup) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 4u, 4u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 16u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = src;

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, AlignWorkgroup) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 16384u, 4u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 16u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16384) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, SizeWorkgroup) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 16u, 128u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 128u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, AlignAndSizeWorkgroup) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 16384u, 128u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 128u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16384) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, NoChangeWorkgroupAndStorage) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 4u, 4u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 16u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    core::ir::Var* var_t = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));

        var_t = b.Var("t", ty.ptr(storage, s_ty));
        var_t->SetBindingPoint(0, 0);
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Phony(var_t);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = src;

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, AlignWorkgroupAndStorage) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 16384u, 4u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 16u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    core::ir::Var* var_t = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));

        var_t = b.Var("t", ty.ptr(storage, s_ty));
        var_t->SetBindingPoint(0, 0);
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Phony(var_t);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16384) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16384) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

S_nonshared = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S_nonshared, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, SizeWorkgroupAndStorage) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 4u, 128u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 128u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    core::ir::Var* var_t = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));

        var_t = b.Var("t", ty.ptr(storage, s_ty));
        var_t->SetBindingPoint(0, 0);
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Phony(var_t);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

S_nonshared = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S_nonshared, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

TEST_F(IR_SimplifyNonHostshareableStructsTest, AlignAndSizeWorkgroupAndStorage) {
    mod.properties.Add(core::ir::Property::kAllowPhonyInstructions);

    Vector<const core::type::StructMember*, 1> s_members{
        ty.Get<core::type::StructMember>(mod.symbols.New("x"), ty.f32(), 0u, 0u, 16384u, 128u,
                                         core::IOAttributes{}),
        ty.Get<core::type::StructMember>(mod.symbols.New("y"), ty.vec3f(), 1u, 128u, 16u, 12u,
                                         core::IOAttributes{}),
    };
    const core::type::Struct* s_ty = ty.Struct(mod.symbols.New("S"), s_members);

    core::ir::Var* var_a = nullptr;
    core::ir::Var* var_b = nullptr;
    core::ir::Var* var_c = nullptr;

    core::ir::Var* var_t = nullptr;

    b.Append(mod.root_block, [&] {
        var_a = b.Var("a", ty.ptr(workgroup, ty.f32()));
        var_b = b.Var("b", ty.ptr(workgroup, s_ty));
        var_c = b.Var("c", ty.ptr(workgroup, ty.f32()));

        var_t = b.Var("t", ty.ptr(storage, s_ty));
        var_t->SetBindingPoint(0, 0);
    });

    core::ir::Function* func = b.Function("foo", ty.void_());
    b.Append(func->Block(), [&] {
        b.Phony(var_a);
        b.Phony(var_b);
        b.Phony(var_c);
        b.Phony(var_t);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(16384) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(16384) {
  x:f32 @offset(0) @size(128)
  y:vec3<f32> @offset(128)
}

S_nonshared = struct @align(16) {
  x:f32 @offset(0)
  y:vec3<f32> @offset(16)
}

$B1: {  # root
  %a:ptr<workgroup, f32, read_write> = var undef
  %b:ptr<workgroup, S_nonshared, read_write> = var undef
  %c:ptr<workgroup, f32, read_write> = var undef
  %t:ptr<storage, S, read_write> = var undef @binding_point(0, 0)
}

%foo = func():void {
  $B2: {
    undef = phony %a
    undef = phony %b
    undef = phony %c
    undef = phony %t
    ret
  }
}
)";

    Run(SimplifyNonHostshareableStructs);

    EXPECT_EQ(expect, str());
}

}  // namespace
}  // namespace tint::core::ir::transform
