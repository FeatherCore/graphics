# FGFX Conformance Profiles

This document describes the host-side conformance grouping used by the shared
vector corpus. It is an audit and coverage contract for `tests/vectors`, not a
runtime C ABI or Rust API.

中文：本文说明共享 vector 语料使用的宿主侧 conformance 分组。它是
`tests/vectors` 的审计/覆盖合同，不是运行时 C ABI 或 Rust API。

The top-level vector `profile` field is intentionally coarse:

- `fgfx-2d`: 2D display-list and software-oracle scenes.
- `fgfx-3d`: fixed-function 3D software-oracle scenes.

`tools/fgfx_profile_check.py` derives non-exclusive tiers from the existing
scene commands, resources, and pass structure:

- `fgfx-2d-core`: all 2D display-list scenes.
- `fgfx-2d-advanced`: 2D scenes covering state, layers, paths, masks,
  resources, shapes, affine blits, or render-target feedback.
- `fgfx-3d-core`: all 3D fixed-function primitive scenes.
- `fgfx-3d-resource-material`: 3D scenes using meshes, vertex arrays,
  textures, materials, or resource-backed draws.
- `fgfx-frame-graph-feedback`: ordered multi-pass or render-target feedback
  scenes.

Conformance Profile Matrix v1 adds derived capability groups on top of those
tiers: 2D state, 2D raster, 2D resources, 2D layers, 3D primitives, 3D
depth/stencil, 3D resources/materials, and frame-graph feedback. The generated
matrix lives in `docs/FGFX_CONFORMANCE_MATRIX.md` and is still host-side corpus
coverage only; it is not a backend-native support promise.

Matrix-Guided Software Oracle Coverage v1 through v7 use those groups to grow
the committed corpus to 169 scenes, with additional coverage in 2D
state/layers/resources, 3D resources/materials, and frame-graph feedback.
`docs/FGFX_SOFTWARE_ORACLE_COVERAGE_CONVERGENCE.md` records that post-v7 corpus
as the current bounded baseline and defines the named triggers required before
future vector growth.

The checker enforces that every committed vector uses one of the allowed
top-level profiles, maps to at least one derived tier, exists in the committed
golden manifest, and that every derived tier has coverage. The optional summary
JSON is generated under `build/` for review and is not committed.

Run the profile check directly:

```sh
python3 tools/fgfx_profile_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md
```

The generated vector catalog includes the same derived tier and capability
summary information for per-scene review.
