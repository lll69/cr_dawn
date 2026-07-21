struct S {
  float x;
  float y;
};

struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared S b;
cbuffer cbuffer_v : register(b0) {
  uint4 v[1025];
};
S v_1(uint start_byte_offset) {
  uint v_2 = (((start_byte_offset / 16u) * 16u) + (((start_byte_offset & 15u) >> 2u) * 4u));
  uint v_3 = (128u + start_byte_offset);
  uint v_4 = (((v_3 / 16u) * 16u) + (((v_3 & 15u) >> 2u) * 4u));
  S v_5 = {asfloat(v[(v_2 / 16u)][((v_2 & 15u) >> 2u)]), asfloat(v[(v_4 / 16u)][((v_4 & 15u) >> 2u)])};
  return v_5;
}

void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    S v_6 = (S)0;
    b = v_6;
  }
  GroupMemoryBarrierWithGroupSync();
  S v_7 = v_1(0u);
  b = v_7;
}

[numthreads(1, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

