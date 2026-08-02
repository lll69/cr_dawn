#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_right_i32_8x8 = Matrix<ComponentType::I32, 8, 8, MatrixUse::B, MatrixScope::Wave>;

RWByteAddressBuffer v : register(u0);
[numthreads(64, 1, 1)]
void main() {
  Matrix_right_i32_8x8 m = Matrix_right_i32_8x8::Splat(int(0));
  m.Store(v, 0u, 64u, MatrixLayout::RowMajor);
}

