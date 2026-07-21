struct S {
  @align(16384) @size(128)
  x : f32,
  y : f32,
}

var<workgroup> b : S;

var<workgroup> v : buffer<16400>;

@compute @workgroup_size(1)
fn main() {
  let p = bufferView<S>(&(v), 0);
  b = *(p);
}
