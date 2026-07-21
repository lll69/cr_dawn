#version 310 es


struct S {
  float x;
  float y;
};

shared float a;
shared S b;
shared float c;
void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    a = 0.0f;
    b = S(0.0f, 0.0f);
    c = 0.0f;
  }
  barrier();
}
layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;
void main() {
  main_inner(gl_LocalInvocationIndex);
}
