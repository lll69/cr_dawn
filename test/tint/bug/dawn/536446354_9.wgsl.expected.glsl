#version 310 es


struct S {
  float x;
  float y;
};

shared S b;
shared uint v[4100];
S v_1(uint start_byte_offset) {
  return S(uintBitsToFloat(v[(start_byte_offset / 4u)]), uintBitsToFloat(v[((128u + start_byte_offset) / 4u)]));
}
void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    b = S(0.0f, 0.0f);
  }
  {
    uint v_2 = 0u;
    v_2 = tint_local_index;
    while(true) {
      uint v_3 = v_2;
      if ((v_3 >= 4100u)) {
        break;
      }
      v[v_3] = 0u;
      {
        v_2 = (v_3 + 1u);
      }
    }
  }
  barrier();
  b = v_1(0u);
}
layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;
void main() {
  main_inner(gl_LocalInvocationIndex);
}
