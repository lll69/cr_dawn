#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer v : register(t0);
RWByteAddressBuffer v_1 : register(u1);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  uint v_2 = 0u;
  v.GetDimensions(v_2);
  uint v_3 = tint_div_u32(((v_2 / 16u) * 16u), 2u);
  bool v_4 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 2u) + 8u) <= v_3);
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Load(v, (0u + (select(v_4, 0u, 0u) * 2u)), (select(v_4, 16u, 1u) * 2u), MatrixLayout::RowMajor);
  uint v_5 = 0u;
  v_1.GetDimensions(v_5);
  uint v_6 = tint_div_u32(((v_5 / 4u) * 4u), 2u);
  uint v_7 = asuint(int(0));
  uint v_8 = asuint(int(16));
  bool v_9 = ((tint_div_u32(((v_7 + (v_8 * 7u)) * 4u), 2u) + 8u) <= v_6);
  m.Store(v_1, (0u + (select(v_9, v_7, 0u) * 2u)), (select(v_9, v_8, 4u) * 2u), MatrixLayout::ColMajor);
}

