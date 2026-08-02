#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint v[4096];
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
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Load(v, ((0u / 4u) + ((asuint(int(0)) * 16u) / 4u)), ((16u * 16u) / 4u), MatrixLayout::ColMajor);
  uint v_6 = 0u;
  v_1.GetDimensions(v_6);
  uint v_7 = asuint(int(0));
  uint v_8 = asuint(int(16));
  bool v_9 = (((v_7 + (v_8 * 7u)) + 8u) <= (v_6 / 4u));
  m.Store(v_1, (0u + (select(v_9, v_7, 0u) * 4u)), (select(v_9, v_8, 8u) * 4u), MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

