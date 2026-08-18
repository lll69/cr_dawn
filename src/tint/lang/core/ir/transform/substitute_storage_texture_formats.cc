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

#include "src/tint/lang/core/ir/transform/substitute_storage_texture_formats.h"

#include "src/tint/lang/core/ir/builder.h"
#include "src/tint/lang/core/ir/module.h"
#include "src/tint/lang/core/ir/transform/direct_variable_access.h"
#include "src/tint/lang/core/ir/validator.h"
#include "src/tint/lang/core/ir/var.h"
#include "src/tint/lang/core/type/pointer.h"
#include "src/tint/lang/core/type/storage_texture.h"
#include "src/tint/utils/rtti/switch.h"
#include "src/tint/utils/text/string_stream.h"

namespace tint::core::ir::transform {
namespace {

core::TexelFormat ToCoreFormat(StorageTextureFormat format) {
    switch (format) {
        case StorageTextureFormat::kR8Unorm:
            return core::TexelFormat::kR8Unorm;
        case StorageTextureFormat::kR8Snorm:
            return core::TexelFormat::kR8Snorm;
        case StorageTextureFormat::kR8Uint:
            return core::TexelFormat::kR8Uint;
        case StorageTextureFormat::kR8Sint:
            return core::TexelFormat::kR8Sint;
        case StorageTextureFormat::kRg8Unorm:
            return core::TexelFormat::kRg8Unorm;
        case StorageTextureFormat::kRg8Snorm:
            return core::TexelFormat::kRg8Snorm;
        case StorageTextureFormat::kRg8Uint:
            return core::TexelFormat::kRg8Uint;
        case StorageTextureFormat::kRg8Sint:
            return core::TexelFormat::kRg8Sint;
        case StorageTextureFormat::kR16Unorm:
            return core::TexelFormat::kR16Unorm;
        case StorageTextureFormat::kR16Snorm:
            return core::TexelFormat::kR16Snorm;
        case StorageTextureFormat::kR16Uint:
            return core::TexelFormat::kR16Uint;
        case StorageTextureFormat::kR16Sint:
            return core::TexelFormat::kR16Sint;
        case StorageTextureFormat::kR16Float:
            return core::TexelFormat::kR16Float;
        case StorageTextureFormat::kRg16Unorm:
            return core::TexelFormat::kRg16Unorm;
        case StorageTextureFormat::kRg16Snorm:
            return core::TexelFormat::kRg16Snorm;
        case StorageTextureFormat::kRg16Uint:
            return core::TexelFormat::kRg16Uint;
        case StorageTextureFormat::kRg16Sint:
            return core::TexelFormat::kRg16Sint;
        case StorageTextureFormat::kRg16Float:
            return core::TexelFormat::kRg16Float;
        case StorageTextureFormat::kRgba8Unorm:
            return core::TexelFormat::kRgba8Unorm;
        case StorageTextureFormat::kRgba8Snorm:
            return core::TexelFormat::kRgba8Snorm;
        case StorageTextureFormat::kRgba8Uint:
            return core::TexelFormat::kRgba8Uint;
        case StorageTextureFormat::kRgba8Sint:
            return core::TexelFormat::kRgba8Sint;
        case StorageTextureFormat::kBgra8Unorm:
            return core::TexelFormat::kBgra8Unorm;
        case StorageTextureFormat::kRgb10A2Uint:
            return core::TexelFormat::kRgb10A2Uint;
        case StorageTextureFormat::kRgb10A2Unorm:
            return core::TexelFormat::kRgb10A2Unorm;
        case StorageTextureFormat::kRg11B10Ufloat:
            return core::TexelFormat::kRg11B10Ufloat;
        case StorageTextureFormat::kR32Uint:
            return core::TexelFormat::kR32Uint;
        case StorageTextureFormat::kR32Sint:
            return core::TexelFormat::kR32Sint;
        case StorageTextureFormat::kR32Float:
            return core::TexelFormat::kR32Float;
        case StorageTextureFormat::kRg32Uint:
            return core::TexelFormat::kRg32Uint;
        case StorageTextureFormat::kRg32Sint:
            return core::TexelFormat::kRg32Sint;
        case StorageTextureFormat::kRg32Float:
            return core::TexelFormat::kRg32Float;
        case StorageTextureFormat::kRgba16Unorm:
            return core::TexelFormat::kRgba16Unorm;
        case StorageTextureFormat::kRgba16Snorm:
            return core::TexelFormat::kRgba16Snorm;
        case StorageTextureFormat::kRgba16Uint:
            return core::TexelFormat::kRgba16Uint;
        case StorageTextureFormat::kRgba16Sint:
            return core::TexelFormat::kRgba16Sint;
        case StorageTextureFormat::kRgba16Float:
            return core::TexelFormat::kRgba16Float;
        case StorageTextureFormat::kRgba32Uint:
            return core::TexelFormat::kRgba32Uint;
        case StorageTextureFormat::kRgba32Sint:
            return core::TexelFormat::kRgba32Sint;
        case StorageTextureFormat::kRgba32Float:
            return core::TexelFormat::kRgba32Float;
    }
    TINT_UNREACHABLE();
}

struct State {
    Module& ir;
    const StorageTextureFormatMap& formats;
    core::type::Manager& ty{ir.Types()};

