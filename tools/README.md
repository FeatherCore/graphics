# FGFX Tools

This directory is reserved for small host-side helpers used by both the C and
Rust implementations.

Planned tools:

- vector codegen for `tests/vectors/**/*.json`
- golden update/check workflow for committed PPM/hash baselines
- optional SDL vector viewers for PC-side visual inspection
- PPM/P6 dump path for no-window scene inspection
- host-side OBJ-to-vector conversion for small fixed-function mesh samples
- vector catalog generation/checking for per-scene documentation
- conformance profile checking for vector profile metadata and derived tiers
- image/hash comparison helper
- golden update helper for software reference output

`fgfx_profile_check.py` validates the host-side conformance profile contract
for committed vectors. It keeps top-level vector profiles restricted to
`fgfx-2d` and `fgfx-3d`, derives non-exclusive coverage tiers from existing
commands/resources/passes, checks those tiers against the golden manifest, and
can write a generated summary JSON under `build/` for review. It also derives
capability groups and can generate/check `docs/FGFX_CONFORMANCE_MATRIX.md`.
Matrix-Guided Software Oracle Coverage v1 through v4 use that matrix as the
review aid for the current 151-scene corpus; the matrix is generated
documentation, not a runtime capability promise.

Example:

```sh
python3 tools/fgfx_profile_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md

python3 tools/fgfx_profile_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md \
  --check
```

`fgfx_vector_catalog.py` generates `docs/FGFX_VECTOR_CATALOG.md` from
`tests/vectors/**/*.json` and `tests/golden/manifest.json`. It gives every
committed scene a stable row with its vector path, target, derived conformance
tiers, covered operations and data resources, check categories, and golden PPM.
Use `--check` in CI or CTest-style workflows to reject stale catalog output.

Example:

```sh
python3 tools/fgfx_vector_catalog.py \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --output docs/FGFX_VECTOR_CATALOG.md

python3 tools/fgfx_vector_catalog.py \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --output docs/FGFX_VECTOR_CATALOG.md \
  --check
```

`fgfx_obj_to_vector.py` is a host-side asset adapter, not a runtime FGFX
loader. It converts small Wavefront OBJ polygon meshes into existing FGFX 3D
vector JSON by parsing positions and faces, triangulating n-gons with a fan,
auto-fitting the mesh into clip space, and emitting flat normals plus a simple
solid Lambert material plus basic generated smoke checks. The v1 converter
intentionally records but does not load MTL files, texture images, UVs,
smoothing groups, animation, or scene hierarchy. Generated JSON can be
inspected under `build/` or copied into `tests/vectors/3d/` when the scene
should become part of the committed golden corpus.

Example:

```sh
python3 tools/fgfx_obj_to_vector.py /path/to/model.obj \
  --output build/obj-vectors/model.json \
  --name 3d-obj-model
```

OBJ Vector Adapter Fixture v1 commits the small source fixture at
`tests/fixtures/obj/truncated_icosahedron.obj` plus a CTest regression that
rebuilds a temporary vector from it and checks the converter/codegen contract.
The generated `3d-obj-truncated-icosahedron` vector/golden scene remains the
rendering contract; temporary converter output stays under `build/`.

The v0 codegen path keeps JSON vectors as the only hand-written scene source.
It generates Clang/C tests, Rust tests, and host-side scene catalogs used by
the optional SDL viewers. SDL remains a presenter only; it is not an FGFX
backend.

Clip/Transform State Stack v1 extends the JSON schema with state commands:
`push_state`, `pop_state`, `clip_rect`, `set_transform`, `concat_transform`,
`reset_transform`, and `set_opacity`. Generated Clang/C and Rust scenes replay
those commands through the same software oracle semantics. The vectors cover
nested scissor, affine transforms, opacity, transformed blit/mask/path, and 3D
clip scissor; dump/viewer tools still use the full software renderer.
Layer/Offscreen Group Composition v1 extends the schema with `begin_layer` and
`end_layer`. Generated Clang/C and Rust render paths provide explicit layer
workspace for those vectors, while the core default render APIs remain
workspace-free and return errors if a layer is used without one. The layer
vectors cover group opacity, nested composition, and layer interaction with
path/3D drawing.
Layer Planned Executor + Planner Tightening v1 keeps the same schema and adds
more layer vectors for empty groups, target-clipped composites,
transform-prefixed groups, and nested path/mask groups. Planned-executor tests
now bind layer workspace explicitly; dump/viewer tools still use the software
oracle render path with workspace for layer vectors.
Path/State Oracle Tightening v1 adds the `2d-path-state-oracle` vector for
stateful path behavior: transformed and clipped `fill_path`, opacity, push/pop
restoration, and non-invertible transform no-op. The Rust build scripts watch
the vector directories as well as existing JSON files, so adding a new vector
regenerates tests and scene catalogs without a manual clean.

