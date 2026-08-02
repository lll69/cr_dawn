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
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Load(v, 0u, 32u, MatrixLayout::RowMajor);
  uint v_2 = 0u;
  v_1.GetDimensions(v_2);
  uint v_3 = tint_div_u32(((v_2 / 4u) * 4u), 2u);
  uint v_4 = asuint(int(0));
  uint v_5 = asuint(int(16));
  bool v_6 = ((tint_div_u32(((v_4 + (v_5 * 7u)) * 4u), 2u) + 8u) <= v_3);
  m.Store(v_1, (0u + (select(v_6, v_4, 0u) * 2u)), (select(v_6, v_5, 4u) * 2u), MatrixLayout::ColMajor);
}

