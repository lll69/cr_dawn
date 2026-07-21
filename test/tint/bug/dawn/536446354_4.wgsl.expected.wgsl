struct S {
  @align(16384) @size(128)
  x : f32,
}

var<workgroup> a : f32;

var<workgroup> b : S;

var<workgroup> c : f32;

@compute @workgroup_size(1)
fn main() {
  _ = ((a + b.x) + c);
}
