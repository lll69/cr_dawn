#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f32_8x8 = Matrix<ComponentType::F32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_result_f32_8x8 m = Matrix_result_f32_8x8::Splat(0.0f);
  m.Store(v, 0u, 64u, MatrixLayout::ColMajor);
}

