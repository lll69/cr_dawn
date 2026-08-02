#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer v : register(t0);
RWByteAddressBuffer v_1 : register(u1);
[numthreads(64, 1, 1)]
void main() {
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Load(v, 0u, 64u, MatrixLayout::RowMajor);
  uint v_2 = 0u;
  v_1.GetDimensions(v_2);
  uint v_3 = asuint(int(0));
  uint v_4 = asuint(int(16));
  bool v_5 = (((v_3 + (v_4 * 7u)) + 8u) <= (v_2 / 4u));
  m.Store(v_1, (0u + (select(v_5, v_3, 0u) * 4u)), (select(v_5, v_4, 8u) * 4u), MatrixLayout::ColMajor);
}

