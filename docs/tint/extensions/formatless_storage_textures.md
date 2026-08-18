# Chromium Experimental Formatless Storage Textures

The `formatless_storage_textures` WGSL language feature allows a storage texture declaration to
specify its texel value family instead of an exact texel format:

```wgsl
requires formatless_storage_textures;

@group(0) @binding(0)
var output : texture_storage_2d<f32, write>;
```

The generic texel type must be `f32`, `i32`, or `u32`. Storage texture dimensions and access modes
are otherwise unchanged. Read-only and read-write declarations remain subject to
`readonly_and_readwrite_storage_textures`.

In Dawn, a pipeline using this syntax must provide an explicit pipeline layout whose storage
texture binding specifies an exact format with the same texel value family, access, and view
dimension. Auto pipeline layout is not supported. The exact bind group layout format is supplied to
Tint during backend shader generation.
