#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint v[4096];
void main_inner(uint tint_local_index) {
  {
    uint v_1 = 0u;
    v_1 = tint_local_index;
    while(true) {
      uint v_2 = v_1;
      if ((v_2 >= 1024u)) {
        break;
      }
      uint v_3 = ((v_2 * 16u) / 4u);
      v[v_3] = asuint((0.0f).xxx.x);
      uint v_4 = (v_3 + 1u);
      v[v_4] = asuint((0.0f).xxx.y);
      v[(v_4 + 1u)] = asuint((0.0f).xxx.z);
      {
        v_1 = (v_2 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Splat(0u);
  m.Store(v, ((0u / 4u) + ((asuint(int(0)) * 16u) / 4u)), ((16u * 16u) / 4u), MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

