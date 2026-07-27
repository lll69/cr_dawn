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

#include "src/tint/lang/hlsl/writer/raise/split_workgroup_atomics.h"

#include <gtest/gtest.h>

#include "src/tint/lang/core/fluent_types.h"
#include "src/tint/lang/core/ir/function.h"
#include "src/tint/lang/core/ir/transform/decompose_access.h"
#include "src/tint/lang/core/ir/transform/helper_test.h"
#include "src/tint/lang/core/number.h"
#include "src/tint/lang/core/type/atomic.h"

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

namespace tint::hlsl::writer::raise {
namespace {

using SplitWorkgroupAtomicsTest = core::ir::transform::TransformTest;

// Workgroup variables without atomics are not modified.
TEST_F(SplitWorkgroupAtomicsTest, NoAtomics) {
    auto* str_ty = ty.Struct(mod.symbols.New("S"), {
                                                       {mod.symbols.New("a"), ty.u32()},
                                                       {mod.symbols.New("b"), ty.f32()},
                                                   });

    auto* var = b.Var("wg", ty.ptr(workgroup, str_ty));
    mod.root_block->Append(var);

    auto* func = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kCompute);
    func->SetWorkgroupSize(b.Constant(1_u), b.Constant(1_u), b.Constant(1_u));
    b.Append(func->Block(), [&] {
        auto* ptr = b.Access(ty.ptr(workgroup, ty.u32()), var, 0_u);
        b.Store(ptr, 42_u);
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(4) {
  a:u32 @offset(0)
  b:f32 @offset(4)
}

$B1: {  # root
  %wg:ptr<workgroup, S, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %3:ptr<workgroup, u32, read_write> = access %wg, 0u
    store %3, 42u
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = src;
    Run(SplitWorkgroupAtomics);
    EXPECT_EQ(expect, str());
}

// Split a simple structure with one atomic member.
TEST_F(SplitWorkgroupAtomicsTest, SimpleStructWithAtomic) {
    auto* str_ty =
        ty.Struct(mod.symbols.New("S"), {
                                            {mod.symbols.New("data"), ty.u32()},
                                            {mod.symbols.New("counter"), ty.atomic<u32>()},
                                        });

    auto* var = b.Var("wg", ty.ptr(workgroup, str_ty));
    mod.root_block->Append(var);

    auto* func = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kCompute);
    func->SetWorkgroupSize(b.Constant(1_u), b.Constant(1_u), b.Constant(1_u));
    b.Append(func->Block(), [&] {
        // Non-atomic access.
        auto* data_ptr = b.Access(ty.ptr(workgroup, ty.u32()), var, 0_u);
        b.Store(data_ptr, 1_u);

        // Atomic access.
        auto* atomic_ptr = b.Access(ty.ptr(workgroup, ty.atomic<u32>()), var, 1_u);
        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic_ptr, 0_u);

        b.Return(func);
    });

    auto* src = R"(
S = struct @align(4) {
  data:u32 @offset(0)
  counter:atomic<u32> @offset(4)
}

$B1: {  # root
  %wg:ptr<workgroup, S, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %3:ptr<workgroup, u32, read_write> = access %wg, 0u
    store %3, 1u
    %4:ptr<workgroup, atomic<u32>, read_write> = access %wg, 1u
    %5:void = atomicStore %4, 0u
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(4) {
  data:u32 @offset(0)
  counter:atomic<u32> @offset(4)
}

S_data = struct @align(4) {
  data:u32 @offset(0)
  counter:u32 @offset(4)
}

$B1: {  # root
  %counter:ptr<workgroup, atomic<u32>, read_write> = var undef
  %data:ptr<workgroup, S_data, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %4:ptr<workgroup, u32, read_write> = access %data, 0u
    store %4, 1u
    %5:void = atomicStore %counter, 0u
    ret
  }
}
)";
    Run(SplitWorkgroupAtomics);
    EXPECT_EQ(expect, str());
}

// Preserve the layout of a mat4x4<f16> followed by an atomic<u32> while splitting the atomic.
TEST_F(SplitWorkgroupAtomicsTest, Mat4x4F16WithAtomic) {
    mod.properties.Add(core::ir::Property::kAllow16BitFloats);

    auto* str_ty = ty.Struct(mod.symbols.New("S"), {
                                                       {mod.symbols.New("x"), ty.mat4x4<f16>()},
                                                       {mod.symbols.New("y"), ty.atomic<u32>()},
                                                   });
    auto* output_ty =
        ty.Struct(mod.symbols.New("S_output"), {
                                                   {mod.symbols.New("x"), ty.mat4x4<f16>()},
                                                   {mod.symbols.New("y"), ty.u32()},
                                               });

    auto* input = b.Var<storage, u32, core::Access::kRead>("in");
    input->SetBindingPoint(0, 0);
    mod.root_block->Append(input);
    auto* post_out = b.Var("post_out", ty.ptr(storage, output_ty, core::Access::kReadWrite));
    post_out->SetBindingPoint(0, 1);
    mod.root_block->Append(post_out);
    auto* var = b.Var("out", ty.ptr(workgroup, str_ty));
    mod.root_block->Append(var);

    auto* func = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kCompute);
    func->SetWorkgroupSize(b.Constant(1_u), b.Constant(1_u), b.Constant(1_u));
    b.Append(func->Block(), [&] {
        auto* matrix = b.Access(ty.ptr(workgroup, ty.mat4x4<f16>()), var, 0_u);
        b.Store(matrix, b.Zero(ty.mat4x4<f16>()));

        auto* atomic = b.Access(ty.ptr(workgroup, ty.atomic<u32>()), var, 1_u);
        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic, 0_u);
        b.Call(ty.void_(), core::BuiltinFn::kWorkgroupBarrier);

        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic, b.Load(input));
        b.Call(ty.void_(), core::BuiltinFn::kWorkgroupBarrier);

