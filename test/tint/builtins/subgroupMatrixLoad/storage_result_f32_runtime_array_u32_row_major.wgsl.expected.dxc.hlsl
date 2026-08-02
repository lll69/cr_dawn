#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f32_8x8 = Matrix<ComponentType::F32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer v : register(t0);
RWByteAddressBuffer v_1 : register(u1);
[numthreads(64, 1, 1)]
void main() {
  uint v_2 = 0u;
  v.GetDimensions(v_2);
  uint v_3 = asuint(int(0));
  bool v_4 = (((v_3 + (16u * 7u)) + 8u) <= (v_2 / 4u));
  Matrix_result_f32_8x8 m = Matrix_result_f32_8x8::Load(v, (0u + (select(v_4, v_3, 0u) * 4u)), (select(v_4, 16u, 8u) * 4u), MatrixLayout::RowMajor);
  uint v_5 = 0u;
  v_1.GetDimensions(v_5);
  uint v_6 = asuint(int(0));
  uint v_7 = asuint(int(16));
  bool v_8 = (((v_6 + (v_7 * 7u)) + 8u) <= (v_5 / 4u));
  m.Store(v_1, (0u + (select(v_8, v_6, 0u) * 4u)), (select(v_8, v_7, 8u) * 4u), MatrixLayout::ColMajor);
}

