#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_left_f32_8x8 = Matrix<ComponentType::F32, 8, 8, MatrixUse::A, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint v[256];
void main_inner(uint tint_local_index) {
  {
    uint v_1 = 0u;
    v_1 = tint_local_index;
    while(true) {
      uint v_2 = v_1;
      if ((v_2 >= 256u)) {
        break;
      }
      v[((v_2 * 4u) / 4u)] = 0u;
      {
        v_1 = (v_2 + 32u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  uint v_3 = asuint(int(0));
  uint v_4 = asuint(int(8));
  bool v_5 = (((v_3 + (v_4 * 7u)) + 8u) <= ((1024u - 0u) / 4u));
  Matrix_left_f32_8x8 m = Matrix_left_f32_8x8::Load(v, ((0u / 4u) + select(v_5, v_3, 0u)), select(v_5, v_4, 8u), MatrixLayout::ColMajor);
  uint v_6 = asuint(int(0));
  uint v_7 = asuint(int(8));
  bool v_8 = (((v_6 + (v_7 * 7u)) + 8u) <= ((1024u - 0u) / 4u));
  m.Store(v, ((0u / 4u) + select(v_8, v_6, 0u)), select(v_8, v_7, 8u), MatrixLayout::RowMajor);
}

[numthreads(32, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

