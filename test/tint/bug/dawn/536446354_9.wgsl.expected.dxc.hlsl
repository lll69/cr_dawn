struct S {
  float x;
  float y;
};

struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared S b;
groupshared uint v[4100];
S v_1(uint start_byte_offset) {
  S v_2 = {asfloat(v[(start_byte_offset / 4u)]), asfloat(v[((128u + start_byte_offset) / 4u)])};
  return v_2;
}

void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    S v_3 = (S)0;
    b = v_3;
  }
  {
    uint v_4 = 0u;
    v_4 = tint_local_index;
    while(true) {
      uint v_5 = v_4;
      if ((v_5 >= 4100u)) {
        break;
      }
      v[((v_5 * 4u) / 4u)] = 0u;
      {
        v_4 = (v_5 + 1u);
      }
    }
  }
  GroupMemoryBarrierWithGroupSync();
  S v_6 = v_1(0u);
  b = v_6;
}

[numthreads(1, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