Vector Coverage + Golden Baselines v1 extends the shared vector schema with
vector-local resources and additional already-supported operations:
`stroke_rect`, `line`, `stroke_path`, `blit`, indexed `draw_vertices`,
textured draws, triangle strips, culling, and depth/stencil edge cases.
Resources are generated into Clang/C and Rust code at build time; neither side
adds a runtime JSON parser.
3D Oracle Coverage + Raster Determinism v1 adds vectors for clipped indexed
point and line primitives, triangle-strip culling, and RGB565 textured alpha
blending. These remain full software-oracle vectors: hardware-shaped encoders
and future register emulators can compare against them, but dump/viewer tools
continue to render through the soft backend.
Vector Coverage + Golden Gate v2 adds six more software-oracle vectors without
expanding the JSON schema: state reset/concat, format/alpha blending, clipped
mask/blit behavior, depth compare matrices, stencil operation matrices, and
primitive edge cases. Layer/Offscreen Group Composition v1 adds three
offscreen-group vectors. Layer Planned Executor + Planner Tightening v1 adds
four more layer vectors. 2D Shape/Stroke Oracle Completeness v1 adds rounded
rect, ellipse/circle, and shape-transform-layer vectors. Stroke Style Oracle
Completeness v1 adds vectors for cap/join/dash strokes, independent rounded
corner radii, styled ellipses, and styled strokes through transform/layer
composition. That stage brought the committed golden set to 37 scenes before
the later 3D viewport/sampler additions. `check-all` is the preferred gate
because it verifies Clang/C, Rust, and the committed manifest in one run.
Layer State Prefix Oracle Alignment v1 keeps those layer artifacts meaningful:
`clip_rect`, affine transform, opacity, and push/pop prefixes must affect
`begin_layer(bounds)` identically in Clang/C and Rust.
Shape vectors use the full software oracle path; blitter/Nema-like encoders
remain diagnostics-only and do not advertise native rounded-rect or ellipse
support in this stage.
Styled stroke vectors also use the full software oracle path. The JSON schema
now accepts `stroke_style` and `corner_radii` objects, but hardware-shaped
encoders keep styled stroke, dash stroke, and independent corner radii disabled
until a backend explicitly implements those command models.
3D Viewport/Sampler/Clip Oracle v1 extends generated `draw_vertices` scenes
with optional `viewport`, `depth_range`, `texture_filter`, `wrap_u`, `wrap_v`,
`depth_clip`, and 16-value `mvp` fields. Generated C and Rust scenes use those
fields only for the fixed-function software oracle today; blitter/Nema-like
encoders remain conservative and do not advertise native 3D support.
3D Homogeneous Near-Plane Clipping v1 does not extend the JSON schema; it adds
line, triangle, and textured-triangle scenes that exercise `clip_w >= 1.0e-6`
software clipping through the existing `draw_vertices`, MVP, viewport, depth,
and sampler fields.
3D Full Homogeneous Frustum Clipping v1 also keeps the schema unchanged; it adds
left/right/top/bottom/z-plane and textured-strip scenes using the same
`draw_vertices` fields.
Depth Clip Policy v1 adds the optional `depth_clip_mode` field for
`draw_vertices` with `canonical`, `clamp`, and `disabled` values. Canonical is
the default and keeps full homogeneous frustum clipping. Clamp skips z-plane
frustum clipping and clamps mapped depth to `[0, 1]`; disabled skips z-plane
frustum clipping without clamping, while `depth_clip=true` still rejects
out-of-range mapped depth at fragment write time.
3D Mesh/Geometry Resource Model v1 adds vector-local meshes for non-indexed,
u16 indexed, and u32 indexed geometry. 3D Texture/Material Resource Model v1
adds vector-local textures/materials for solid, textured, and sampler-override
fixed-function material draws. Offscreen Render Target + Texture Feedback v1
adds multi-pass vectors with render-target surfaces that are sampled by later
passes through blit and material texture feedback. Material/Light v2 adds
vertex normals plus ambient, directional, and point light fields to the
generated fixed-function 3D vectors. 3D Camera/Transform State v1 adds
model/view/projection, optional normal-matrix, camera, and transformed
textured-mesh vectors. 3D Vertex Layout / Attribute Stream Model v1 adds
interleaved, separate-stream, and material-transform vertex-array vectors
using generated `vertex_arrays` data. The committed golden set is now 70
scenes, and
`check-all` remains the preferred gate because it verifies Clang/C, Rust, and
the committed manifest in one run.

