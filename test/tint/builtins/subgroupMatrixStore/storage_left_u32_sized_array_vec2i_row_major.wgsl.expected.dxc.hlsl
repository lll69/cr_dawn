#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_left_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::A, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_left_u32_8x8 m = Matrix_left_u32_8x8::Splat(0u);
  m.Store(v, 0u, 64u, MatrixLayout::RowMajor);
}