    Result<SuccessType> Process() {
        for (auto* inst : *ir.root_block) {
            auto* var = inst->As<Var>();
            if (!var || !var->Alive()) {
                continue;
            }

            auto* storage = var->Result()->Type()->UnwrapPtr()->As<core::type::StorageTexture>();
            if (!storage || !storage->IsFormatless()) {
                continue;
            }

            auto binding_point = var->BindingPoint();
            if (!binding_point) {
                return Failure{"formatless storage texture is missing a binding point"};
            }

            auto format = formats.find(binding_point.value());
            if (format == formats.end()) {
                StringStream err;
                err << "missing exact format for formatless storage texture binding "
                    << binding_point.value();
                return Failure{err.str()};
            }

            auto exact_format = ToCoreFormat(format->second);
            auto* exact_subtype = ty.SubtypeFor(exact_format);
            auto* exact_storage =
                ty.storage_texture(storage->Dim(), exact_format, storage->Access());
            if (!exact_subtype || exact_storage->IsFormatless()) {
                StringStream err;
                err << "invalid exact format " << exact_format
                    << " for formatless storage texture binding " << binding_point.value();
                return Failure{err.str()};
            }
            if (exact_subtype != storage->Type()) {
                StringStream err;
                err << "exact format " << exact_format << " is incompatible with "
                    << storage->FriendlyName() << " at binding " << binding_point.value();
                return Failure{err.str()};
            }

            auto* ptr = var->Result()->Type()->As<core::type::Pointer>();
            TINT_IR_ASSERT(ir, ptr);
            var->Result()->SetType(ty.ptr(ptr->AddressSpace(), exact_storage, ptr->Access()));
            UpdateUses(var->Result());
        }
        return Success;
    }

    void UpdateUses(Value* value) {
        value->ForEachUseUnsorted([&](Usage use) {
            tint::Switch(
                use.instruction,
                [&](Load* load) {
                    load->Result()->SetType(value->Type()->UnwrapPtr());
                    UpdateUses(load->Result());
                },
                [&](Let* let) {
                    let->Result()->SetType(value->Type());
                    UpdateUses(let->Result());
                },
                [&](CoreBuiltinCall*) {},
                [&](UserCall*) {
                    TINT_IR_ICE(ir) << "formatless storage texture parameter was not specialized";
                },
                TINT_ICE_ON_NO_MATCH);
        });
    }
};

bool HasFormatlessStorageTexture(Module& ir) {
    for (auto* inst : *ir.root_block) {
        if (auto* var = inst->As<Var>()) {
            if (auto* storage =
                    var->Result()->Type()->UnwrapPtr()->As<core::type::StorageTexture>()) {
                if (storage->IsFormatless()) {
                    return true;
                }
            }
        }
    }
    return false;
}

}  // namespace

Result<SuccessType> SubstituteStorageTextureFormats(Module& ir,
                                                    const StorageTextureFormatMap& formats) {
    core::ir::AssertValid(ir, "before core.SubstituteStorageTextureFormats");

    if (!HasFormatlessStorageTexture(ir)) {
        return Success;
    }

    DirectVariableAccessConfig config;
    config.transform_handle = HandleTransformLevel::kFull;
    TINT_CHECK_RESULT(DirectVariableAccess(ir, config));

    return State{ir, formats}.Process();
}

}  // namespace tint::core::ir::transform