Ordered Frame Graph / Multi-Pass API v1 does not change the vector schema or
golden count. It turns the same ordered multi-pass render-target feedback model
used by generated scenes into a public Clang/C and Rust API; dump/viewer tools
still render through the software oracle and `check-all` remains the artifact
gate under `build/golden-check/`.
Frame Graph Vector/Gate Integration v1 makes that linkage explicit in the
generated code. Clang/C `passes` scenes construct `fgfx_frame_graph_t` and call
`fgfx_context_render_frame_graph()`. Rust `passes` scenes render ordered pass
boundaries through `SoftBackend::render_frame_graph()` so render-target
feedback snapshots are refreshed before later passes consume them. The C pass
list is mutable in the frame graph ABI so prepare callbacks can populate or
refresh pass-local resources. That frame-graph stage kept the committed golden
count at 67 scenes.
Later vertex-layout vectors raise the current corpus to 70 scenes without
changing the frame graph execution path.
Frame Graph Planner + Diagnostics v1 does not change vector generation or the
golden count. It adds graph-level planning and Trace diagnostics around the
same ordered passes: `*_prepared` planning analyzes current lists without
prepare/complete side effects, while planned render builds per-pass plans after
prepare callbacks refresh feedback resources. `check-all` still validates the
software-oracle pixels and leaves the generated artifacts under
`build/golden-check/`.
Frame Graph Resource Hazard Validation v1 keeps the same golden count and
adds graph resource diagnostics: target writes plus blit, mask, direct
texture, and material texture reads are analyzed before render. Same-pass
feedback, future-pass reads, and stale-generation reads fail validation;
previous-pass current-generation feedback is legal. Trace graph diagnostics
can include resource access and hazard events, while `check-all` remains the
pixel/hash verification gate.
Frame Graph Resource Transition + Barrier Plan v1 also keeps the same golden
count. It converts valid graph access records into declarative cross-pass
resource transitions and barrier events, using existing surface ownership
rules on state copies only. The tools still render through the software oracle;
no platform cache maintenance, fence wait, hardware submit, or pass scheduling
is performed by the golden gate.

Current viewer commands:

```sh
build/clang-sdl/fgfx_sdl_viewer --list
build/clang-sdl/fgfx_sdl_viewer --scene 2d-basic-fill-gradient-mask --dump build/dumps/fgfx-c.ppm
cargo run --manifest-path rust/tools/fgfx-sdl-viewer/Cargo.toml -- --dump-dir build/dumps/rust-scenes
```

PPM files are generated artifacts and should not be committed. Interactive
viewer dumps created with `D` default to `build/dumps/`.

Current golden commands:

