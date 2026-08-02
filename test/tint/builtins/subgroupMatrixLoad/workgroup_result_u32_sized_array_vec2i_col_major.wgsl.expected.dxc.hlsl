SKIP: FAILED

DXC validation failure:
In file included from hlsl.hlsl:1:
<built-in:hlsl>/dx/linalg.h:290:60: error: cannot initialize a parameter of type 'unsigned int const __attribute__((address_space(3))) (&)[1024]' with an lvalue of type 'vector<unsigned int, 2> __attribute__((address_space(3)))[1024]'
    __builtin_LinAlg_MatrixLoadFromMemory(Result.__handle, Arr, StartIdx,
                                                           ^~~
hlsl.hlsl:27:52: note: in instantiation of function template specialization 'dx::linalg::Matrix<dx::linalg::ComponentType::ComponentEnum::U32, 8, 8, dx::linalg::MatrixUse::MatrixUseEnum::Accumulator, dx::linalg::MatrixScope::MatrixScopeEnum::Wave>::Load<vector<unsigned int, 2>, 1024>' requested here
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Load(v, 0u, 16u, MatrixLayout::ColMajor);
                                                   ^

#include <dx/linalg.h>
using namespace dx::linalg;
using Matrix_result_u32_8x8 = Matrix<ComponentType::U32, 8, 8, MatrixUse::Accumulator, MatrixScope::Wave>;
struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared uint2 v[1024];
RWByteAddressBuffer v_1 : register(u1);
void main_inner(uint tint_local_index) {
  {
    uint v_2 = 0u;
    v_2 = tint_local_index;
    while(true) {
      uint v_3 = v_2;
      if ((v_3 >= 1024u)) {
        break;
      }
      v[((v_3 * 8u) / 8u)] = asuint(int2((int(0)).xx));
      {
        v_2 = (v_3 + 64u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  Matrix_result_u32_8x8 m = Matrix_result_u32_8x8::Load(v, 0u, 16u, MatrixLayout::ColMajor);
  uint v_4 = 0u;
  v_1.GetDimensions(v_4);
  uint v_5 = asuint(int(0));
  uint v_6 = asuint(int(16));
  bool v_7 = (((v_5 + (v_6 * 7u)) + 8u) <= (v_4 / 4u));
  m.Store(v_1, (0u + (select(v_7, v_5, 0u) * 4u)), (select(v_7, v_6, 8u) * 4u), MatrixLayout::ColMajor);
}

[numthreads(64, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}


tint executable returned error: exit status 1
