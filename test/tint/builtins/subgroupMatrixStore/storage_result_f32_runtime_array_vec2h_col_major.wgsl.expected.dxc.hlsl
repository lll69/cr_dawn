#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f32_8x8 = Matrix<ComponentType::F32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_result_f32_8x8 m = Matrix_result_f32_8x8::Splat(0.0f);
  uint v_1 = 0u;
  v.GetDimensions(v_1);
  bool v_2 = (((0u + (16u * 7u)) + 8u) <= (v_1 / 4u));
  m.Store(v, (0u + (select(v_2, 0u, 0u) * 4u)), (select(v_2, 16u, 8u) * 4u), MatrixLayout::ColMajor);
}

