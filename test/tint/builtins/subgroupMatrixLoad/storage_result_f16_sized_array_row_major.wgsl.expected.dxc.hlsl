#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer in0 : register(t1);
ByteAddressBuffer in1 : register(t2);
ByteAddressBuffer in2 : register(t3);
ByteAddressBuffer in3 : register(t4);
ByteAddressBuffer in4 : register(t5);
ByteAddressBuffer in5 : register(t6);
ByteAddressBuffer in6 : register(t7);
RWByteAddressBuffer v : register(u0);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  Matrix_result_f16_8x8 m0 = Matrix_result_f16_8x8::Load(in0, 0u, 32u, MatrixLayout::RowMajor);
  uint v_1 = 0u;
  v.GetDimensions(v_1);
  uint v_2 = tint_div_u32(((v_1 / 4u) * 4u), 2u);
  uint v_3 = asuint(int(0));
  uint v_4 = asuint(int(16));
  bool v_5 = ((tint_div_u32(((v_3 + (v_4 * 7u)) * 4u), 2u) + 8u) <= v_2);
  m0.Store(v, (0u + (select(v_5, v_3, 0u) * 2u)), (select(v_5, v_4, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m1 = Matrix_result_f16_8x8::Load(in1, 0u, 32u, MatrixLayout::RowMajor);
  uint v_6 = 0u;
  v.GetDimensions(v_6);
  uint v_7 = tint_div_u32(((v_6 / 4u) * 4u), 2u);
  uint v_8 = asuint(int(0));
  uint v_9 = asuint(int(16));
  bool v_10 = ((tint_div_u32(((v_8 + (v_9 * 7u)) * 4u), 2u) + 8u) <= v_7);
  m1.Store(v, (0u + (select(v_10, v_8, 0u) * 2u)), (select(v_10, v_9, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m2 = Matrix_result_f16_8x8::Load(in2, 0u, 32u, MatrixLayout::RowMajor);
  uint v_11 = 0u;
  v.GetDimensions(v_11);
  uint v_12 = tint_div_u32(((v_11 / 4u) * 4u), 2u);
  uint v_13 = asuint(int(0));
  uint v_14 = asuint(int(16));
  bool v_15 = ((tint_div_u32(((v_13 + (v_14 * 7u)) * 4u), 2u) + 8u) <= v_12);
  m2.Store(v, (0u + (select(v_15, v_13, 0u) * 2u)), (select(v_15, v_14, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m3 = Matrix_result_f16_8x8::Load(in3, 0u, 32u, MatrixLayout::RowMajor);
  uint v_16 = 0u;
  v.GetDimensions(v_16);
  uint v_17 = tint_div_u32(((v_16 / 4u) * 4u), 2u);
  uint v_18 = asuint(int(0));
  uint v_19 = asuint(int(16));
  bool v_20 = ((tint_div_u32(((v_18 + (v_19 * 7u)) * 4u), 2u) + 8u) <= v_17);
  m3.Store(v, (0u + (select(v_20, v_18, 0u) * 2u)), (select(v_20, v_19, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m4 = Matrix_result_f16_8x8::Load(in4, 0u, 32u, MatrixLayout::RowMajor);
  uint v_21 = 0u;
  v.GetDimensions(v_21);
  uint v_22 = tint_div_u32(((v_21 / 4u) * 4u), 2u);
  uint v_23 = asuint(int(0));
  uint v_24 = asuint(int(16));
  bool v_25 = ((tint_div_u32(((v_23 + (v_24 * 7u)) * 4u), 2u) + 8u) <= v_22);
  m4.Store(v, (0u + (select(v_25, v_23, 0u) * 2u)), (select(v_25, v_24, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m5 = Matrix_result_f16_8x8::Load(in5, 0u, 32u, MatrixLayout::RowMajor);
  uint v_26 = 0u;
  v.GetDimensions(v_26);
  uint v_27 = tint_div_u32(((v_26 / 4u) * 4u), 2u);
  uint v_28 = asuint(int(0));
  uint v_29 = asuint(int(16));
  bool v_30 = ((tint_div_u32(((v_28 + (v_29 * 7u)) * 4u), 2u) + 8u) <= v_27);
  m5.Store(v, (0u + (select(v_30, v_28, 0u) * 2u)), (select(v_30, v_29, 4u) * 2u), MatrixLayout::ColMajor);
  Matrix_result_f16_8x8 m6 = Matrix_result_f16_8x8::Load(in6, 0u, 32u, MatrixLayout::RowMajor);
  uint v_31 = 0u;
  v.GetDimensions(v_31);
  uint v_32 = tint_div_u32(((v_31 / 4u) * 4u), 2u);
  uint v_33 = asuint(int(0));
  uint v_34 = asuint(int(16));
  bool v_35 = ((tint_div_u32(((v_33 + (v_34 * 7u)) * 4u), 2u) + 8u) <= v_32);
  m6.Store(v, (0u + (select(v_35, v_33, 0u) * 2u)), (select(v_35, v_34, 4u) * 2u), MatrixLayout::ColMajor);
}

