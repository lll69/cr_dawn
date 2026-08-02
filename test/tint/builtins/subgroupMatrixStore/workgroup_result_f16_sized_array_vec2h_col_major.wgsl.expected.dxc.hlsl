SKIP: FAILED

DXC validation failure:
In file included from hlsl.hlsl:1:
<built-in:hlsl>/dx/linalg.h:341:52: error: cannot initialize a parameter of type 'half const __attribute__((address_space(3))) (&)[1024]' with an lvalue of type 'vector<half, 2> __attribute__((address_space(3)))[1024]'
    __builtin_LinAlg_MatrixStoreToMemory(__handle, Arr, StartIdx, Stride,
                                                   ^~~
hlsl.hlsl:27:5: note: in instantiation of function template specialization 'dx::linalg::Matrix<dx::linalg::ComponentType::ComponentEnum::F16, 8, 8, dx::linalg::MatrixUse::MatrixUseEnum::Accumulator, dx::linalg::MatrixScope::MatrixScopeEnum::Wave>::Store<vector<half, 2>, 1024>' requested here
  m.Store(v, asuint(int(0)), 16u, MatrixLayout::ColMajor);
    ^

#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_f16_8x8 = Matrix<ComponentType::F16, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared vector<float16_t, 2> v[1024];
void main_inner(uint tint_local_index) {
  {
    uint v_1 = 0u;
    v_1 = tint_local_index;
    while(true) {
      uint v_2 = v_1;
      if ((v_2 >= 1024u)) {
        break;
      }
      v[v_2] = (float16_t(0.0h)).xx;
      {
        v_1 = (v_2 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_f16_8x8 m = Matrix_result_f16_8x8::Splat(float16_t(0.0h));
  m.Store(v, asuint(int(0)), 16u, MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}


tint executable returned error: exit status 1
