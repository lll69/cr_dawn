#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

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
  bool v_2 = (((0u + (16u * 7u)) + 8u) <= (v_1 / 4u));
  Matrix_result_i32_8x8 m0 = Matrix_result_i32_8x8::Load(in0, (0u + (select(v_2, 0u, 0u) * 4u)), (select(v_2, 16u, 8u) * 4u), MatrixLayout::RowMajor);
  uint v_3 = 0u;
  v.GetDimensions(v_3);
  uint v_4 = asuint(int(0));
  uint v_5 = asuint(int(16));
  bool v_6 = (((v_4 + (v_5 * 7u)) + 8u) <= (v_3 / 4u));
  m0.Store(v, (0u + (select(v_6, v_4, 0u) * 4u)), (select(v_6, v_5, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_7 = 0u;
  in1.GetDimensions(v_7);
  uint v_8 = tint_div_u32(((v_7 / 8u) * 8u), 4u);
  bool v_9 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 4u) + 8u) <= v_8);
  Matrix_result_i32_8x8 m1 = Matrix_result_i32_8x8::Load(in1, (0u + (select(v_9, 0u, 0u) * 4u)), (select(v_9, 16u, 4u) * 4u), MatrixLayout::RowMajor);
  uint v_10 = 0u;
  v.GetDimensions(v_10);
  uint v_11 = asuint(int(0));
  uint v_12 = asuint(int(16));
  bool v_13 = (((v_11 + (v_12 * 7u)) + 8u) <= (v_10 / 4u));
  m1.Store(v, (0u + (select(v_13, v_11, 0u) * 4u)), (select(v_13, v_12, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_14 = 0u;
  in2.GetDimensions(v_14);
  uint v_15 = tint_div_u32(((v_14 / 16u) * 16u), 4u);
  bool v_16 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 4u) + 8u) <= v_15);
  Matrix_result_i32_8x8 m2 = Matrix_result_i32_8x8::Load(in2, (0u + (select(v_16, 0u, 0u) * 4u)), (select(v_16, 16u, 2u) * 4u), MatrixLayout::RowMajor);
  uint v_17 = 0u;
  v.GetDimensions(v_17);
  uint v_18 = asuint(int(0));
  uint v_19 = asuint(int(16));
  bool v_20 = (((v_18 + (v_19 * 7u)) + 8u) <= (v_17 / 4u));
  m2.Store(v, (0u + (select(v_20, v_18, 0u) * 4u)), (select(v_20, v_19, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_21 = 0u;
  in3.GetDimensions(v_21);
  uint v_22 = tint_div_u32(((v_21 / 16u) * 16u), 4u);
  bool v_23 = ((tint_div_u32(((0u + (16u * 7u)) * 16u), 4u) + 8u) <= v_22);
  Matrix_result_i32_8x8 m3 = Matrix_result_i32_8x8::Load(in3, (0u + (select(v_23, 0u, 0u) * 4u)), (select(v_23, 16u, 2u) * 4u), MatrixLayout::RowMajor);
  uint v_24 = 0u;
  v.GetDimensions(v_24);
  uint v_25 = asuint(int(0));
  uint v_26 = asuint(int(16));
  bool v_27 = (((v_25 + (v_26 * 7u)) + 8u) <= (v_24 / 4u));
  m3.Store(v, (0u + (select(v_27, v_25, 0u) * 4u)), (select(v_27, v_26, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_28 = 0u;
  in5.GetDimensions(v_28);
  bool v_29 = (((0u + (16u * 7u)) + 8u) <= (v_28 / 4u));
  Matrix_result_i32_8x8 m5 = Matrix_result_i32_8x8::Load(in5, (0u + (select(v_29, 0u, 0u) * 4u)), (select(v_29, 16u, 8u) * 4u), MatrixLayout::RowMajor);
  uint v_30 = 0u;
  v.GetDimensions(v_30);
  uint v_31 = asuint(int(0));
  uint v_32 = asuint(int(16));
  bool v_33 = (((v_31 + (v_32 * 7u)) + 8u) <= (v_30 / 4u));
  m5.Store(v, (0u + (select(v_33, v_31, 0u) * 4u)), (select(v_33, v_32, 8u) * 4u), MatrixLayout::ColMajor);
  uint v_34 = 0u;
  in6.GetDimensions(v_34);
  uint v_35 = tint_div_u32(((v_34 / 8u) * 8u), 4u);
  bool v_36 = ((tint_div_u32(((0u + (16u * 7u)) * 8u), 4u) + 8u) <= v_35);
  Matrix_result_i32_8x8 m6 = Matrix_result_i32_8x8::Load(in6, (0u + (select(v_36, 0u, 0u) * 4u)), (select(v_36, 16u, 4u) * 4u), MatrixLayout::RowMajor);
  uint v_37 = 0u;
  v.GetDimensions(v_37);
  uint v_38 = asuint(int(0));
  uint v_39 = asuint(int(16));
  bool v_40 = (((v_38 + (v_39 * 7u)) + 8u) <= (v_37 / 4u));
  m6.Store(v, (0u + (select(v_40, v_38, 0u) * 4u)), (select(v_40, v_39, 8u) * 4u), MatrixLayout::ColMajor);
}

