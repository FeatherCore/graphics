# FGFX Conformance Matrix

This matrix is generated from `tests/vectors/**/*.json` and
`tests/golden/manifest.json`. It describes host-side corpus coverage
only; it is not a C ABI, Rust API, hardware backend compatibility
promise, or native acceleration claim.

Regenerate after changing vectors or profile rules:

```sh
python3 tools/fgfx_profile_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md
```

Total scenes: 151

See also [FGFX_CONFORMANCE_PROFILES.md](FGFX_CONFORMANCE_PROFILES.md) and
[FGFX_VECTOR_CATALOG.md](FGFX_VECTOR_CATALOG.md).

## Top-Level Profiles

| Profile | Scenes |
| --- | ---: |
| `fgfx-2d` | 71 |
| `fgfx-3d` | 80 |

## Derived Tiers

| Tier | Scenes | Description |
| --- | ---: | --- |
| `fgfx-2d-core` | 71 | 2D display-list scenes using the software oracle path. |
| `fgfx-2d-advanced` | 71 | 2D scenes covering state, layers, paths, masks, resources, shapes, or affine work. |
| `fgfx-3d-core` | 80 | 3D scenes covering fixed-function primitive rasterization. |
| `fgfx-3d-resource-material` | 55 | 3D scenes covering meshes, vertex arrays, textures, materials, or resource-backed draws. |
| `fgfx-frame-graph-feedback` | 38 | Ordered multi-pass or render-target feedback scenes. |

## Capability Groups

| Capability Group | Scenes | Description |
| --- | ---: | --- |
| `fgfx-2d-state` | 41 | 2D state stack, clip, transform, and opacity replay. |
| `fgfx-2d-raster` | 71 | 2D clear, fill, stroke, path, shape, gradient, mask, and blit raster operations. |
| `fgfx-2d-resources` | 41 | 2D surface, mask, texture-like, and render-target resource usage. |
| `fgfx-2d-layers` | 35 | 2D offscreen layer begin/end and composite behavior. |
| `fgfx-3d-primitives` | 80 | Fixed-function 3D point, line, triangle, strip, mesh, or vertex-array draws. |
| `fgfx-3d-depth-stencil` | 80 | 3D depth, stencil, color-mask, cull, viewport, and clipping behavior. |
| `fgfx-3d-resources-materials` | 55 | 3D mesh, vertex-array, texture, material, lighting, and normal data. |
| `fgfx-frame-graph-feedback` | 38 | Ordered multi-pass render-target feedback and texture/material feedback. |

## Tier Capability Matrix

| Tier | `fgfx-2d-state` | `fgfx-2d-raster` | `fgfx-2d-resources` | `fgfx-2d-layers` | `fgfx-3d-primitives` | `fgfx-3d-depth-stencil` | `fgfx-3d-resources-materials` | `fgfx-frame-graph-feedback` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `fgfx-2d-core` | 41 | 71 | 41 | 35 | 0 | 0 | 0 | 21 |
| `fgfx-2d-advanced` | 41 | 71 | 41 | 35 | 0 | 0 | 0 | 21 |
| `fgfx-3d-core` | 0 | 0 | 0 | 0 | 80 | 80 | 55 | 17 |
| `fgfx-3d-resource-material` | 0 | 0 | 0 | 0 | 55 | 55 | 55 | 17 |
| `fgfx-frame-graph-feedback` | 12 | 21 | 21 | 18 | 17 | 17 | 17 | 38 |

## Diagnostics

All defined capability groups and tier core groups have coverage.
