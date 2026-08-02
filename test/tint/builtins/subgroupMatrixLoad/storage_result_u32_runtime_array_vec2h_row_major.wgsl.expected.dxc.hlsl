#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer v : register(t0);
RWByteAddressBuffer v_1 : register(u1);
[numthreads(64, 1, 1)]
void main() {
  uint v_2 = 0u;
  v.GetDimensions(v_2);
  bool v_3 = (((0u + (16u * 7u)) + 8u) <= (v_2 / 4u));
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Load(v, (0u + (select(v_3, 0u, 0u) * 4u)), (select(v_3, 16u, 8u) * 4u), MatrixLayout::RowMajor);
  uint v_4 = 0u;
  v_1.GetDimensions(v_4);
  uint v_5 = asuint(int(0));
  uint v_6 = asuint(int(16));
  bool v_7 = (((v_5 + (v_6 * 7u)) + 8u) <= (v_4 / 4u));
  m.Store(v_1, (0u + (select(v_7, v_5, 0u) * 4u)), (select(v_7, v_6, 8u) * 4u), MatrixLayout::ColMajor);
}

