#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i8_8x8 = Matrix<ComponentType::I8, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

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
  Matrix_result_i8_8x8 m = Matrix_result_i8_8x8::Splat(int(0));
  uint v = 0u;
  out0.GetDimensions(v);
  uint v_1 = tint_div_u32(((v / 4u) * 4u), 1u);
  uint v_2 = asuint(int(0));
  bool v_3 = ((tint_div_u32(((v_2 + (16u * 7u)) * 4u), 1u) + 8u) <= v_1);
  m.Store(out0, (0u + (select(v_3, v_2, 0u) * 4u)), (select(v_3, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_4 = 0u;
  out1.GetDimensions(v_4);
  uint v_5 = tint_div_u32(((v_4 / 8u) * 8u), 1u);
  uint v_6 = asuint(int(0));
  bool v_7 = ((tint_div_u32(((v_6 + (16u * 7u)) * 8u), 1u) + 8u) <= v_5);
  m.Store(out1, (0u + (select(v_7, v_6, 0u) * 4u)), (select(v_7, 16u, 1u) * 4u), MatrixLayout::ColMajor);
  uint v_8 = 0u;
  out2.GetDimensions(v_8);
  uint v_9 = tint_div_u32(((v_8 / 16u) * 16u), 1u);
  uint v_10 = asuint(int(0));
  bool v_11 = ((tint_div_u32(((v_10 + (16u * 7u)) * 16u), 1u) + 16u) <= v_9);
  m.Store(out2, (0u + (select(v_11, v_10, 0u) * 4u)), (select(v_11, 16u, 1u) * 4u), MatrixLayout::ColMajor);
  uint v_12 = 0u;
  out3.GetDimensions(v_12);
  uint v_13 = tint_div_u32(((v_12 / 16u) * 16u), 1u);
  uint v_14 = asuint(int(0));
  bool v_15 = ((tint_div_u32(((v_14 + (16u * 7u)) * 16u), 1u) + 16u) <= v_13);
  m.Store(out3, (0u + (select(v_15, v_14, 0u) * 4u)), (select(v_15, 16u, 1u) * 4u), MatrixLayout::ColMajor);
  uint v_16 = 0u;
  out4.GetDimensions(v_16);
  uint v_17 = tint_div_u32(((v_16 / 2u) * 2u), 1u);
  uint v_18 = asuint(int(0));
  bool v_19 = ((tint_div_u32(((v_18 + (16u * 7u)) * 2u), 1u) + 8u) <= v_17);
  m.Store(out4, (0u + (select(v_19, v_18, 0u) * 4u)), (select(v_19, 16u, 4u) * 4u), MatrixLayout::ColMajor);
  uint v_20 = 0u;
  out5.GetDimensions(v_20);
  uint v_21 = tint_div_u32(((v_20 / 4u) * 4u), 1u);
  uint v_22 = asuint(int(0));
  bool v_23 = ((tint_div_u32(((v_22 + (16u * 7u)) * 4u), 1u) + 8u) <= v_21);
  m.Store(out5, (0u + (select(v_23, v_22, 0u) * 4u)), (select(v_23, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_24 = 0u;
  out6.GetDimensions(v_24);
  uint v_25 = tint_div_u32(((v_24 / 8u) * 8u), 1u);
  uint v_26 = asuint(int(0));
  bool v_27 = ((tint_div_u32(((v_26 + (16u * 7u)) * 8u), 1u) + 8u) <= v_25);
  m.Store(out6, (0u + (select(v_27, v_26, 0u) * 4u)), (select(v_27, 16u, 1u) * 4u), MatrixLayout::ColMajor);
}

