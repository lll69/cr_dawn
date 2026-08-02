// [hlsl-dxc] flags: --hlsl-shader-model 6.10
enable chromium_experimental_subgroup_matrix;
enable f16;
@group(0) @binding(0) var<storage> in : array<vec3h, 1024>;
@group(0) @binding(1) var<storage, read_write> out : array<u32>;
@compute @workgroup_size(64) fn main() {
  let m = subgroupMatrixLoad<subgroup_matrix_result<f16, 8, 8>, col_major>(&in, 0i, 16u);
  subgroupMatrixStore<col_major>(&out, 0, m, 16);
}
