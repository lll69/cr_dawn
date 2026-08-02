SKIP: FAILED

$B1: {  # root
  %in:ptr<storage, array<vec4<u32>, 1024>, read> = var undef @binding_point(0, 0)
  %out:ptr<storage, array<u32>, read_write> = var undef @binding_point(0, 1)
}

%main = @compute @workgroup_size(64i, 1i, 1i) func():void {
  $B2: {
    %4:subgroup_matrix_result<f32, 8, 8> = subgroupMatrixLoad<subgroup_matrix_result<f32, 8, 8>, row_major> %in, 0i, 16u
    %m:subgroup_matrix_result<f32, 8, 8> = let %4
    %6:void = subgroupMatrixStore<col_major> %out, 0i, %m, 16i
    ret
  }
}
Failed to generate: subgroup matrices support requires DXC with HLSL 2021

tint executable returned error: exit status 1
