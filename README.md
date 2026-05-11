# FeatherCore Graphics

Graphics and GPU IP analysis workspace for FeatherCore.

This repository collects architecture notes, bring-up analysis, driver model
comparisons, and the first implementation of the Feather Graphics protocol
stack.

## Feather Graphics Protocol Stack

The initial protocol stack direction is documented in:

- [docs/FGFX_ARCHITECTURE.md](docs/FGFX_ARCHITECTURE.md)

That document also contains the current roadmap snapshot: near-term execution
order, active plan branches, medium/long-term work, and the final target for
FGFX.

The short version: `fgfx` uses a display list, a capability planner, hardware
backend command lists, and a first-class software renderer for correctness and
fallback.  The v0 implementation starts with Clang/C and Rust software
reference backends in parallel.

Hardware register emulation is part of the long-term plan, but it is not the
current center of gravity. The project should first make the FGFX protocol
stack, full-featured software oracle, shared vectors, golden checks, planner,
resource lifetime model, and opt-in planned executor solid. Later PC-side
emulators can model real register blocks, command queues, IRQ/fence behavior,
and memory ordering for specific IPs while comparing their output against
the soft correctness backend.

Current local baseline: the protocol stack baseline and API/FFI contract audit
have been committed locally on `main`, with no push performed. The Clang/C and
Rust software oracles are functionally aligned by the shared vector and golden
gate. The soft backend and C core sources have been split out of their large
prototype files into maintainable modules. Rust public APIs now return typed
`FgfxResult<T>` errors carrying an `FgfxStatus` that matches the C
`fgfx_status_t` contract; detailed messages remain diagnostic text, not the
cross-language contract. Public API / FFI Follow-up Audit v1 replaces the
remaining heuristic error classification in Rust public/runtime paths with
explicit typed statuses, keeps `fgfx-ffi` as a safe re-export placeholder
without freezing an unsafe ABI, and adds a codegen audit CTest so generated
vector scenes keep using public DisplayList helpers. Planner/frame-graph
diagnostics now have field-level C/Rust contract coverage for plan summary
flags, graph hazard/resource events, resource transitions, graph barriers, and
typed overflow/unsupported outcomes.
Software Oracle / Fallback Intervention v1 keeps the default render/vector/
golden path on the full soft oracle, aligns Rust `Caps` format/blend fields
with C `fgfx_caps_t`, and makes planned fallback intervention explicit:
bounded safe 2D may prerender and composite, while unsafe state, layer, 3D,
workspace-shortage, readback-risk, and unsupported cases remain ordered direct
software or explicit `Unsupported`. Software Oracle Edge Closure v2 keeps that
contract small-scene based and adds more 2D/3D oracle edge coverage without
adding hardware work. Software Oracle Vector Coverage v3 extends the same
small-vector strategy across state restore, source-boundary blits, degenerate
path/stroke layers, point/line stencil reads, u32 indexed geometry, and
perspective textured clipping. Software Backend Completeness Closure v1 closes
the current layer/state replay and point/line depth-stencil write gaps, and
adds Rust public DisplayList helpers for core 2D/3D commands without removing
the existing command surface. Software Oracle Feedback Coverage v1 extends the
same oracle contract through multi-pass render-target feedback: RGB565 and A8
offscreen targets can feed later 2D blit/mask/layer/affine paths, and 3D
offscreen color written under depth/stencil can feed later textured draws.
Shape Fallback Oracle Closure v1 fixes rounded-rect, rounded-radii, ellipse,
and styled shape fallback under the planned executor as ordered direct software
for limited backends; it covers clip, opacity, transform, state restore, and
layer workspace behavior without claiming native hardware shape support. The
OBJ Vector Adapter Sample v1 adds a host-side OBJ-to-vector converter and a
truncated-icosahedron 3D software-oracle sample using flat normals, a solid
Lambert material, and generated smoke checks. OBJ Vector Adapter Fixture v1
adds the source OBJ as a small host-tool fixture plus a converter/codegen CTest.
Software Oracle Vector Coverage v4 adds six more focused 2D/3D vectors for
transform reset, line/stroke clipping, mask/gradient state stacks, vertex-array
material attributes, alpha/depth blending, and 3D layer material edges. The
Fallback Diagnostics Ergonomics v1 makes planned fallback diagnostics easier
to audit by naming C/Rust trace flag bits for plan overflow, pass fallback
kind, layer fallback, fallback-surface cache hints, and stable cache keys; tests
also assert cache, downgrade, unsupported, and layer workspace stats.
Diagnostic Artifact Ergonomics v1 adds opt-in C/Rust JSON dumps beside the
golden check artifacts, so trace, plan, cost, barrier, and fallback data can be
audited without changing the committed PPM/hash baseline. Diagnostic Compare
Ergonomics v1 makes those generated diagnostics easier to review by adding a
per-scene summary artifact, deterministic mismatch diff output, and a CTest for
the host-side diagnostics helpers. Diagnostic Trace Ergonomics v2 adds decoded
event names and flag bitfields to generated diagnostics, extends
`diagnostics.summary.json` with aggregate profile/event/flag/stat totals, and
adds event-context mismatch details to `diagnostics.diff.json` while keeping
normalized C/Rust comparison strict. Backend-Neutral Planner/Fallback Contract v1
locks the current fallback planning contract with C/Rust table-driven tests:
safe bounded 2D fallback can stay independent and cache-visible, while
stateful path, replace affine/path, shape, layer, 3D, no-composite, and
capacity-shortage cases stay ordered direct software or explicit unsupported
without touching chip-shaped encoders. Backend-Neutral Planner/Fallback
Contract v2 keeps that contract conservative for non-default 2D state:
bounded gradient, mask, path, and affine fallback candidates wrapped by clip,
opacity, or transform now downgrade to ordered direct software with no
temporary fallback surface or synthetic composite, and C/Rust planned executor
tests assert pixel equivalence against full soft. Software Oracle
Vector Coverage v5 adds six more small edge vectors for empty/negative clip
bounds, nested layer alpha precision, transformed path/stroke miter behavior,
vertex-array material defaults, mesh transform/cull/depth behavior, and 3D
multipass material/layer feedback. Software Oracle Vector Coverage v6 adds
six more edge vectors for line/stroke reset behavior, A8 glyph-like masks in
layers, shape render-target feedback, textured vertex-array materials,
mesh/material stencil-alpha interlock, and vertex-array material feedback.
Software Oracle Vector Coverage v7 adds six more edge vectors for multipass
line/path/stroke feedback, A8/RGB565 render-target feedback, indexed
vertex-array material cull/depth behavior, normal-matrix alpha layers, and
stencil texture feedback. Hardware-Shaped Backend Freeze Docs v1 pauses
further Blitter2D and Nema-like implementation, hardening, and capability
expansion until a concrete chip/IP target is selected; the existing encoders
remain historical protocol-validation scaffolds only, with no real submit,
SDK dependency, register emulator, or chip-specific caps in the current track.
Conformance Profiles v1 turns the 127-scene corpus into a host-side profile
contract: every vector now uses `fgfx-2d` or `fgfx-3d`, and tooling derives
coverage tiers for 2D core/advanced, 3D core/resource-material, and
frame-graph feedback scenes without changing runtime APIs. Conformance Profile
Matrix v1 extends that host-side contract with capability group counts for 2D
state/raster/resources/layers, 3D primitives/depth-stencil/resources-materials,
and frame-graph feedback, so future vector work can target thin coverage areas
without making backend-native support claims. Matrix-Guided Software Oracle
Coverage v1 uses that matrix to add six targeted 2D/3D layer, resource,
material, and render-target feedback vectors, raising the corpus to 133
scenes. Matrix-Guided Software Oracle Coverage v2 continues the same
matrix-guided path with six more focused 2D state/resource/layer and 3D
resource/material/frame-graph feedback vectors, raising the corpus to 139
scenes. Matrix-Guided Software Oracle Coverage v3 adds six more focused
2D layer/mask/affine and RGB565/A8 state feedback vectors plus 3D
RGB565-texture vertex-array, alpha/stencil mesh layer, and vertex-array-to-mesh
feedback vectors, raising the corpus to 145 scenes. Matrix-Guided Software
Oracle Coverage v4 adds six focused atlas/resource, nested-layer mask, RGB565
path/shape affine, texture-atlas vertex-array, textured normal-matrix mesh, and
stencil/alpha mesh feedback vectors, raising the corpus to 151 scenes.
The latest verified gate is C 17/17, Rust workspace 274 tests, `check-all`
151 scenes, and `check-all --diag` 151 normalized diagnostic artifacts.

