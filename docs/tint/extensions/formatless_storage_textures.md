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

With the Dawn experimental device feature `generic-storage-texture-binding-layout`, an explicit
storage texture binding layout may set `texelType` to `Float`, `Sint`, or `Uint` instead of setting
an exact `format`. Exactly one of `format` and `texelType` must be specified. The texel family,
access, and view dimension must match the formatless shader declaration. Auto pipeline layouts for
formatless shaders produce the same generic binding layout.

On D3D12 and Vulkan, generic compute pipelines are validated shells. Dawn selects and caches a
native shader/pipeline variant from the exact formats of the bound texture views at each dispatch;
the pipeline is not locked to the first format. Pipeline creation compiles a canonical R32-family
shader solely to preserve format-independent backend validation timing, without creating or
selecting a runtime native pipeline variant. Exact-format layouts keep the existing eager pipeline
creation path.

This proof of concept has the following limitations:

* The device feature is advertised only by D3D12 and Vulkan.
* Generic render pipelines, binding arrays, eviction, prewarming, and format-class
  canonicalization are not implemented.
* A formatted shader declaration cannot be paired with a generic binding layout.
* Other backends continue to require exact-format layouts.
