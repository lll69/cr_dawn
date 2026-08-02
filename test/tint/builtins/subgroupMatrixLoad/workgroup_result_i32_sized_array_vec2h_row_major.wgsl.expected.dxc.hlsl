SKIP: FAILED

DXC validation failure:
hlsl.hlsl:29:29: error: no matching function for call to 'Load'
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Load(v, ((0u / 2u) + ((asuint(int(0)) * 4u) / 2u)), ((16u * 4u) / 2u), MatrixLayout::RowMajor);
                            ^~~~~~~~~~~~~~~~~~~~~~~~~~~
<built-in:hlsl>/dx/linalg.h:263:31: note: candidate function [with Align = 128] not viable: no known conversion from 'uint16_t __attribute__((address_space(3)))[2048]' to 'ByteAddressBuffer' for 1st argument
  [[nodiscard]] static Matrix Load(ByteAddressBuffer Res, uint StartOffset,
                              ^
<built-in:hlsl>/dx/linalg.h:272:31: note: candidate function [with Align = 128] not viable: no known conversion from 'uint16_t __attribute__((address_space(3)))[2048]' to 'RWByteAddressBuffer' for 1st argument
  [[nodiscard]] static Matrix Load(RWByteAddressBuffer Res, uint StartOffset,
                              ^
<built-in:hlsl>/dx/linalg.h:282:7: note: candidate template ignored: disabled by 'enable_if' [with T = uint16_t, Size = 2048]
      (hlsl::is_same<typename hlsl::strip_vector_type<T>::type,
      ^

#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint16_t v[2048];
RWByteAddressBuffer v_1 : register(u1);
void main_inner(uint tint_local_index) {
  {
    uint v_2 = 0u;
    v_2 = tint_local_index;
    while(true) {
      uint v_3 = v_2;
      if ((v_3 >= 1024u)) {
        break;
      }
      uint v_4 = ((v_3 * 4u) / 2u);
      v[v_4] = asuint16((float16_t(0.0h)).xx.x);
      v[(v_4 + 1u)] = asuint16((float16_t(0.0h)).xx.y);
      {
        v_2 = (v_3 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Load(v, ((0u / 2u) + ((asuint(int(0)) * 4u) / 2u)), ((16u * 4u) / 2u), MatrixLayout::RowMajor);
  uint v_5 = 0u;
  v_1.GetDimensions(v_5);
  uint v_6 = asuint(int(0));
  uint v_7 = asuint(int(16));
  bool v_8 = (((v_6 + (v_7 * 7u)) + 8u) <= (v_5 / 4u));
  m.Store(v_1, (0u + (select(v_8, v_6, 0u) * 4u)), (select(v_8, v_7, 8u) * 4u), MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}


tint executable returned error: exit status 1