```sh
python3 tools/fgfx_golden.py update --c-dump build/clang/fgfx_vector_dump --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
python3 tools/fgfx_golden.py check-all --c-dump build/clang/fgfx_vector_dump --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
python3 tools/fgfx_golden.py check-all --diag --c-dump build/clang/fgfx_vector_dump --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Golden PPMs under `tests/golden/` are committed on purpose. Other PPMs remain
temporary debug output. Golden check runs keep their latest rendered artifacts
under `build/golden-check/clang` and `build/golden-check/rust` by default;
each directory receives `manifest.actual.json` with generated hashes, and
`check-all` writes `build/golden-check/manifest.compare.json` with the strict
Clang/C vs Rust vs committed-manifest comparison. Pass `--out-dir <dir>` to put
the generated PPM/RGBA files somewhere else. With `--diag`, `check-all` also
drives the C/Rust vector dump tools through `--diag-json`, writes generated
`*.diag.json` files beside those artifacts, and writes
`diagnostics.compare.json` after normalized comparison. It also writes
`diagnostics.summary.json` with per-scene plan stats, graph stats, event counts,
event-kind counts, target metadata, and normalized hashes. Diagnostic Trace
Ergonomics v2 extends those generated artifacts with decoded event names,
pass/outcome/fallback/barrier/backend names, decoded trace flag bitfields, and
aggregate profile/event/flag/stat totals. If a normalized C/Rust diagnostics
mismatch occurs, `diagnostics.diff.json` records deterministic field-level
differences with event index/kind/pass/op context before the command fails.
Diagnostic JSON is an audit artifact and should stay under `build/`.

Planner tests are normal unit tests, not separate tools. Dirty region and tile
analysis should never change golden pixels; run the golden checks after planner
changes to confirm that behavior. Frame Planner v1 is also tested as a unit
path: it aggregates dirty regions, tiles, barriers, backend caps, planned
surface state, stats, rough cost estimates, planning outcomes, and ordered
render-island passes without changing vector rendering. Fallback classification
is also covered there: bounded 2D fallback can be marked as an independent
prerender candidate, and virtual fallback surface planning can describe the
future temporary surface plus synthetic composite. These plans are declarative:
no temporary surface is allocated by the planner and no composite command is
inserted into the display list. Planned fallback execution is covered by unit
tests as an opt-in reference path; it does not change vector dump or SDL viewer
output paths, which continue to use the full software oracle renderer. The
planned executor currently covers gradient, mask, and bounded path fallback
for safe blend modes. Cacheability hints and runtime keys are planner
diagnostics for the default tools. The opt-in planned executor can now attach a
fallback-surface cache for static commands and for external-resource-dependent
fallback whose inputs carry stable `resource_id`/`generation` metadata. Vector
dump and SDL viewer output paths still use the full software oracle renderer.
Resource Lifetime Registry v1 is likewise optional infrastructure for tests,
planned execution, and future atlas/image caches; host dump/viewer tools do not
depend on it. Resource-Specific Cache Policy v1 adds the next optional layer:
fallback-cache entries can be constrained by cache class, byte budget, entry
budget, priority, and deterministic LRU eviction, while pinned entries are
protected from automatic eviction. These policies are used only by opt-in
planned execution/cache tests today; vector dump and SDL viewer output paths
still use the full software oracle renderer.
Resource Cache Users + Glyph Atlas Scaffolding v1 keeps the same boundary for
non-fallback caches: converted/decoded image cache entries, mask cache entries,
and A8 glyph-atlas storage are unit-test infrastructure, not dump/viewer tool
dependencies. The glyph atlas scaffold can allocate and upload A8 bitmaps and
export mask-surface views, but it does not decode fonts or images.
Glyph/Conversion Cache Users + Golden Artifact Manifest v1 adds helpers that
exercise those caches without changing tool rendering: glyph runs expand into
existing `MaskBlend` commands, same-size surface conversion can use converted
image cache entries, and golden check runs write `manifest.actual.json` beside
generated PPM/RGBA files for auditability.
Text/Image Adapter + Cache User v1 keeps that same tools boundary. Pre-shaped
text layout helpers and caller-decoder image helpers are unit-tested cache
users, but vector dump and SDL viewer continue to render through the full
software oracle. Decoded-image cache entries are keyed by
`resource_id`/`generation` plus destination format; cache miss or policy
reject falls back to invoking the caller decoder and does not change golden
pixels.
Trace Emulator Backend v1 is also
covered by unit tests rather than a host tool: it records in-memory events for
frame plans, passes, barriers, fallback surfaces, synthetic composites, and
unsupported ops. It does not replace vector dump or SDL viewer rendering.
DMA2D-like 2D Blitter Encoder + Fine-Grained 2D Caps v1 is also covered by
unit tests rather than a host tool. It validates that narrow 2D backends can
report only clear/fill/basic-blit capability, and can encode those native ops
into bounded command buffers while line, stroke, gradient, mask, path, and 3D
work stay on the planner's software-fallback path.
Backend Encoder Contract v1 keeps Trace and the generic blitter on a shared
frame-plan walker. The contract is unit-test-only scaffolding today: it
standardizes pass-local barrier traversal, pass-consumed behavior, fallback
surface callbacks, and synthetic composite callbacks without adding a tool or
changing dump/viewer rendering.
NemaGFX-like Command List Encoder v1 is also unit-test-only scaffolding. It
uses the same walker to encode a richer command-list shape for 2D operations
such as fill, stroke rect, line, scaled blit, gradient, and mask blend, plus
handoff/fallback/composite/overflow markers. It is not a host viewer, not a
vendor SDK wrapper, and not a hardware submit path.
NemaGFX-like Affine Blit v2 extends the same scaffolding with `BlitAffine`.
The shared vector schema now accepts `blit_affine` commands with `src_rect`,
`dst_bounds`, `dst_to_src`, filter, blend, and alpha-mode fields. Vector dump
and SDL viewer still render through the full software oracle; Nema-like command
encoding is covered by unit tests and remains an in-memory validation path.
BlitAffine Planned Fallback + Cache Safety v1 is also tested as an opt-in
planned executor path, not as a host tool. The planner can classify safe
`SrcOver`/`Add` affine blits as independent external-resource-dependent
fallback surfaces, while `Replace` remains ordered direct software. Cache
lookup/store requires a stable source `resource_id` and `generation`; anonymous
sources still render correctly without caching. A rotate/shear affine vector is
part of the committed golden set, and the dump/viewer tools continue to use the
full software oracle path.

Real register-level hardware emulators are intentionally deferred. Future host
tools may simulate a specific IP's register file, command FIFO/list, memory
access, IRQ/fence, and cache-ordering behavior, but those tools should sit
beside the current dump/viewer tools and compare against the soft backend. The
near-term tool priority remains shared vectors, golden checks, software-oracle
coverage, and planner/executor diagnostics rather than specific hardware
adaptation.

Resource/barrier planner tests are also normal unit tests. The host dump and
viewer tools prepare rendered surfaces for CPU read before exporting pixels, but
the v1 barrier model is declarative only. It records flush, invalidate, wait,
display sync, and ownership-transfer intent without calling any platform cache
or fence API.
