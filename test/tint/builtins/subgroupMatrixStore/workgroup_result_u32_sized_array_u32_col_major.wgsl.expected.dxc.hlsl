#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint v[1024];
void main_inner(uint tint_local_index) {
  {
    uint v_1 = 0u;
    v_1 = tint_local_index;
    while(true) {
      uint v_2 = v_1;
      if ((v_2 >= 1024u)) {
        break;
      }
      v[v_2] = 0u;
      {
        v_1 = (v_2 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Splat(0u);
  m.Store(v, asuint(int(0)), 16u, MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

