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

#include "src/tint/lang/hlsl/writer/raise/decompose_snorm10_10_10_2.h"

#include <algorithm>
#include <unordered_set>
#include <utility>

#include "src/tint/lang/core/ir/builder.h"
#include "src/tint/lang/core/ir/module.h"
#include "src/tint/lang/core/ir/validator.h"
#include "src/tint/lang/core/type/struct.h"
#include "src/tint/utils/rtti/switch.h"

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

namespace tint::hlsl::writer::raise {
namespace {

struct State {
    core::ir::Module& ir;
    const std::vector<uint32_t>& locations;
    core::ir::Builder b{ir};
    core::type::Manager& ty{ir.Types()};

    void Process() {
        std::unordered_set<uint32_t> emulated_locs(locations.begin(), locations.end());

        for (auto* func : ir.functions) {
            if (!func->IsVertex()) {
                continue;
            }

            Vector<core::ir::FunctionParam*, 8> params_copy = func->Params();
            bool modified_params = false;

            for (size_t i = 0; i < params_copy.Length(); ++i) {
                auto* param = params_copy[i];

                // Case 1: Parameter has Location attribute directly (Tint unittests)
                auto loc = param->Location();
                if (loc.has_value() && emulated_locs.count(loc.value())) {
                    // We create a new parameter to replace the old one. This serves as the raw
                    // input source for the decoder, preventing a circular SSA dependency when we
                    // replace all downstream usages of the old parameter with the decoded value.
                    auto* new_param = b.FunctionParam(param->Type());
                    new_param->SetAttributes(param->Attributes());
                    params_copy[i] = new_param;
                    modified_params = true;

                    param->ResetAttributes();

                    auto* block = func->Block();
                    b.InsertBefore(block->Front(), [&] {
                        auto* decoded = Decode(new_param);
                        param->ReplaceAllUsesWith(decoded);
                    });

                    param->Destroy();
                    continue;
                }

                // Case 2: Parameter is a struct (after ShaderIO transform)
                if (auto* struct_ty = param->Type()->As<core::type::Struct>()) {
                    for (auto* member : struct_ty->Members()) {
                        auto member_loc = member->Attributes().location;
                        if (member_loc.has_value() && emulated_locs.count(member_loc.value())) {
                            uint32_t member_index = member->Index();

                            // Find all Access instructions on this parameter that extract this
                            // member.
                            Vector<core::ir::Access*, 4> accesses;
                            param->ForEachUseUnsorted([&](core::ir::Usage u) {
                                if (auto* access = u.instruction->As<core::ir::Access>(); access && (access->Indices().size() == 1)) 
                                    {
                                        if (auto* const_idx =
                                                access->Indices()[0]->As<core::ir::Constant>()) {
                                            if (const_idx->Value()->ValueAs<uint32_t>() ==
                                                member_index) {
                                                accesses.Push(access);
                                            }
                                        }
                                    }
                                
                            });

                            // Recreate and decode each access locally close to its usage to
                            // minimize register liveness/pressure. Duplicate access decodes will be
                            // merged later by CSE.
                            for (auto* access : accesses) {
                                auto* new_access =
                                    b.Access(access->Result()->Type(), param, u32(member_index));
                                new_access->InsertBefore(access);

                                b.InsertBefore(access, [&] {
                                    auto* decoded = Decode(new_access->Result());
                                    access->Result()->ReplaceAllUsesWith(decoded);
                                });

                                access->Destroy();
                            }
                        }
                    }
                }
            }

            if (modified_params) {
                func->SetParams(params_copy);
            }
        }
    }

    core::ir::InstructionResult* Decode(core::ir::Value* input) {
        // Reconstruct integer values:
        auto* scaled = b.Multiply(input, b.Composite<vec4f>(1023_f, 1023_f, 1023_f, 3_f));
        auto* rounded = b.Call<vec4f>(core::BuiltinFn::kRound, scaled);

        // Sign-extend:
        auto* s32s = b.Convert<vec4i>(rounded);
        auto* shl = b.ShiftLeft(s32s, b.Composite<vec4u>(22_u, 22_u, 22_u, 30_u));
        auto* shr = b.ShiftRight(shl, b.Composite<vec4u>(22_u, 22_u, 22_u, 30_u));

        // Normalize:
        auto* normalized =
            b.Divide(b.Convert<vec4f>(shr), b.Composite<vec4f>(511_f, 511_f, 511_f, 1_f));
        auto* decoded = b.Call<vec4f>(core::BuiltinFn::kMax, normalized,
                                      b.Composite<vec4f>(-1_f, -1_f, -1_f, -1_f));

        return decoded->Result();
    }
};

}  // namespace

Result<SuccessType> DecomposeSnorm10_10_10_2(core::ir::Module& ir,
                                             const std::vector<uint32_t>& locations) {
    AssertValid(ir, "before hlsl.DecomposeSnorm10_10_10_2");

    if (!locations.empty()) {
        State{ir, locations}.Process();
    }

    return Success;
}

}  // namespace tint::hlsl::writer::raise
