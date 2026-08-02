#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_right_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::B, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_right_f16_8x8 m = Matrix_right_f16_8x8::Splat(float16_t(0.0h));
  m.Store(v, 0u, 32u, MatrixLayout::RowMajor);
}

