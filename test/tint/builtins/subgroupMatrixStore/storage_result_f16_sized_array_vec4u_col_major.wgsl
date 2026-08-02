// [hlsl-dxc] flags: --hlsl-shader-model 6.10
enable chromium_experimental_subgroup_matrix;
enable f16;
@group(0) @binding(0) var<storage, read_write> out : array<vec4u, 1024>;
@compute @workgroup_size(64) fn main() {
  let m = subgroup_matrix_result<f16, 8, 8>();
  subgroupMatrixStore<col_major>(&out, 0u, m, 16u);
}
