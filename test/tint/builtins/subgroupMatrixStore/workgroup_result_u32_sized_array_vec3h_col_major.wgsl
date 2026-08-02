// [hlsl-dxc] flags: --hlsl-shader-model 6.10
enable chromium_experimental_subgroup_matrix;
enable f16;
var<workgroup> out : array<vec3h, 1024>;
@compute @workgroup_size(64) fn main() {
  let m = subgroup_matrix_result<u32, 8, 8>();
  subgroupMatrixStore<col_major>(&out, 0i, m, 16u);
}
