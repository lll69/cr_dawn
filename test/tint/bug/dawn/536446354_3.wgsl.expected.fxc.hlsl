struct S {
  float x;
  float y;
};

struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared S b;
RWByteAddressBuffer t : register(u0);
void v(uint offset, S obj) {
  t.Store((offset + 0u), asuint(obj.x));
  t.Store((offset + 4u), asuint(obj.y));
}

void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    S v_1 = (S)0;
    b = v_1;
  }
  GroupMemoryBarrierWithGroupSync();
  S v_2 = b;
  v(0u, v_2);
}

[numthreads(1, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

