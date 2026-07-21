struct S {
  float x;
  float y;
};

struct main_inputs {
  uint tint_local_index : SV_GroupIndex;
};


groupshared float a;
groupshared S b;
groupshared float c;
RWByteAddressBuffer t : register(u0);
S v(uint offset) {
  S v_1 = {asfloat(t.Load((offset + 0u))), asfloat(t.Load((offset + 128u)))};
  return v_1;
}

void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    a = 0.0f;
    S v_2 = (S)0;
    b = v_2;
    c = 0.0f;
  }
  GroupMemoryBarrierWithGroupSync();
  v(0u);
}

[numthreads(1, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