        auto* output_matrix =
            b.Access(ty.ptr(storage, ty.mat4x4<f16>(), core::Access::kReadWrite), post_out, 0_u);
        b.Store(output_matrix, b.Load(matrix));
        auto* output_atomic =
            b.Access(ty.ptr(storage, ty.u32(), core::Access::kReadWrite), post_out, 1_u);
        b.Store(output_atomic, b.Call(ty.u32(), core::BuiltinFn::kAtomicLoad, atomic));
        b.Return(func);
    });

    auto* src = R"(
S = struct @align(8) {
  x:mat4x4<f16> @offset(0)
  y:atomic<u32> @offset(32)
}

S_output = struct @align(8) {
  x_1:mat4x4<f16> @offset(0)
  y_1:u32 @offset(32)
}

$B1: {  # root
  %in:ptr<storage, u32, read> = var undef @binding_point(0, 0)
  %post_out:ptr<storage, S_output, read_write> = var undef @binding_point(0, 1)
  %out:ptr<workgroup, S, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %5:ptr<workgroup, mat4x4<f16>, read_write> = access %out, 0u
    store %5, mat4x4<f16>(vec4<f16>(0.0h))
    %6:ptr<workgroup, atomic<u32>, read_write> = access %out, 1u
    %7:void = atomicStore %6, 0u
    %8:void = workgroupBarrier
    %9:u32 = load %in
    %10:void = atomicStore %6, %9
    %11:void = workgroupBarrier
    %12:ptr<storage, mat4x4<f16>, read_write> = access %post_out, 0u
    %13:mat4x4<f16> = load %5
    store %12, %13
    %14:ptr<storage, u32, read_write> = access %post_out, 1u
    %15:u32 = atomicLoad %6
    store %14, %15
    ret
  }
}
)";
    ASSERT_EQ(src, str());

    auto* expect = R"(
S = struct @align(8) {
  x:mat4x4<f16> @offset(0)
  y:atomic<u32> @offset(32)
}

S_output = struct @align(8) {
  x_1:mat4x4<f16> @offset(0)
  y_1:u32 @offset(32)
}

S_data = struct @align(8) {
  x:mat4x4<f16> @offset(0)
  y:u32 @offset(32)
}

$B1: {  # root
  %in:ptr<storage, u32, read> = var undef @binding_point(0, 0)
  %post_out:ptr<storage, S_output, read_write> = var undef @binding_point(0, 1)
  %y:ptr<workgroup, atomic<u32>, read_write> = var undef
  %data:ptr<workgroup, S_data, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %6:ptr<workgroup, mat4x4<f16>, read_write> = access %data, 0u
    store %6, mat4x4<f16>(vec4<f16>(0.0h))
    %7:void = atomicStore %y, 0u
    %8:void = workgroupBarrier
    %9:u32 = load %in
    %10:void = atomicStore %y, %9
    %11:void = workgroupBarrier
    %12:ptr<storage, mat4x4<f16>, read_write> = access %post_out, 0u
    %13:mat4x4<f16> = load %6
    store %12, %13
    %14:ptr<storage, u32, read_write> = access %post_out, 1u
    %15:u32 = atomicLoad %y
    store %14, %15
    ret
  }
}
)";
    Run(SplitWorkgroupAtomics);
    EXPECT_EQ(expect, str());

    core::ir::transform::DecomposeAccessOptions options{.workgroup = true};
    Run(core::ir::transform::DecomposeAccess, options);

    auto* decomposed =
        // The storage input and output remain unchanged. The workgroup data is lowered to a
        // layout-preserving u16 array, while the atomic member is split into a separate variable.
        R"(
