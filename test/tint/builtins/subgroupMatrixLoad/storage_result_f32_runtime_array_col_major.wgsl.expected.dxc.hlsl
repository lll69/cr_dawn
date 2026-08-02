#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f32_8x8 = Matrix<ComponentType::F32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

ByteAddressBuffer in0 : register(t1);
ByteAddressBuffer in1 : register(t2);
ByteAddressBuffer in2 : register(t3);
ByteAddressBuffer in3 : register(t4);
ByteAddressBuffer in5 : register(t6);
ByteAddressBuffer in6 : register(t7);
RWByteAddressBuffer v : register(u0);
uint tint_div_u32(uint lhs, uint rhs) {
  return (lhs / select((rhs == 0u), 1u, rhs));
}

[numthreads(64, 1, 1)]
void main() {
  uint v_1 = 0u;
  in0.GetDimensions(v_1);
  uint v_2 = asuint(int(0));
  bool v_3 = (((v_2 + (16u * 7u)) + 8u) <= (v_1 / 4u));
  Matrix_result_f32_8x8 m0 = Matrix_result_f32_8x8::Load(in0, (0u + (select(v_3, v_2, 0u) * 4u)), (select(v_3, 16u, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_4 = 0u;
  v.GetDimensions(v_4);
  uint v_5 = asuint(int(0));
  uint v_6 = asuint(int(16));
  bool v_7 = (((v_5 + (v_6 * 7u)) + 8u) <= (v_4 / 4u));
  m0.Store(v, (0u + (select(v_7, v_5, 0u) * 4u)), (select(v_7, v_6, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_8 = 0u;
  in1.GetDimensions(v_8);
  uint v_9 = tint_div_u32(((v_8 / 8u) * 8u), 4u);
  uint v_10 = asuint(int(0));
  bool v_11 = ((tint_div_u32(((v_10 + (16u * 7u)) * 8u), 4u) + 8u) <= v_9);
  Matrix_result_f32_8x8 m1 = Matrix_result_f32_8x8::Load(in1, (0u + (select(v_11, v_10, 0u) * 4u)), (select(v_11, 16u, 4u) * 4u), MatrixLayout::ColMajor);
  uint v_12 = 0u;
  v.GetDimensions(v_12);
  uint v_13 = asuint(int(0));
  uint v_14 = asuint(int(16));
  bool v_15 = (((v_13 + (v_14 * 7u)) + 8u) <= (v_12 / 4u));
  m1.Store(v, (0u + (select(v_15, v_13, 0u) * 4u)), (select(v_15, v_14, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_16 = 0u;
  in2.GetDimensions(v_16);
  uint v_17 = tint_div_u32(((v_16 / 16u) * 16u), 4u);
  uint v_18 = asuint(int(0));
  bool v_19 = ((tint_div_u32(((v_18 + (16u * 7u)) * 16u), 4u) + 8u) <= v_17);
  Matrix_result_f32_8x8 m2 = Matrix_result_f32_8x8::Load(in2, (0u + (select(v_19, v_18, 0u) * 4u)), (select(v_19, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_20 = 0u;
  v.GetDimensions(v_20);
  uint v_21 = asuint(int(0));
  uint v_22 = asuint(int(16));
  bool v_23 = (((v_21 + (v_22 * 7u)) + 8u) <= (v_20 / 4u));
  m2.Store(v, (0u + (select(v_23, v_21, 0u) * 4u)), (select(v_23, v_22, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_24 = 0u;
  in3.GetDimensions(v_24);
  uint v_25 = tint_div_u32(((v_24 / 16u) * 16u), 4u);
  uint v_26 = asuint(int(0));
  bool v_27 = ((tint_div_u32(((v_26 + (16u * 7u)) * 16u), 4u) + 8u) <= v_25);
  Matrix_result_f32_8x8 m3 = Matrix_result_f32_8x8::Load(in3, (0u + (select(v_27, v_26, 0u) * 4u)), (select(v_27, 16u, 2u) * 4u), MatrixLayout::ColMajor);
  uint v_28 = 0u;
  v.GetDimensions(v_28);
  uint v_29 = asuint(int(0));
  uint v_30 = asuint(int(16));
  bool v_31 = (((v_29 + (v_30 * 7u)) + 8u) <= (v_28 / 4u));
  m3.Store(v, (0u + (select(v_31, v_29, 0u) * 4u)), (select(v_31, v_30, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_32 = 0u;
  in5.GetDimensions(v_32);
  uint v_33 = asuint(int(0));
  bool v_34 = (((v_33 + (16u * 7u)) + 8u) <= (v_32 / 4u));
  Matrix_result_f32_8x8 m5 = Matrix_result_f32_8x8::Load(in5, (0u + (select(v_34, v_33, 0u) * 4u)), (select(v_34, 16u, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_35 = 0u;
  v.GetDimensions(v_35);
  uint v_36 = asuint(int(0));
  uint v_37 = asuint(int(16));
  bool v_38 = (((v_36 + (v_37 * 7u)) + 8u) <= (v_35 / 4u));
  m5.Store(v, (0u + (select(v_38, v_36, 0u) * 4u)), (select(v_38, v_37, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_39 = 0u;
  in6.GetDimensions(v_39);
  uint v_40 = tint_div_u32(((v_39 / 8u) * 8u), 4u);
  uint v_41 = asuint(int(0));
  bool v_42 = ((tint_div_u32(((v_41 + (16u * 7u)) * 8u), 4u) + 8u) <= v_40);
  Matrix_result_f32_8x8 m6 = Matrix_result_f32_8x8::Load(in6, (0u + (select(v_42, v_41, 0u) * 4u)), (select(v_42, 16u, 4u) * 4u), MatrixLayout::ColMajor);
  uint v_43 = 0u;
  v.GetDimensions(v_43);
  uint v_44 = asuint(int(0));
  uint v_45 = asuint(int(16));
  bool v_46 = (((v_44 + (v_45 * 7u)) + 8u) <= (v_43 / 4u));
  m6.Store(v, (0u + (select(v_46, v_44, 0u) * 4u)), (select(v_46, v_45, 8u) * 4u), MatrixLayout::ColMajor);
}

