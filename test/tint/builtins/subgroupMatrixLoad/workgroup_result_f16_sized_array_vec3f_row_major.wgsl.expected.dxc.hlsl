SKIP: FAILED

DXC validation failure:
hlsl.hlsl:35:29: error: no matching function for call to 'Load'
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Load(v, ((0u / 4u) + ((0u * 16u) / 4u)), ((16u * 16u) / 4u), MatrixLayout::RowMajor);
                            ^~~~~~~~~~~~~~~~~~~~~~~~~~~
<built-in:hlsl>/dx/linalg.h:263:31: note: candidate function [with Align = 128] not viable: no known conversion from 'uint __attribute__((address_space(3)))[4096]' to 'ByteAddressBuffer' for 1st argument
  [[nodiscard]] static Matrix Load(ByteAddressBuffer Res, uint StartOffset,
                              ^
<built-in:hlsl>/dx/linalg.h:272:31: note: candidate function [with Align = 128] not viable: no known conversion from 'uint __attribute__((address_space(3)))[4096]' to 'RWByteAddressBuffer' for 1st argument
  [[nodiscard]] static Matrix Load(RWByteAddressBuffer Res, uint StartOffset,
                              ^
<built-in:hlsl>/dx/linalg.h:282:7: note: candidate template ignored: disabled by 'enable_if' [with T = unsigned int, Size = 4096]
      (hlsl::is_same<typename hlsl::strip_vector_type<T>::type,
      ^

#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint v[4096];
RWByteAddressBuffer v_1 : register(u1);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

void main_inner(uint tint_local_index) {
  {
    uint v_2 = 0u;
    v_2 = tint_local_index;
    while(true) {
      uint v_3 = v_2;
      if ((v_3 >= 1024u)) {
        break;
      }
      uint v_4 = ((v_3 * 16u) / 4u);
      v[v_4] = asuint((0.0f).xxx.x);
      uint v_5 = (v_4 + 1u);
      v[v_5] = asuint((0.0f).xxx.y);
      v[(v_5 + 1u)] = asuint((0.0f).xxx.z);
      {
        v_2 = (v_3 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Load(v, ((0u / 4u) + ((0u * 16u) / 4u)), ((16u * 16u) / 4u), MatrixLayout::RowMajor);
  uint v_6 = 0u;
  v_1.GetDimensions(v_6);
  uint v_7 = tint_div_u32(((v_6 / 4u) * 4u), 2u);
  uint v_8 = asuint(int(0));
  uint v_9 = asuint(int(16));
  bool v_10 = ((tint_div_u32(((v_8 + (v_9 * 7u)) * 4u), 2u) + 8u) <= v_7);
  m.Store(v_1, (0u + (select(v_10, v_8, 0u) * 2u)), (select(v_10, v_9, 4u) * 2u), MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}


tint executable returned error: exit status 1