`tests/vectors/**/*.json` is the shared correctness source. The build uses
`tools/fgfx_vector_codegen.py` to generate Clang/C and Rust tests from the same
vectors; generated files stay under `build/` or Cargo `OUT_DIR`. The generated
[FGFX vector catalog](docs/FGFX_VECTOR_CATALOG.md) lists every committed scene,
its vector file, derived conformance tiers, covered operation/data categories,
checks, and golden PPM; the `fgfx_vector_catalog` CTest keeps it synchronized
with the JSON vectors and golden manifest. The
[FGFX conformance profile notes](docs/FGFX_CONFORMANCE_PROFILES.md) define the
host-side profile grouping, and the `fgfx_profile_check` CTest rejects stale or
invalid profile metadata. The generated
[FGFX conformance matrix](docs/FGFX_CONFORMANCE_MATRIX.md) summarizes the same
corpus by capability group. The `fgfx_vector_codegen_audit` CTest also
regenerates scene artifacts into `build/` and rejects generated Rust code that
directly pushes raw `Command` values instead of public DisplayList helpers.
Vector Coverage + Golden Baselines v1 extends that shared schema with local
RGBA/RGB565/A8 resources plus stroke rect, line, stroke path, blit, indexed
draws, textured draws, triangle strips, culling, and deeper depth/stencil edge
coverage. The committed golden set now contains strict C/Rust baselines for
those scenes too.
Vector Coverage + Golden Gate v2 thickens the corpus without changing public
API or renderer semantics. The shared vectors now also cover state reset and
transform concat edge cases, ARGB/alpha blending, clipped mask/blit behavior,
depth compare matrices, stencil operation matrices, and primitive boundary
cases. Layer/Offscreen Group Composition v1 adds three more scenes for group
opacity, nested offscreen composition, and layer interaction with path/3D
drawing. Layer Planned Executor + Planner Tightening v1 adds four additional
layer scenes for empty groups, clipped composites, transform-prefixed groups,
and nested path/mask groups. Later 3D resource, lighting, transform, and
vertex-layout stages extend the committed corpus to 70 scenes. 2D Golden/Vector
Coverage v3 adds four more edge scenes for gradient state, bilinear alpha
blits, even-odd path edges, and dash-phase strokes, bringing the corpus to
74 scenes. Software Oracle / Fallback Intervention v1 adds eight more scenes
for fallback gradient/cache timing, mask resource cache behavior, path state
downgrade, layer workspace edges, depth/stencil edges, sampler wrap/filter
edges, degenerate vertex layouts, and clip/culling boundaries, bringing the
corpus to 82 scenes. Software Oracle Edge Closure v2 adds six scenes for
affine state/alpha, layer format/blend, styled shape degenerates, vertex-layout
offset padding, depth/stencil/color-mask interlock, and material light/clip/
transform edges, bringing the corpus to 88 scenes. Software Oracle Vector
Coverage v3 adds six more scenes for state restore through layer replay,
source-boundary format blits, degenerate path/stroke layers, point/line
stencil reads, u32 indexed cull/transform behavior, and perspective textured
clip/wrap behavior, bringing the corpus to 94 scenes. Software Backend
Completeness Closure v1 adds two focused scenes for layer/state stack interlock
and point/line depth-stencil writes, bringing the corpus to 96 scenes.
Software Oracle Feedback Coverage v1 adds four multi-pass render-target
feedback scenes for RGB565 blit feedback, A8 mask feedback, affine/layer
feedback, and 3D depth/stencil texture feedback, bringing the corpus to 100
scenes. Shape Fallback Oracle Closure v1 adds two scenes for state-restored
shape fallback and styled shape fallback inside layers, bringing the corpus to
102 scenes. OBJ Vector Adapter Sample v1 adds one 3D mesh import sample for a
truncated icosahedron converted from OBJ into the existing vector schema,
bringing the corpus to 103 scenes.
`check-all` is the
recommended verification gate and leaves C/Rust PPM/RGBA artifacts under
`build/golden-check/`.
2D Shape/Stroke Oracle Completeness v1 adds rounded-rectangle and
ellipse/circle fill/stroke commands to the software oracle, including clip,
transform, opacity, and layer coverage. Hardware-shaped encoders do not claim
native support for these shapes yet; planner diagnostics keep them as ordered
software fallback when the selected backend lacks explicit shape caps.
Stroke Style Oracle Completeness v1 adds new styled stroke APIs for line, path,
rect, rounded rect, and ellipse with cap, join, dash, miter, and independent
corner radii support. Existing unstyled APIs keep their byte-identical golden
semantics; styled strokes are software-oracle features and remain ordered
software fallback for hardware-shaped encoders in this stage.
3D Viewport/Sampler/Clip Oracle v1 extends the fixed-function 3D oracle with
explicit viewport/depth-range state, sampler wrap/filter state, non-identity
MVP matrices in shared vectors, and viewport/clip intersection. The default
3D draw behavior stays compatible, while new vectors cover viewport depth
mapping, repeat/clamp texture sampling, perspective MVP, and viewport/scissor
intersection. Hardware-shaped 2D encoders still do not claim native 3D support.
3D Homogeneous Near-Plane Clipping v1 adds conservative `clip_w >= 1.0e-6`
clipping inside the software oracle. Points behind the near plane are rejected,
crossing lines get a clipped endpoint, and triangles/triangle strips are clipped
with Sutherland-Hodgman before the existing perspective divide, viewport,
depth/stencil, sampler, and color-mask paths run. 3D Full Homogeneous Frustum
Clipping v1 extends that path to the fixed planes `-w <= x/y/z <= w` for
points, lines, triangles, and triangle strips. Depth Clip Policy v1 keeps that
canonical mode as the default, but adds explicit `clamp` and `disabled` modes
for long-term backend and content needs. `depth_clip=true` remains an extra
per-fragment mapped-depth guard. Hardware 3D command encoding remains deferred.
3D Mesh/Geometry Resource Model v1 adds CPU-visible vertex buffer, index
buffer, and mesh resources plus `DrawMesh`. The software oracle expands
`DrawMesh` through the same fixed-function path as `DrawVertices`, including
u16/u32 indices, MVP, sampler, viewport, clipping, depth/stencil, and color
mask state. Resource IDs and generations are available for geometry lifetime
diagnostics and future upload/cache invalidation, but v1 does not perform GPU
buffer upload or hardware submission.
3D Texture/Material Resource Model v1 adds reusable texture wrappers and
fixed-function material resources. Material draws are additive APIs that map
back to the same software 3D raster path with vertex-color, solid-color,
textured, and textured-vertex-color modes; no shader API, GPU upload, or
hardware emulator is introduced.
Offscreen Render Target + Texture Feedback v1 keeps `Surface` as the render
target container and adds render-target resource identity plus texture feedback
helpers. Completed offscreen passes can be sampled by later passes as textures
or material inputs in shared vectors; same-pass feedback, GPU upload, and
hardware submission remain out of scope.
Material/Light v2 adds fixed-function Gouraud Lambert lighting on top of the
existing texture/material/mesh resource model. Vertices now carry normals,
materials choose `Unlit` or `Lambert`, and 3D state can provide ambient,
directional, and point lights. The default remains unlit and byte-compatible;
lighting is still software-oracle work, not a shader or hardware-upload path.
3D Camera/Transform State v1 adds explicit model/view/projection transform
draw paths and optional normal matrices. Existing direct-MVP APIs remain
compatible; transform draws compute `projection * view * model * vertex`, and
Lambert lighting uses world-space positions/normals in the software oracle.
3D Vertex Layout / Attribute Stream Model v1 adds descriptive vertex arrays
with caller-defined streams and attributes for position, texcoord, color, and
normal data. The software oracle decodes `Float2`/`Float3`/`Float4` and
`U8x4Unorm` streams into canonical vertices before reusing the existing MVP,
material, lighting, clipping, depth/stencil, sampler, and blend paths. Existing
fixed `draw_vertices` and mesh APIs stay compatible; hardware-shaped encoders
remain conservative ordered software fallback for these new draw forms.
Ordered Frame Graph / Multi-Pass API v1 promotes the existing multi-pass
render-target feedback path from vector codegen into a public ordered pass API.
It executes passes exactly in caller order, validates missing workspaces and
same-pass feedback, supports prepare/complete callbacks for resource refresh,
and does not perform scheduling, hardware submission, or register emulation.
Frame Graph Vector/Gate Integration v1 connects the generated multi-pass
vectors to that public API. Clang/C generated pass scenes now build and execute
`fgfx_frame_graph_t`; Rust generated pass scenes render through
`SoftBackend::render_frame_graph()` at each ordered pass boundary so feedback
snapshots stay aligned with the software oracle. The C pass list pointer is
mutable for prepare-time pass construction/resource refresh. This stage does
not add scenes or change pixels; it kept the corpus at 67 before later
vertex-layout vectors raised the current corpus to 70 scenes.
Frame Graph Planner + Diagnostics v1 layers existing per-pass `FramePlan`
storage onto that ordered graph. Prepared planning analyzes current pass lists
without callbacks; planned render runs prepare, validates, builds the pass
plan, renders, and completes each pass in order. Graph plans aggregate
cost/outcome/barrier/fallback/overflow stats, and Trace can encode one
graph-level diagnostic stream for all planned passes. It remains diagnostics
only: no scheduling, hardware submit, register emulator, new vectors, or
golden pixel changes.
Frame Graph Resource Hazard Validation v1 adds graph-level read/write access
analysis for ordered passes. The validator records target writes plus blit,
mask, direct texture, and material texture reads; same-pass feedback, future
pass reads, and stale generation reads are strict errors. Previous-pass
feedback with current generation is legal, anonymous aliases are diagnostic
only, and Trace can emit resource access/hazard events. Pixels and golden
scene count remain unchanged.
Frame Graph Resource Transition + Barrier Plan v1 adds the corresponding
graph-level declarative transition plan. It reuses existing surface
prepare/commit rules on resource state copies to explain cross-pass
`FlushCpu`, `WaitGpu`, `InvalidateCpu`, `DisplaySync`, and
`OwnershipTransfer` needs for target writes and later source reads. This is
diagnostic planning only: it does not execute cache maintenance or fences,
does not reorder passes, and does not change golden pixels.
Planner/Frame-Graph Diagnostics Tightening v1 fixes the diagnostic contract
around existing fields: Trace plan summaries now report all planner overflow
flags, graph traces assert concrete access/hazard/transition/barrier indices,
and C/Rust tests lock the aggregate graph stats and typed error categories.