S = struct @align(8) {
  x:mat4x4<f16> @offset(0)
  y:atomic<u32> @offset(32)
}

S_output = struct @align(8) {
  x_1:mat4x4<f16> @offset(0)
  y_1:u32 @offset(32)
}

S_data = struct @align(8) {
  x:mat4x4<f16> @offset(0)
  y:u32 @offset(32)
}

$B1: {  # root
  %in:ptr<storage, u32, read> = var undef @binding_point(0, 0)
  %post_out:ptr<storage, S_output, read_write> = var undef @binding_point(0, 1)
  %y:ptr<workgroup, atomic<u32>, read_write> = var undef
  %data:ptr<workgroup, array<u16, 20>, read_write> = var undef
}
)"
        // The entry point accesses the matrix through helper functions, preserves both workgroup
        // barriers, and writes the matrix and atomic value to the storage output field by field.
        R"(
%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %6:void = call %7, 0u, mat4x4<f16>(vec4<f16>(0.0h))
    %8:void = atomicStore %y, 0u
    %9:void = workgroupBarrier
    %10:u32 = load %in
    %11:void = atomicStore %y, %10
    %12:void = workgroupBarrier
    %13:ptr<storage, mat4x4<f16>, read_write> = access %post_out, 0u
    %14:mat4x4<f16> = call %15, 0u
    store %13, %14
    %16:ptr<storage, u32, read_write> = access %post_out, 1u
    %17:u32 = atomicLoad %y
    store %16, %17
    ret
  }
}
)"
        // Load 16 u16 elements, convert each group of four back to a vec4<f16>, and reconstruct the
        // mat4x4<f16> value.
        R"(%15 = func(%start_byte_offset:u32):mat4x4<f16> {
  $B3: {
    %19:u32 = div %start_byte_offset, 2u
    %20:ptr<workgroup, u16, read_write> = access %data, %19
    %21:u16 = load %20
    %22:u32 = add %19, 1u
    %23:ptr<workgroup, u16, read_write> = access %data, %22
    %24:u16 = load %23
    %25:u32 = add %22, 1u
    %26:ptr<workgroup, u16, read_write> = access %data, %25
    %27:u16 = load %26
    %28:u32 = add %25, 1u
    %29:ptr<workgroup, u16, read_write> = access %data, %28
    %30:u16 = load %29
    %31:vec4<u16> = construct %21, %24, %27, %30
    %32:vec4<f16> = bitcast<vec4<f16>> %31
    %33:u32 = add 8u, %start_byte_offset
    %34:u32 = div %33, 2u
    %35:ptr<workgroup, u16, read_write> = access %data, %34
    %36:u16 = load %35
    %37:u32 = add %34, 1u
    %38:ptr<workgroup, u16, read_write> = access %data, %37
    %39:u16 = load %38
    %40:u32 = add %37, 1u
    %41:ptr<workgroup, u16, read_write> = access %data, %40
    %42:u16 = load %41
    %43:u32 = add %40, 1u
    %44:ptr<workgroup, u16, read_write> = access %data, %43
    %45:u16 = load %44
    %46:vec4<u16> = construct %36, %39, %42, %45
    %47:vec4<f16> = bitcast<vec4<f16>> %46
    %48:u32 = add 16u, %start_byte_offset
    %49:u32 = div %48, 2u
    %50:ptr<workgroup, u16, read_write> = access %data, %49
    %51:u16 = load %50
    %52:u32 = add %49, 1u
    %53:ptr<workgroup, u16, read_write> = access %data, %52
    %54:u16 = load %53
    %55:u32 = add %52, 1u
    %56:ptr<workgroup, u16, read_write> = access %data, %55
    %57:u16 = load %56
    %58:u32 = add %55, 1u
    %59:ptr<workgroup, u16, read_write> = access %data, %58
    %60:u16 = load %59
    %61:vec4<u16> = construct %51, %54, %57, %60
    %62:vec4<f16> = bitcast<vec4<f16>> %61
    %63:u32 = add 24u, %start_byte_offset
    %64:u32 = div %63, 2u
    %65:ptr<workgroup, u16, read_write> = access %data, %64
    %66:u16 = load %65
    %67:u32 = add %64, 1u
    %68:ptr<workgroup, u16, read_write> = access %data, %67
    %69:u16 = load %68
    %70:u32 = add %67, 1u
    %71:ptr<workgroup, u16, read_write> = access %data, %70
    %72:u16 = load %71
    %73:u32 = add %70, 1u
    %74:ptr<workgroup, u16, read_write> = access %data, %73
    %75:u16 = load %74
    %76:vec4<u16> = construct %66, %69, %72, %75
    %77:vec4<f16> = bitcast<vec4<f16>> %76
    %78:mat4x4<f16> = construct %32, %47, %62, %77
    ret %78
  }
}
)"
        // Split the matrix into columns and elements, convert each f16 to u16, and store all 16
        // elements in the decomposed workgroup array.
        R"(%7 = func(%start_byte_offset_1:u32, %object:mat4x4<f16>):void {  # %start_byte_offset_1: 'start_byte_offset'
  $B4: {
    %81:vec4<f16> = access %object, 0u
    %82:u32 = div %start_byte_offset_1, 2u
    %83:f16 = access %81, 0u
    %84:u16 = bitcast<u16> %83
    %85:ptr<workgroup, u16, read_write> = access %data, %82
    store %85, %84
    %86:u32 = add %82, 1u
    %87:f16 = access %81, 1u
    %88:u16 = bitcast<u16> %87
    %89:ptr<workgroup, u16, read_write> = access %data, %86
    store %89, %88
    %90:u32 = add %86, 1u
    %91:f16 = access %81, 2u
    %92:u16 = bitcast<u16> %91
    %93:ptr<workgroup, u16, read_write> = access %data, %90
    store %93, %92
    %94:u32 = add %90, 1u
    %95:f16 = access %81, 3u
    %96:u16 = bitcast<u16> %95
    %97:ptr<workgroup, u16, read_write> = access %data, %94
    store %97, %96
    %98:u32 = add 8u, %start_byte_offset_1
    %99:vec4<f16> = access %object, 1u
    %100:u32 = div %98, 2u
    %101:f16 = access %99, 0u
    %102:u16 = bitcast<u16> %101
    %103:ptr<workgroup, u16, read_write> = access %data, %100
    store %103, %102
    %104:u32 = add %100, 1u
    %105:f16 = access %99, 1u
    %106:u16 = bitcast<u16> %105
    %107:ptr<workgroup, u16, read_write> = access %data, %104
    store %107, %106
    %108:u32 = add %104, 1u
    %109:f16 = access %99, 2u
    %110:u16 = bitcast<u16> %109
    %111:ptr<workgroup, u16, read_write> = access %data, %108
    store %111, %110
    %112:u32 = add %108, 1u
    %113:f16 = access %99, 3u
    %114:u16 = bitcast<u16> %113
    %115:ptr<workgroup, u16, read_write> = access %data, %112
    store %115, %114
    %116:u32 = add 16u, %start_byte_offset_1
    %117:vec4<f16> = access %object, 2u
    %118:u32 = div %116, 2u
    %119:f16 = access %117, 0u
    %120:u16 = bitcast<u16> %119
    %121:ptr<workgroup, u16, read_write> = access %data, %118
    store %121, %120
    %122:u32 = add %118, 1u
    %123:f16 = access %117, 1u
    %124:u16 = bitcast<u16> %123
    %125:ptr<workgroup, u16, read_write> = access %data, %122
    store %125, %124
    %126:u32 = add %122, 1u
    %127:f16 = access %117, 2u
    %128:u16 = bitcast<u16> %127
    %129:ptr<workgroup, u16, read_write> = access %data, %126
    store %129, %128
    %130:u32 = add %126, 1u
    %131:f16 = access %117, 3u
    %132:u16 = bitcast<u16> %131
    %133:ptr<workgroup, u16, read_write> = access %data, %130
    store %133, %132
    %134:u32 = add 24u, %start_byte_offset_1
    %135:vec4<f16> = access %object, 3u
    %136:u32 = div %134, 2u
    %137:f16 = access %135, 0u
    %138:u16 = bitcast<u16> %137
    %139:ptr<workgroup, u16, read_write> = access %data, %136
    store %139, %138
    %140:u32 = add %136, 1u
    %141:f16 = access %135, 1u
    %142:u16 = bitcast<u16> %141
    %143:ptr<workgroup, u16, read_write> = access %data, %140
    store %143, %142
    %144:u32 = add %140, 1u
    %145:f16 = access %135, 2u
    %146:u16 = bitcast<u16> %145
    %147:ptr<workgroup, u16, read_write> = access %data, %144
    store %147, %146
    %148:u32 = add %144, 1u
    %149:f16 = access %135, 3u
    %150:u16 = bitcast<u16> %149
    %151:ptr<workgroup, u16, read_write> = access %data, %148
    store %151, %150
    ret
  }
}
)";
    EXPECT_EQ(decomposed, str());
}

