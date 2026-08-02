SKIP: FAILED

DXC validation failure:
hlsl.hlsl:29:5: error: no matching member function for call to 'Store'
  m.Store(v, ((0u / 2u) + ((asuint(int(0)) * 4u) / 2u)), ((16u * 4u) / 2u), MatrixLayout::RowMajor);
  ~~^~~~~
<built-in:hlsl>/dx/linalg.h:326:8: note: candidate function [with Align = 128] not viable: no known conversion from 'uint16_t __attribute__((address_space(3)))[2048]' to 'RWByteAddressBuffer' for 1st argument
  void Store(RWByteAddressBuffer Res, uint StartOffset, uint Stride,
       ^
<built-in:hlsl>/dx/linalg.h:334:7: note: candidate template ignored: disabled by 'enable_if' [with T = uint16_t, Size = 2048]
      (hlsl::is_same<typename hlsl::strip_vector_type<T>::type,
      ^

#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint16_t v[2048];
void main_inner(uint tint_local_index) {
  {
    uint v_1 = 0u;
    v_1 = tint_local_index;
    while(true) {
      uint v_2 = v_1;
      if ((v_2 >= 1024u)) {
        break;
      }
      uint v_3 = ((v_2 * 4u) / 2u);
      v[v_3] = asuint16((float16_t(0.0h)).xx.x);
      v[(v_3 + 1u)] = asuint16((float16_t(0.0h)).xx.y);
      {
        v_1 = (v_2 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Splat(int(0));
  m.Store(v, ((0u / 2u) + ((asuint(int(0)) * 4u) / 2u)), ((16u * 4u) / 2u), MatrixLayout::RowMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}


tint executable returned error: exit status 1