## Build

Clang/C implementation:

```sh
cmake -S . -B build/clang
cmake --build build/clang
ctest --test-dir build/clang --output-on-failure
```

Rust implementation:

```sh
cd rust
cargo test --workspace
```

Planner v1 is covered by the default Clang/C and Rust tests. It analyzes dirty
regions, tile splits, surface ownership state, and declarative barrier plans
without changing soft-renderer output. Frame Planner v1 additionally
aggregates dirty regions, tiles, barriers, backend caps, planned surface state,
and lightweight stats for future hardware backend selection. Capability/Cost
Planner v1 adds deterministic rough cost estimates and native/software/fallback
outcome counts. Render Island Planner v1 groups the ordered display list into
native/software/fallback passes with deterministic pass-local cost and barrier
ranges. Fallback Classification Planner v1 marks bounded 2D fallback as
independent prerender candidates when the backend can composite them, while 3D
and overflow fallback stay ordered direct software. Virtual Fallback Surface
Planner v1 adds declarative virtual fallback surfaces and synthetic composite
descriptors for those independent candidates. These are planner diagnostics
only today and do not allocate temporary memory, insert commands, submit
hardware work, or alter pixels. Planned Fallback Execution v1 adds an opt-in
reference executor for tests: native passes are soft-emulated, safe
`GradientRect`/`MaskBlend` fallback can render into temporary surfaces and
composite back. Safe Fallback Execution + Cache Hints v1 also allows bounded
`FillPath`/`StrokePath` fallback to use the temporary-surface path when the
blend is `SrcOver` or `Add`; `Replace` remains ordered direct software.
Planner virtual fallback surfaces now expose declarative cache hints and
runtime cache keys. Fallback Surface Cache v1 adds an opt-in planned executor
cache for `StaticCommand` fallback surfaces. External Resource Identity +
Cache Safety v1 adds `resource_id` and `generation` metadata to surfaces, so
external-resource-dependent fallback such as `MaskBlend` can also be cached
when every external input has a stable resource identity. Anonymous external
surfaces remain uncached. Resource Lifetime Registry v1 adds an optional
caller-owned registry for allocating those IDs, tracking generations, releasing
resources, and invalidating dependent fallback-cache entries.
Resource-Specific Cache Policy v1 adds opt-in policy metadata and deterministic
budget/priority eviction for fallback-surface cache entries. The policy layer
is shared with the registry model so future decoded images, converted images,
masks, and glyph atlases can use the same cache vocabulary. With no policy
bound, fallback cache behavior remains compatible with the previous v1 path.
Resource Cache Users + Glyph Atlas Scaffolding v1 makes that vocabulary usable
outside fallback execution: Clang/C exposes a caller-owned resource cache with
entry storage plus a pixel arena, Rust exposes a bounded `ResourceCache`, and
both can cache converted/decoded image, mask, and glyph-atlas surfaces by
`resource_id`/`generation`. A small A8 glyph atlas scaffold adds deterministic
shelf allocation, bitmap upload, generation bumping, and mask-surface views.
It is still infrastructure only; no image decoder, font rasterizer, hardware
submit path, vector dump path, or SDL viewer path depends on it.
Software Oracle / Fallback Intervention v1 tightens the current execution
boundary without adding hardware work. Rust `Caps` now exposes
`surface_formats`, `texture_formats`, and `blend_modes` helpers matching the C
capability bits; planners on both sides use target format, source texture
format, blend, filter, layer, scratch, workspace, and cache-safety conditions
when deciding native, independent fallback, ordered direct software, or
explicit unsupported outcomes. The soft backend declares the full current
protocol capability set, while hardware-shaped backends remain contract test
fixtures until real submit/register work resumes later. Software Oracle Edge
Closure v2 keeps the same boundary and adds planned executor pixel-equivalence
checks for cache store failure plus typed invalid-contract assertions for
vertex layout and material edge cases.
Glyph/Conversion Cache Users + Golden Artifact Manifest v1 adds the first
user-facing helpers on top of that scaffold: glyph runs can expand atlas
entries into ordinary `MaskBlend` commands, and same-size surface conversion
can populate converted-image cache entries keyed by source
`resource_id`/`generation` plus destination format. Golden checks now also
write `manifest.actual.json` beside generated PPM/RGBA artifacts so each run's
output can be audited against the committed manifest.
Text/Image Adapter + Cache User v1 adds the next lightweight users without
moving decoding or shaping into FGFX. Text helpers consume pre-shaped glyph
IDs, advances, offsets, and a baseline, then expand positioned atlas glyphs
into the existing mask-blend display-list path. Image helpers wrap a
caller-provided decode callback and decoded-image cache lookup/store keyed by
`resource_id`/`generation` plus destination format. Cache miss, policy reject,
and store failure remain safe fallback cases; the default renderer, vector
dump, SDL viewer, and golden scenes still use the full software oracle path.
Stateful Backend ABI + Trace Emulator Backend v1 makes Clang/C backends carry
`userdata` and adds a backend-neutral in-memory trace backend on both C and
Rust. The trace path records planned passes, barriers, fallback surfaces,
synthetic composites, unsupported ops, and overflow without writing pixels or
modeling a specific GPU IP.
DMA2D-like 2D Blitter Encoder + Fine-Grained 2D Caps v1 adds explicit
operation caps for `clear`, `fill_rect`, `stroke_rect`, `line`, `blit`, scaled
blit, nearest, and bilinear sampling. A generic Clang/C and Rust blitter
backend now encodes native clear/fill/same-size blit operations into bounded
in-memory command buffers while unsupported operations stay on the planner's
software-fallback path. It is an encoder scaffold only; it does not write
pixels or submit hardware.
Backend Encoder Contract v1 adds a shared frame-plan walker used by both Trace
and the generic blitter encoder. The walker owns the deterministic traversal
order for frame begin, caps/summary, pass-local barriers, pass begin/op/end,
virtual fallback surfaces, synthetic composites, and frame end. Existing Trace
and Blitter wrapper APIs remain intact; their outputs now come through the
same contract so future hardware-shaped encoders do not need to hand-roll the
same pass/barrier/fallback traversal.
NemaGFX-like Command List Encoder v1 adds the first richer GPU/IP-shaped
command-list experiment on top of the same walker. It is not a vendor SDK
wrapper and has no vendor dependency. It reports native 2D command-list caps
for clear/fill, stroke rectangles, lines, scaled nearest/bilinear blits,
gradients, and A8 mask blend, while path and 3D work stay on the planner's
software-fallback path. The output is a deterministic in-memory command buffer
with `SetTarget`, `SetClip`, native drawing commands, barriers, software
handoff markers, virtual fallback-surface descriptors, synthetic composites,
unsupported markers, and explicit overflow.
NemaGFX-like Affine Blit v2 adds `BlitAffine` to the display-list protocol,
software oracle, caps model, shared JSON vectors, and Nema-like command list.
The operation uses a 16.16 `dst_to_src` transform from target pixel-center
coordinates to source pixel-center coordinates. The generic DMA2D-like blitter
does not advertise this cap and falls back to software; the Nema-like encoder
advertises it and emits an in-memory `BlitAffine` command. The default renderer
still defines correctness through the soft backend.
BlitAffine Planned Fallback + Cache Safety v1 wires transformed blits into the
existing opt-in planned fallback path. A non-native affine blit with `SrcOver`
or `Add` can now become an independent virtual fallback surface when the
backend can composite; `Replace` remains ordered direct software. Affine
fallback cache entries are external-resource dependent and are looked up or
stored only when the source surface has stable `resource_id`/`generation`
metadata. The planned executor can render affine fallback into a local
temporary surface, composite it back, and use cache hits without requiring
scratch space. Vector dump, SDL viewer, and the default render API remain on
the full software oracle path.
Clip/Transform State Stack v1 adds protocol-level 2D state commands before
more hardware-specific work: push/pop, clip rectangles, affine transform
set/concat/reset, and per-state opacity. `Clear` remains a full-target clear,
while clip acts as scissor for 2D and 3D writes and transform/opacity affect
2D drawing. State commands are replayed by the software oracle and planner but
do not count as draw ops. Shared vectors now cover nested clip/transform,
transformed blit/mask/path, opacity, and 3D scissor behavior with committed
PPM/RGBA golden baselines.
Path/State Oracle Tightening v1 strengthens that software oracle by making
path fill/stroke fully state-aware in both Clang/C and Rust. Path pixels now
respect clip, transform, opacity, and blend; non-invertible path transforms are
no-op; planner dirty bounds replay the same state; and state-modified path
fallback stays ordered-direct software in the planned executor. The
`2d-path-state-oracle` vector and golden baseline cover this behavior.
3D Oracle Coverage + Raster Determinism v1 expands the fixed-function 3D
oracle coverage before hardware-specific emulator work. Points and lines now
respect state clip/scissor consistently in both Clang/C and Rust; point, line,
and triangle fragments share stencil test, depth test, stencil update, depth
write, and color-write mask semantics. New shared vectors and golden
baselines cover clipped indexed point/line draws, triangle-strip culling, and
RGB565 textured alpha blending through the 3D pipeline.
3D Viewport/Sampler/Clip Oracle v1 adds explicit fixed-function 3D state for
viewport, depth range, sampler filter/wrap, depth clipping, and MVP matrices.
The software oracle maps vertices through MVP, perspective divide, viewport,
and depth range; fragments write only inside target bounds, viewport, and the
current clip scissor. Shared vectors and golden baselines now cover viewport
depth range, sampler wrap, perspective MVP, and viewport/clip intersection.
Vector Coverage + Golden Gate v2 adds six more shared vectors for alpha/format
edges, state reset/concat behavior, mask/blit clipping, depth comparison
coverage, stencil operation coverage, and primitive edge cases. No renderer,
planner, backend, or JSON schema semantics changed; the update only expands
the correctness corpus and committed golden baselines.
Layer/Offscreen Group Composition v1 adds bounded group rendering to the
software oracle. C exposes `fgfx_dl_begin_layer()` / `fgfx_dl_end_layer()` plus
`fgfx_context_render_with_workspace()` and caller-owned
`fgfx_layer_workspace_t` storage; default rendering returns a clear error when
a layer appears without workspace. Rust exposes the same protocol with
`LayerWorkspace` and `SoftBackend::render_with_workspace()`. Hardware-shaped
encoders do not advertise native layer support yet, so layers remain ordered
software fallback in planner/encoder experiments. The initial layer vectors
cover group opacity, nested layer composition, and layer interaction with
path/3D drawing.
Layer Planned Executor + Planner Tightening v1 makes those layer semantics
available to the opt-in planned executor too. C planned execution can bind a
caller-owned `fgfx_layer_workspace_t` through
`fgfx_executor_workspace_set_layer_workspace()`, and Rust exposes
`SoftBackend::render_planned_with_workspace()`. Planner dirty analysis now
marks only top-level layer composite bounds for parent-target dirtiness, while
layer-internal draws stay local to the temporary surface. Non-layer-capable
hardware-shaped backends still report ordered software fallback for layer
content instead of pretending native support. Four new layer vectors bring the
layer coverage into the committed golden corpus.
Layer State Prefix Oracle Alignment v1 tightens `begin_layer(bounds)` under
active 2D state: layer bounds now replay current clip and affine transform
before allocating the temporary surface, and Rust `render_with_workspace()`
uses the same state-prefix translation as Clang/C. The clipped and transformed
layer vectors are part of the golden gate.
2D Shape/Stroke Oracle Completeness v1 adds `fgfx_dl_fill_rounded_rect()`,
`fgfx_dl_stroke_rounded_rect()`, `fgfx_dl_fill_ellipse()`, and
`fgfx_dl_stroke_ellipse()` plus matching Rust display-list methods. The new
shape vectors cover rounded rects, ellipses/circles, opacity, transforms, and
layer composition.
Stroke Style Oracle Completeness v1 adds `fgfx_stroke_style_t`,
`fgfx_corner_radii_t`, and matching Rust `StrokeStyle` / `CornerRadii` models.
New styled stroke display-list APIs cover cap, join, dash, miter, independent
corner radii, transform, clip, opacity, and layer composition while keeping the
older line/path/shape APIs unchanged. 3D Homogeneous Near-Plane Clipping v1 and
3D Full Homogeneous Frustum Clipping v1 add line, triangle, z-plane, and
textured-strip clipping vectors. Depth Clip Policy v1 adds clamp/disabled depth
clip mode vectors. 3D Mesh/Geometry Resource Model v1 adds mesh triangle,
indexed textured mesh, and strip/depth-policy mesh vectors. 3D
Texture/Material Resource Model v1 adds solid, textured, and sampler-override
material vectors. Offscreen Render Target + Texture Feedback v1 adds two 2D
feedback vectors and one 3D material feedback vector; the committed golden
corpus now contains 59 scenes. Material/Light v2 adds directional light, point
attenuation, textured lighting, and normal-driven mesh lighting vectors; the
committed golden corpus now contains 63 scenes. 3D Camera/Transform State v1
adds model lighting, camera view/projection, non-uniform normal-matrix, and
transformed textured mesh vectors; the committed golden corpus now contains 67
scenes. 3D Vertex Layout / Attribute Stream Model v1 adds interleaved,
separate-stream, and material-transform vertex-array vectors; the committed
golden corpus reaches 70 scenes. 2D Golden/Vector Coverage v3 adds gradient
state, bilinear alpha blit, even-odd path, and dash-phase stroke edge scenes;
the committed golden corpus then reached 74 scenes. Software Oracle / Fallback
Intervention v1 adds fallback/cache/workspace and 3D edge scenes for the
software oracle and raises the committed corpus to 82 scenes. Software Oracle
Edge Closure v2 adds six additional 2D/3D edge scenes and raises the committed
corpus to 88 scenes. Software Oracle Vector Coverage v3 adds six more
small-scene oracle vectors and raises the committed corpus to 94 scenes.
Software Backend Completeness Closure v1 adds layer/state interlock and
point/line depth-stencil write vectors and raises the committed corpus to
96 scenes. Software Oracle Feedback Coverage v1 adds four focused multi-pass
render-target feedback vectors and raises the committed corpus to 100 scenes.
Shape Fallback Oracle Closure v1 adds rounded-rect, rounded-radii, ellipse,
and styled shape fallback vectors for planned-executor state/layer edges and
raises the committed corpus to 102 scenes.
OBJ Vector Adapter Sample v1 adds a host-side OBJ-to-vector adapter plus a
truncated-icosahedron vector/golden scene and raises the committed corpus to
103 scenes.
OBJ Vector Adapter Fixture v1 adds the source OBJ test fixture and a
converter/codegen regression without changing the committed golden corpus.
Software Oracle Vector Coverage v4 adds six targeted vectors for transform
reset, line/stroke clipping, mask/gradient state stacks, mixed vertex-array
material attributes, alpha/depth blending, and 3D layer material edges, raising
the committed corpus to 109 scenes.
Software Oracle Vector Coverage v5 adds six targeted vectors for
empty/negative clip bounds, nested layer alpha precision, path/stroke miter
edges under transform, vertex-array material defaults, mesh transform/cull/
depth behavior, and 3D multipass material layer feedback, raising the committed
corpus to 115 scenes.
Software Oracle Vector Coverage v6 adds six targeted vectors for line/stroke
transform reset, A8 glyph-like mask layer state, shape render-target feedback,
textured vertex-array material streams, mesh/material stencil-alpha behavior,
and render-target vertex-array material feedback, raising the committed corpus
to 121 scenes.
Software Oracle Vector Coverage v7 adds six targeted vectors for multipass
path/stroke render-target feedback, A8 stroke mask feedback, RGB565 stroke
affine layer feedback, indexed vertex-array material cull/depth edges,
normal-matrix alpha layer material draws, and multipass stencil texture
feedback, raising the committed corpus to 127 scenes.
Matrix-Guided Software Oracle Coverage v1 adds six targeted vectors from the
conformance matrix thin spots: 2D layer/resource stack feedback, A8/RGB565
mask/layer feedback, affine resource layer feedback, vertex-array texture
feedback with depth, mesh material normal-matrix layer feedback, and stencil
material texture feedback, raising the committed corpus to 133 scenes.
Matrix-Guided Software Oracle Coverage v2 adds six more targeted vectors for
state/layer/resource reset feedback, mask/gradient format feedback,
path/shape affine stack feedback, vertex-array material layer feedback, mesh
stencil/normal feedback, and multipass texture alpha/depth feedback, raising
the committed corpus to 139 scenes.
Matrix-Guided Software Oracle Coverage v3 adds six more targeted vectors for
layer/mask affine clip feedback, RGB565/A8 layer state feedback,
path/stroke/resource layer feedback, RGB565-textured vertex-array feedback,
alpha/stencil mesh layer feedback, and vertex-array-to-mesh multipass
feedback, raising the committed corpus to 145 scenes.
Matrix-Guided Software Oracle Coverage v4 adds six more matrix-guided vectors
for resource-atlas layer feedback, nested-layer mask reset feedback,
path/shape RGB565 affine feedback, vertex-array texture-atlas depth feedback,
textured normal-matrix mesh feedback, and stencil/alpha mesh feedback, raising
the committed corpus to 151 scenes.
Fallback Diagnostics Ergonomics v1 does not add scenes; it fixes the trace flag
contract for planner overflow, pass fallback classification, layer fallback,
fallback-surface cache hints, stable cache keys, and synthetic composite fields
without changing pixel output.
Diagnostic Artifact Ergonomics v1 also does not add scenes; it adds
`--diag-json` and `--diag-dir` to the C/Rust vector dump tools plus
`fgfx_golden.py check-all --diag` for generated diagnostics comparison.
Diagnostic Trace Ergonomics v2 also keeps the 151-scene corpus unchanged; it
adds decoded event names, pass/outcome/fallback/barrier/backend names,
resource flag bitfields, aggregate diagnostic summaries, and event-context
mismatch diffs for generated diagnostics artifacts.
Ordered Frame Graph / Multi-Pass API v1 does not add scenes; it productizes the
existing multi-pass behavior and keeps that corpus unchanged.
The default renderer, vector dump, and SDL viewer remain on the full software
oracle path.

