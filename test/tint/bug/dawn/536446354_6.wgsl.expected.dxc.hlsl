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
void main_inner(uint tint_local_index) {
  if ((tint_local_index < 1u)) {
    a = 0.0f;
    S v = (S)0;
    b = v;
    c = 0.0f;
  }
  GroupMemoryBarrierWithGroupSync();
}

[numthreads(1, 1, 1)]
void main(main_inputs inputs) {
  main_inner(inputs.tint_local_index);
}

