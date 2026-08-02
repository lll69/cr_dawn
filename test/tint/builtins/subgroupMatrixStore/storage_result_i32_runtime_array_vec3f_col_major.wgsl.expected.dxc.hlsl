#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Splat(int(0));
  uint v_1 = 0u;
  v.GetDimensions(v_1);
  uint v_2 = tint_div_u32(((v_1 / 16u) * 16u), 4u);
  bool v_3 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 4u) + 8u) <= v_2);
  m.Store(v, (0u + (select(v_3, 0u, 0u) * 4u)), (select(v_3, 16u, 2u) * 4u), MatrixLayout::ColMajor);
}