// Split an array of structures with atomic members.
TEST_F(SplitWorkgroupAtomicsTest, ArrayOfStructWithAtomic) {
    auto* str_ty =
        ty.Struct(mod.symbols.New("S"), {
                                            {mod.symbols.New("value"), ty.f32()},
                                            {mod.symbols.New("counter"), ty.atomic<u32>()},
                                        });

    auto* arr_ty = ty.array(str_ty, 4);
    auto* var = b.Var("wg", ty.ptr(workgroup, arr_ty));
    mod.root_block->Append(var);

    auto* func = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kCompute);
    func->SetWorkgroupSize(b.Constant(1_u), b.Constant(1_u), b.Constant(1_u));
    b.Append(func->Block(), [&] {
        // Non-atomic access: wg[0].value.
        auto* val_ptr = b.Access(ty.ptr(workgroup, ty.f32()), var, 0_u, 0_u);
        b.Store(val_ptr, 1.0_f);

        // Atomic access: atomicStore(&wg[2].counter, 5u).
        auto* atomic_ptr = b.Access(ty.ptr(workgroup, ty.atomic<u32>()), var, 2_u, 1_u);
        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic_ptr, 5_u);

        b.Return(func);
    });

    auto* src = R"(
S = struct @align(4) {
  value:f32 @offset(0)
  counter:atomic<u32> @offset(4)
}

