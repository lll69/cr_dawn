#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer v : register(t0);
RWByteAddressBuffer v_1 : register(u1);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  uint v_2 = 0u;
  v.GetDimensions(v_2);
  uint v_3 = tint_div_u32(((v_2 / 16u) * 16u), 4u);
  uint v_4 = asuint(int(0));
  bool v_5 = ((tint_div_u32(((v_4 + (16u * 7u)) * 16u), 4u) + 8u) <= v_3);
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Load(v, (0u + (select(v_5, v_4, 0u) * 4u)), (select(v_5, 16u, 2u) * 4u), MatrixLayout::RowMajor);
  uint v_6 = 0u;
  v_1.GetDimensions(v_6);
  uint v_7 = asuint(int(0));
  uint v_8 = asuint(int(16));
  bool v_9 = (((v_7 + (v_8 * 7u)) + 8u) <= (v_6 / 4u));
  m.Store(v_1, (0u + (select(v_9, v_7, 0u) * 4u)), (select(v_9, v_8, 8u) * 4u), MatrixLayout::ColMajor);
}

