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

#include "src/tint/lang/msl/writer/raise/scalarize_bool_vector_dynamic_stores.h"

#include "src/tint/lang/core/fluent_types.h"
#include "src/tint/lang/core/ir/builder.h"
#include "src/tint/lang/core/ir/module.h"
#include "src/tint/lang/core/ir/validator.h"
#include "src/tint/lang/core/number.h"
#include "src/tint/lang/core/type/vector.h"
#include "src/tint/utils/ice/ice.h"

namespace tint::msl::writer::raise {

namespace {

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

struct State {
    core::ir::Module& ir;
    core::ir::Builder b{ir};
    core::type::Manager& ty{ir.Types()};

    bool IsConstant(core::ir::Value* value) {
        if (value->Is<core::ir::Constant>()) {
            return true;
        }
        if (auto* result = value->As<core::ir::InstructionResult>()) {
            if (auto* let = result->Instruction()->As<core::ir::Let>()) {
                if (let->Value()->Is<core::ir::Constant>()) {
                    return true;
                }
            }
        }
        return false;
    }

    void Run() {
        Vector<core::ir::StoreVectorElement*, 16> stores;
        for (auto* inst : ir.Instructions()) {
            if (auto* sve = inst->As<core::ir::StoreVectorElement>()) {
                // We only care about dynamic indices on boolean vectors
                if (!IsConstant(sve->Index())) {
                    auto* to_ptr = sve->To()->Type()->As<core::type::Pointer>();
                    if (to_ptr && to_ptr->StoreType()->IsBoolVector()) {
                        stores.Push(sve);
                    }
                }
            }
        }

        for (auto* store : stores) {
            b.InsertBefore(store, [&] {
                auto* vec_param = store->To();
                auto* index_param = store->Index();
                auto* value_param = store->Value();

                auto* to_ptr = vec_param->Type()->As<core::type::Pointer>();
                auto* vec_ty = to_ptr->StoreType()->As<core::type::Vector>();

                // e.g. "0,1,2" for vec3
                Vector<core::ir::Value*, 4> select_indices;
                switch (vec_ty->Width()) {
                    case 2:
                        select_indices = b.Values(0_u, 1_u);
                        break;
                    case 3:
                        select_indices = b.Values(0_u, 1_u, 2_u);
                        break;
                    case 4:
                        select_indices = b.Values(0_u, 1_u, 2_u, 3_u);
                        break;
                    default:
                        TINT_UNREACHABLE() << "unsupported vector width";
                }

                auto* false_val = b.Load(vec_param);
                auto* true_val = b.Construct(vec_ty, value_param);

                auto* uint_vec_ty = ty.MatchWidth(ty.u32(), vec_ty);
                auto* lhs =
                    b.Construct(uint_vec_ty, b.InsertConvertIfNeeded(ty.u32(), index_param));
                auto* rhs = b.Construct(uint_vec_ty, select_indices);
                auto* cond = b.Equal(lhs, rhs);

                // Use Select (builtin function)
                auto* result = b.Call(vec_ty, core::BuiltinFn::kSelect, false_val, true_val, cond);
                b.Store(vec_param, result);

                store->Destroy();
            });
        }
    }
};

}  // namespace

Result<SuccessType> ScalarizeBoolVectorDynamicStores(core::ir::Module& module) {
    State state{module};
    state.Run();
    return Success;
}

}  // namespace tint::msl::writer::raise