$B1: {  # root
  %wg:ptr<workgroup, array<S, 4>, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %3:ptr<workgroup, f32, read_write> = access %wg, 0u, 0u
    store %3, 1.0f
    %4:ptr<workgroup, atomic<u32>, read_write> = access %wg, 2u, 1u
    %5:void = atomicStore %4, 5u
    ret
  }
}
)";
    EXPECT_EQ(src, str());

    auto* expect = R"(
S = struct @align(4) {
  value:f32 @offset(0)
  counter:atomic<u32> @offset(4)
}

S_data = struct @align(4) {
  value:f32 @offset(0)
  counter:u32 @offset(4)
}

$B1: {  # root
  %counter:ptr<workgroup, array<atomic<u32>, 4>, read_write> = var undef
  %data:ptr<workgroup, array<S_data, 4>, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %4:ptr<workgroup, f32, read_write> = access %data, 0u, 0u
    store %4, 1.0f
    %5:ptr<workgroup, atomic<u32>, read_write> = access %counter, 2u
    %6:void = atomicStore %5, 5u
    ret
  }
}
)";
    Run(SplitWorkgroupAtomics);
    EXPECT_EQ(expect, str());

    auto* decomposed = R"(
S = struct @align(4) {
  value:f32 @offset(0)
  counter:atomic<u32> @offset(4)
}

S_data = struct @align(4) {
  value:f32 @offset(0)
  counter:u32 @offset(4)
}

$B1: {  # root
  %counter:ptr<workgroup, array<atomic<u32>, 4>, read_write> = var undef
  %data:ptr<workgroup, array<u32, 8>, read_write> = var undef
}

%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %4:u32 = bitcast<u32> 1.0f
    %5:ptr<workgroup, u32, read_write> = access %data, 0u
    store %5, %4
    %6:ptr<workgroup, atomic<u32>, read_write> = access %counter, 2u
    %7:void = atomicStore %6, 5u
    ret
  }
}
)";
    core::ir::transform::DecomposeAccessOptions options{.workgroup = true};
    Run(core::ir::transform::DecomposeAccess, options);
    EXPECT_EQ(decomposed, str());
}

}  // namespace
}  // namespace tint::hlsl::writer::raise
