#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer out0 : register(u0);
RWByteAddressBuffer out1 : register(u1);
RWByteAddressBuffer out2 : register(u2);
RWByteAddressBuffer out3 : register(u3);
RWByteAddressBuffer out5 : register(u5);
RWByteAddressBuffer out6 : register(u6);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  Matrix_result_i32_8x8 m = Matrix_result_i32_8x8::Splat(int(0));
  uint v = 0u;
  out0.GetDimensions(v);
  bool v_1 = (((0u + (16u * 7u)) + 8u) <= (v / 4u));
  m.Store(out0, (0u + (select(v_1, 0u, 0u) * 4u)), (select(v_1, 16u, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_2 = 0u;
  out1.GetDimensions(v_2);
  uint v_3 = tint_div_u32(((v_2 / 8u) * 8u), 4u);
  bool v_4 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 4u) + 8u) <= v_3);
  m.Store(out1, (0u + (select(v_4, 0u, 0u) * 4u)), (select(v_4, 16u, 4u) * 4u), MatrixLayout::ColMajor);
  uint v_5 = 0u;
  out2.GetDimensions(v_5);
  uint v_6 = tint_div_u32(((v_5 / 16u) * 16u), 4u);
  bool v_7 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 4u) + 8u) <= v_6);
  m.Store(out2, (0u + (select(v_7, 0u, 0u) * 4u)), (select(v_7, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_8 = 0u;
  out3.GetDimensions(v_8);
  uint v_9 = tint_div_u32(((v_8 / 16u) * 16u), 4u);
  bool v_10 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 4u) + 8u) <= v_9);
  m.Store(out3, (0u + (select(v_10, 0u, 0u) * 4u)), (select(v_10, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_11 = 0u;
  out5.GetDimensions(v_11);
  bool v_12 = (((0u + (16u * 7u)) + 8u) <= (v_11 / 4u));
  m.Store(out5, (0u + (select(v_12, 0u, 0u) * 4u)), (select(v_12, 16u, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_13 = 0u;
  out6.GetDimensions(v_13);
  uint v_14 = tint_div_u32(((v_13 / 8u) * 8u), 4u);
  bool v_15 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 4u) + 8u) <= v_14);
  m.Store(out6, (0u + (select(v_15, 0u, 0u) * 4u)), (select(v_15, 16u, 4u) * 4u), MatrixLayout::ColMajor);
}

