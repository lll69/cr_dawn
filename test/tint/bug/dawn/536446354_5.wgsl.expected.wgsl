struct S {
  @align(16384) @size(128)
  x : f32,
  y : f32,
}

var<workgroup> a : f32;

var<workgroup> b : S;

var<workgroup> c : f32;

@group(0) @binding(0) var<storage, read_write> t : S;

@compute @workgroup_size(1)
fn main() {
  _ = ((a + b.x) + c);
  _ = t;
}
