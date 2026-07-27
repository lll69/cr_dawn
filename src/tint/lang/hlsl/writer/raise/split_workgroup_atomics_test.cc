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

// Preserve outer array indices when splitting atomic members from an array of structures.
TEST_F(SplitWorkgroupAtomicsTest, ArrayOfStructsPreservesAtomicIndexing) {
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

// Lower f16 matrix data to u16 storage while keeping the atomic member separate.
TEST_F(SplitWorkgroupAtomicsTest, F16MatrixDataLowersToU16) {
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
        auto* matrix_column = b.Access(ty.ptr(workgroup, ty.vec4h()), var, 0_u, 0_u);
        b.StoreVectorElement(matrix_column, 0_u, 0_h);

        auto* atomic = b.Access(ty.ptr(workgroup, ty.atomic<u32>()), var, 1_u);
        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic, 0_u);
        b.Call(ty.void_(), core::BuiltinFn::kWorkgroupBarrier);

        b.Call(ty.void_(), core::BuiltinFn::kAtomicStore, atomic, b.Load(input));
        b.Call(ty.void_(), core::BuiltinFn::kWorkgroupBarrier);

        auto* output_column =
            b.Access(ty.ptr(storage, ty.vec4h(), core::Access::kReadWrite), post_out, 0_u, 0_u);
        b.StoreVectorElement(output_column, 0_u, b.LoadVectorElement(matrix_column, 0_u));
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
    %5:ptr<workgroup, vec4<f16>, read_write> = access %out, 0u, 0u
    store_vector_element %5, 0u, 0.0h
    %6:ptr<workgroup, atomic<u32>, read_write> = access %out, 1u
    %7:void = atomicStore %6, 0u
    %8:void = workgroupBarrier
    %9:u32 = load %in
    %10:void = atomicStore %6, %9
    %11:void = workgroupBarrier
    %12:ptr<storage, vec4<f16>, read_write> = access %post_out, 0u, 0u
    %13:f16 = load_vector_element %5, 0u
    store_vector_element %12, 0u, %13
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
    %6:ptr<workgroup, vec4<f16>, read_write> = access %data, 0u, 0u
    store_vector_element %6, 0u, 0.0h
    %7:void = atomicStore %y, 0u
    %8:void = workgroupBarrier
    %9:u32 = load %in
    %10:void = atomicStore %y, %9
    %11:void = workgroupBarrier
    %12:ptr<storage, vec4<f16>, read_write> = access %post_out, 0u, 0u
    %13:f16 = load_vector_element %6, 0u
    store_vector_element %12, 0u, %13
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
        // The selected f16 element is lowered to a u16 array access, while the atomic operations
        // continue to use the separate atomic variable.
        R"(
%main = @compute @workgroup_size(1u, 1u, 1u) func():void {
  $B2: {
    %6:u16 = bitcast<u16> 0.0h
    %7:ptr<workgroup, u16, read_write> = access %data, 0u
    store %7, %6
    %8:void = atomicStore %y, 0u
    %9:void = workgroupBarrier
    %10:u32 = load %in
    %11:void = atomicStore %y, %10
    %12:void = workgroupBarrier
    %13:ptr<storage, vec4<f16>, read_write> = access %post_out, 0u, 0u
    %14:ptr<workgroup, u16, read_write> = access %data, 0u
    %15:u16 = load %14
    %16:f16 = bitcast<f16> %15
    store_vector_element %13, 0u, %16
    %17:ptr<storage, u32, read_write> = access %post_out, 1u
    %18:u32 = atomicLoad %y
    store %17, %18
    ret
  }
}
)";
    EXPECT_EQ(decomposed, str());
}

}  // namespace
}  // namespace tint::hlsl::writer::raise
