SKIP: FAILED

$B1: {  # root
  %out:ptr<storage, array<vec2<i32>, 1024>, read_write> = var undef @binding_point(0, 0)
}

%main = @compute @workgroup_size(64i, 1i, 1i) func():void {
  $B2: {
    %3:subgroup_matrix_result<f32, 8, 8> = construct
    %m:subgroup_matrix_result<f32, 8, 8> = let %3
    %5:void = subgroupMatrixStore<col_major> %out, 0i, %m, 16u
    ret
  }
}
Failed to generate: subgroup matrices support requires DXC with HLSL 2021

tint executable returned error: exit status 1