Golden image/hash correctness:

```sh
cmake --build build/clang --target fgfx_vector_dump
cargo build --manifest-path rust/tools/fgfx-vector-dump/Cargo.toml
python3 tools/fgfx_golden.py update --c-dump build/clang/fgfx_vector_dump --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
python3 tools/fgfx_golden.py check-all --c-dump build/clang/fgfx_vector_dump --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Committed golden files live in `tests/golden/`.  PPM/P6 images are for visual
inspection, while `manifest.json` also records raw RGBA8888 hashes so alpha is
covered by strict checks. `check-c` and `check-rust` also leave their rendered
verification artifacts under `build/golden-check/clang` and
`build/golden-check/rust` by default, so the generated PPM/RGBA files can be
inspected after each run. Each directory contains `manifest.actual.json`, and
`check-all` also writes `build/golden-check/manifest.compare.json` to prove
Clang/C, Rust, and the committed manifest all agree. Use `--out-dir <dir>` to
override that location. Add `--diag` to `check-all` to also emit
`*.diag.json` files under the C/Rust artifact directories plus
`build/golden-check/diagnostics.compare.json` and
`build/golden-check/diagnostics.summary.json`; these diagnostics are generated
audit artifacts and are not committed as golden files. Diagnostic events
include decoded names and flag bitfields, while the summary includes aggregate
profile, event-kind, flag, plan-stat, and graph-stat totals. If normalized
C/Rust diagnostics diverge, the tool writes
`build/golden-check/diagnostics.diff.json` with deterministic field-level
differences plus event index/kind/pass/op context before failing.

Optional SDL host vector viewer:

```sh
cmake -S . -B build/clang-sdl -DFGFX_WITH_SDL_VIEWER=ON
cmake --build build/clang-sdl --target fgfx_sdl_viewer
build/clang-sdl/fgfx_sdl_viewer --list
build/clang-sdl/fgfx_sdl_viewer --scene 2d-basic-fill-gradient-mask
build/clang-sdl/fgfx_sdl_viewer --scene 2d-basic-fill-gradient-mask --dump build/dumps/fgfx-c.ppm
build/clang-sdl/fgfx_sdl_viewer --dump-dir build/dumps/clang-scenes
```

Rust SDL host viewer:

```sh
cargo run --manifest-path rust/tools/fgfx-sdl-viewer/Cargo.toml -- --list
cargo run --manifest-path rust/tools/fgfx-sdl-viewer/Cargo.toml -- --scene 3d-basic-depth-triangle
cargo run --manifest-path rust/tools/fgfx-sdl-viewer/Cargo.toml -- --scene 3d-basic-depth-triangle --dump build/dumps/fgfx-rust.ppm
cargo run --manifest-path rust/tools/fgfx-sdl-viewer/Cargo.toml -- --dump-dir build/dumps/rust-scenes
```

The SDL viewers are PC development tools only. SDL presents the RGBA8888
surface produced by the soft backend; it is not an FGFX backend or embedded
dependency. PPM dumps are debug artifacts; keep them under `build/`, `out/`,
or a temporary directory.
Interactive viewer dumps created with `D` default to `build/dumps/`.
Vector dump and viewer readout paths prepare surfaces for CPU read through the
declarative barrier planner. No real platform cache operation is executed in
the host tools.

## Initial Scope

- Arm Mali GPU driver stack analysis
- Think Silicon NEMA GPU/display IP analysis
- Vivante GPU driver stack analysis
- Linux, U-Boot, LVGL, and FeatherOS graphics integration notes
- MCU/MPU graphics memory model and framebuffer planning

## Layout

```text
clang/             Clang/C ABI, core, diagnostics, and backend encoders
rust/              Rust workspace for core, backends, diagnostics, FFI, and tools
tests/vectors/     shared Clang/Rust vector schema and golden-test inputs
tools/             host-side vector/hash helper area
docs/              analysis notes and design documents
```
