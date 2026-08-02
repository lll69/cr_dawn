#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Splat(int(0));
  uint v_1 = 0u;
  v.GetDimensions(v_1);
  uint v_2 = asuint(int(0));
  bool v_3 = (((v_2 + (16u * 7u)) + 8u) <= (v_1 / 4u));
  m.Store(v, (0u + (select(v_3, v_2, 0u) * 4u)), (select(v_3, 16u, 8u) * 4u), MatrixLayout::RowMajor);
}

