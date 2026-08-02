#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer out0 : register(u0);
RWByteAddressBuffer out1 : register(u1);
RWByteAddressBuffer out2 : register(u2);
RWByteAddressBuffer out3 : register(u3);
RWByteAddressBuffer out4 : register(u4);
RWByteAddressBuffer out5 : register(u5);
RWByteAddressBuffer out6 : register(u6);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Splat(float16_t(0.0h));
  uint v = 0u;
  out0.GetDimensions(v);
  uint v_1 = tint_div_u32(((v / 4u) * 4u), 2u);
  bool v_2 = ((tint_div_u32(((0u + (16u * 7u)) * 4u), 2u) + 8u) <= v_1);
  m.Store(out0, (0u + (select(v_2, 0u, 0u) * 2u)), (select(v_2, 16u, 4u) * 2u), MatrixLayout::RowMajor);
  uint v_3 = 0u;
  out1.GetDimensions(v_3);
  uint v_4 = tint_div_u32(((v_3 / 8u) * 8u), 2u);
  bool v_5 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 2u) + 8u) <= v_4);
  m.Store(out1, (0u + (select(v_5, 0u, 0u) * 2u)), (select(v_5, 16u, 2u) * 2u), MatrixLayout::RowMajor);
  uint v_6 = 0u;
  out2.GetDimensions(v_6);
  uint v_7 = tint_div_u32(((v_6 / 16u) * 16u), 2u);
  bool v_8 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 2u) + 8u) <= v_7);
  m.Store(out2, (0u + (select(v_8, 0u, 0u) * 2u)), (select(v_8, 16u, 1u) * 2u), MatrixLayout::RowMajor);
  uint v_9 = 0u;
  out3.GetDimensions(v_9);
  uint v_10 = tint_div_u32(((v_9 / 16u) * 16u), 2u);
  bool v_11 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 2u) + 8u) <= v_10);
  m.Store(out3, (0u + (select(v_11, 0u, 0u) * 2u)), (select(v_11, 16u, 1u) * 2u), MatrixLayout::RowMajor);
  uint v_12 = 0u;
  out4.GetDimensions(v_12);
  bool v_13 = (((0u + (16u * 7u)) + 8u) <= (v_12 / 2u));
  m.Store(out4, (0u + (select(v_13, 0u, 0u) * 2u)), (select(v_13, 16u, 8u) * 2u), MatrixLayout::RowMajor);
  uint v_14 = 0u;
  out5.GetDimensions(v_14);
  uint v_15 = tint_div_u32(((v_14 / 4u) * 4u), 2u);
  bool v_16 = ((tint_div_u32(((0u + (16u * 7u)) * 4u), 2u) + 8u) <= v_15);
  m.Store(out5, (0u + (select(v_16, 0u, 0u) * 2u)), (select(v_16, 16u, 4u) * 2u), MatrixLayout::RowMajor);
  uint v_17 = 0u;
  out6.GetDimensions(v_17);
  uint v_18 = tint_div_u32(((v_17 / 8u) * 8u), 2u);
  bool v_19 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 2u) + 8u) <= v_18);
  m.Store(out6, (0u + (select(v_19, 0u, 0u) * 2u)), (select(v_19, 16u, 2u) * 2u), MatrixLayout::RowMajor);
}

