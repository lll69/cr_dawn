#version 310 es


struct S {
  float x;
  float y;
};

shared S b;
layout(binding = 0, std140)
uniform v_block_1_ubo {
  uvec4 inner[1025];
} v_1;
S v_2(uint start_byte_offset) {
  uvec4 v_3 = v_1.inner[(start_byte_offset / 16u)];
  uint v_4 = (128u + start_byte_offset);
  uvec4 v_5 = v_1.inner[(v_4 / 16u)];
  return S(uintBitsToFloat(v_3[((start_byte_offset & 15u) >> 2u)]), uintBitsToFloat(v_5[((v_4 & 15u) >> 2u)]));
}
void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    b = S(0.0f, 0.0f);
  }
  barrier();
  b = v_2(0u);
}
layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;
void main() {
  main_inner(gl_LocalInvocationIndex);
}
