# Feather Graphics Architecture

`fgfx` is a lightweight, portable graphics protocol stack for MCU/MPU
systems.  Its job is to turn UI, 2D, and 3D scene drawing requests into
efficient backend work while preserving correct rendering semantics across very
different hardware blocks such as NemaGFX/NemaP, Dave2D, Vivante, Mali, DMA
engines, and pure software rendering.

中文：`fgfx` 是面向 MCU/MPU 的轻量、可移植图形协议栈。它的目标是在保持正确渲染语义的
前提下，把 UI、2D 和 3D 绘制请求转换成适合不同 backend 的工作单元；这些 backend
可能是 NemaGFX/NemaP、Dave2D、Vivante、Mali、DMA 引擎，也可能是纯软件渲染。

The central design rule is:

```text
hardware backends are fast paths; the software backend defines correctness.
```

中文核心原则：硬件后端只是快速路径，软件后端定义正确性。

## Goals

- Keep the public drawing model portable across backends.
- Let each hardware backend declare only the features it really supports.
- Preserve rendering correctness when backend features are missing.
- Prefer local fallback over whole-frame software rendering.
- Minimize GPU submissions, barriers, framebuffer readbacks, and temporary
  buffers.
- Support both 2D and 3D rendering through explicit capability profiles instead
  of assuming every target has the same graphics pipeline.
- Support both Clang/C and Rust implementations to compare portability, safety,
  and performance boundaries.

## Non-Goals

- Do not pretend every backend can draw every operation.
- Do not force a whole frame into one hardware command list when dependencies
  make that unsafe.
- Do not hide semantic changes behind "best effort" rendering.  If quality or
  behavior is downgraded, the planner must know.
- Do not make OpenGL/Vulkan compatibility the goal.  `fgfx` supports 2D and 3D,
  but it should not become a large general-purpose desktop graphics API clone.
- Do not force 3D concepts into small 2D-only backends.  2D blitters, DMA
  engines, and UI accelerators remain first-class targets.

## Core Principles To Keep

`fgfx` should absorb useful ideas from LVGL, TouchGFX, vendor SDKs, and GPU
DDKs without becoming a clone of any of them.

The principles that should not change are:

```text
planner-first
software-defined correctness
hardware as optional fast paths
local fallback before whole-frame fallback
explicit capability and cost reporting
2D and 3D as profiles, not mandatory global features
small embeddable core
portable Clang/C ABI plus experimental Rust implementation
```

LVGL is a good reference for draw task scheduling, invalid areas, fallback, and
backend evaluation.  TouchGFX is a good reference for frame lifecycle,
framebuffer ownership, VSYNC synchronization, DMA2D/NemaGFX integration,
external memory placement, and cache maintenance.  `fgfx` should combine these
lessons into a backend-neutral protocol stack.

## Pipeline

The high-level pipeline is:

```text
UI / scene system
  -> fgfx display list
  -> resource and dependency analysis
  -> capability planner
  -> render graph / render passes
  -> backend command lists
  -> submit and synchronize
```

The display list is the stable protocol between UI code and the renderer.  It
should describe what to draw, not how a specific GPU must draw it.

## 2D And 3D Profiles

`fgfx` supports both 2D and 3D, but it should expose them as profiles instead
of one mandatory universal pipeline.

The baseline profile is `fgfx-2d`:

```text
fills
blits
sprites
glyphs
clips
masks
paths
gradients
layers
2D transforms
composition
```

The optional 3D profile is `fgfx-3d`:

```text
vertex and index buffers
primitive topology
mesh draws
camera and projection state
material or pipeline state
texture sampling
depth and stencil
render targets
3D transforms
post-processing and composition
```

The planner sees both profiles as render operations in the same frame graph.
That allows a game or UI to mix 3D and 2D predictably:

```text
3D scene pass
  -> offscreen or framebuffer target
  -> 2D UI / HUD pass
  -> post-process or composition pass
  -> present
```

This is different from OpenGL.  OpenGL exposes a broad programmable graphics
pipeline directly to applications.  `fgfx` exposes a smaller embedded rendering
protocol, then lets the planner and backend choose the cheapest correct path.
On a Mali-class backend, a 3D pass may map to a real shader pipeline.  On a
DMA2D-class backend, the same backend may simply report that `fgfx-3d` is not
supported while still accelerating 2D composition.

The rule is:

```text
2D support is the minimum practical profile.
3D support is an explicit backend capability.
2D-only targets must remain small and useful.
3D-capable targets must not force OpenGL-sized complexity into fgfx-core.
```

## Flight Game Engine Layer

The optional game engine built on top of `fgfx` is named `Flight`.

The name follows the Feather/Wing language without overloading `wing` itself:

```text
wing    UI/application layer
flight  game engine layer
fgfx    graphics protocol stack
```

`Flight` is not part of `fgfx-core`.  It is a higher-level user of `fgfx`.
This keeps the protocol stack small enough for UI, bare rendering, test
surfaces, boot demos, and non-game applications while still giving games a
proper scene and scheduling layer.

The dependency direction is:

```text
app / game
  -> flight
  -> fgfx-core
  -> fgfx backend
  -> NemaGFX / DMA2D / Dave2D / Vivante / Mali / software
```

`fgfx-core` must not depend on `Flight`.

`Flight` owns game-oriented concepts:

```text
scene graph or ECS
camera and view state
sprite and tilemap systems
animation and timeline state
input routing
game UI integration
visibility and layer culling
render phase construction
asset lifetime and hot reload policy
```

`fgfx` owns rendering protocol concepts:

```text
display lists
surfaces and resources
dirty regions
capability planning
fallback islands
backend command lists
resource ownership and synchronization
diagnostics
```

The boundary between `Flight` and `fgfx` is a display list plus resource
handles.  `Flight` may borrow ideas from Bevy's render architecture: extract a
stable render-world snapshot from the game world, queue visible renderables into
phases, sort or bin them, then hand a compact display list to `fgfx`.

A suitable repository layout is:

```text
stacks/fgfx/
  core/              display list, planner, resources, diagnostics
  backends/          software and hardware backend implementations
  engine/
    flight/          optional game engine layer built on fgfx
  bindings/          Clang/C ABI and Rust-facing bindings
  docs/
```

`Flight` can optimize game rendering before `fgfx` sees the frame:

```text
Game World
  -> extract stable render snapshot
  -> visibility and dirty-region culling
  -> phase queues
  -> sort/bin/batch by game-level state
  -> fgfx display list
  -> fgfx planner and backend command lists
```

This split is important.  `Flight` decides what is visible and what gameplay
state should be rendered.  `fgfx` decides the cheapest correct way to render the
submitted operations on the available backend.

## Frame Lifecycle

The renderer must model the lifetime of a frame explicitly.  A backend should
not need to guess when it is safe to touch the framebuffer or submit queued
work.

The default frame lifecycle is:

```text
wait_for_frame_token
begin_frame
collect_dirty_regions
build_display_list
plan_frame
prepare_resources
encode_passes
submit_backend_work
flush_or_present
front_porch_or_scanout_sync
end_frame
```

Targets may implement this with VSYNC, front porch interrupts, explicit fences,
or a polling display flush callback.  The lifecycle is intentionally separate
from the drawing API so the same display list can run on:

```text
single framebuffer
double framebuffer
triple framebuffer
partial framebuffer
tile framebuffer
direct-to-GRAM display
headless test surface
```

## Dirty Regions And Tiles

Dirty region handling should happen before backend planning.  The planner
should never assume full-screen redraw unless the policy asks for it.

The dirty region stage should:

- clip invalid areas to the display bounds;
- merge regions when the merged area is cheaper than separate draws;
- split large regions into tiles when memory is limited;
- fall back to full-screen redraw when region count becomes too high;
- preserve region order only when dependencies require it.

A simple first policy is:

```text
if merged_area_cost < separate_area_cost:
  merge
else:
  keep separate

if temporary_memory_needed > budget:
  split into tiles

if dirty_region_count > max_dirty_regions:
  redraw full frame
```

This mirrors the useful parts of LVGL's invalid-area model while leaving room
for a stronger cost model.

Planner v1 implements the first conservative form of this stage in both
Clang/C and Rust:

```text
display list
  -> dirty region collection
  -> clip to target bounds
  -> merge touching/overlapping regions
  -> split dirty regions against a tile grid
```

The Clang/C API uses caller-owned region and tile buffers so embedded targets
can control memory use.  Rust exposes equivalent `Region`, `TilePolicy`, and
`FramePlan` types.  If region or tile storage overflows, v1 preserves
correctness by falling back to a single union rectangle and marking overflow.
2D operations use operation bounds; 3D draws conservatively dirty the full
target until raster bounds are implemented.

## Resource State And Barriers

Resource ownership is tracked separately from pixel rendering.  A surface can
be owned or observed by CPU, GPU, or display paths, and it can carry CPU/GPU
dirty bits that describe which side has the newest writes.

Planner v1 implements a declarative barrier model in both Clang/C and Rust:

```text
surface state
  -> desired access
  -> barrier plan
  -> updated ownership state
```

The barrier op vocabulary is deliberately small:

```text
WaitGpu
FlushCpu
InvalidateCpu
DisplaySync
OwnershipTransfer
```

Examples:

```text
CPU write -> GPU read      FlushCpu + OwnershipTransfer
GPU write -> CPU read      WaitGpu + InvalidateCpu + OwnershipTransfer
CPU write -> display read  FlushCpu + DisplaySync + OwnershipTransfer
GPU write -> display read  WaitGpu + DisplaySync + OwnershipTransfer
```

The Clang/C API uses caller-owned barrier op storage through
`fgfx_barrier_plan_t`.  If the storage is too small, the plan marks overflow so
the caller can fall back to a conservative platform-level sync.  Rust exposes
equivalent `SurfaceState`, `BarrierPlan`, and `BarrierOp` types without adding
external dependencies.

This is not yet a hardware cache API.  No platform flush, invalidate, fence, or
VSYNC operation is executed by v1.  The current goal is to make resource
lifetime explicit enough that future DMA2D, NemaGFX, Dave2D, Vivante, and Mali
backends can ask for synchronization without inventing their own state model.
The soft renderer is a CPU backend, so it prepares render targets for CPU write and
commits CPU dirty state after rendering.  Vector dump and SDL viewer readout
paths prepare surfaces for CPU read before consuming pixels.  These transitions
must not change golden pixels.

## Capability Model

Every backend must expose a capability table.  The table is not just a list of
features; it is a contract used by the planner.

Examples of required capability groups:

```text
surface formats
texture formats
render target formats
blend modes
alpha modes
clip and scissor modes
transform modes
filter modes
mask modes
path/vector support
gradient support
vertex and index buffer support
primitive topology support
depth and stencil support
shader or fixed-function pipeline support
2D and 3D render pass support
command list / chaining support
memory alignment and stride constraints
maximum texture and render target dimensions
cache, sync, and coherency requirements
```

Backends must not overreport capabilities.  If a backend supports sampling a
format but not rendering into it, those are separate capabilities.

2D and 3D capabilities must also be reported separately.  A backend may support
fast 2D composition without any mesh pipeline, or support 3D rendering while
still delegating some 2D UI effects to a smaller blitter or software fallback.

## Cost Model

Capability answers must be paired with cost estimates.  A backend can support
an operation and still be the wrong choice for a small or bandwidth-sensitive
frame.

Each backend should be able to estimate:

```text
cpu_cycles
gpu_cycles
bus_bytes_read
bus_bytes_written
submit_count
barrier_count
temporary_bytes
command_bytes
cache_flush_bytes
cache_invalidate_bytes
quality_loss
```

The first implementation can use rough integer scores.  The important part is
that the planner has enough information to compare paths such as:

```text
native GPU draw
two GPU operations
software mask plus GPU composite
CPU direct draw
full tile fallback
```

## Policy Profiles

Lightweight and complete are not enemies, but they require explicit policy.
`fgfx` should not have one global optimization rule.  Instead, applications
select a policy profile.

Suggested profiles:

```text
tiny_memory
  minimize temporary buffers, prefer tiles, accept more submits

balanced
  default MCU profile, minimize submits and barriers under a memory budget

throughput
  prefer larger hardware islands and bigger command buffers

low_latency
  avoid long CPU fallback and large pre-render surfaces

quality_first
  preserve all visual effects, allow expensive fallback

power_save
  avoid waking large GPU blocks for tiny operations
```

All profiles must preserve correctness.  They only change the cheapest correct
path.

## Planning Outcomes

For each drawing operation, the planner can choose one of these outcomes:

```text
NativeHardware
DecomposedHardware
ConvertThenHardware
PrerenderSoftwareThenComposite
SoftwareTile
SoftwareOp
Unsupported
```

The default preference order is:

1. Native hardware operation.
2. Decompose into several hardware operations.
3. Convert resources or formats, then use hardware.
4. Software-render a small surface, mask, glyph, or tile, then composite with
   hardware.
5. Software-render the operation directly into the target.
6. Return `Unsupported` only when correctness cannot be preserved.

Render Island Planner v1 implements the first concrete use of these outcomes.
It scans the display list in order and groups adjacent operations with the same
execution outcome into render passes:

```text
NativeHardware     -> native pass, planned as GPU_WRITE
SoftwareOp         -> software pass, planned as CPU_WRITE
SoftwareFallback   -> ordered direct software pass, planned as CPU_WRITE
Unsupported        -> unsupported pass, no backend submit
```

This v1 pass plan is intentionally conservative.  It does not reorder
operations, does not create temporary fallback surfaces, and does not submit
hardware commands.  It only records pass bounds, op ranges, pass-local rough
cost, barrier ranges, and fallback classification so later hardware backends
can consume a stable planning shape.

## Hardware Islands

Real frames often contain interleaved support:

```text
H1 -> H2 -> S1 -> H3 -> H4
```

`H` means hardware-supported and `S` means unsupported by the current hardware
backend.  A naive renderer would submit `H1,H2`, wait, run `S1` on the CPU,
then submit `H3,H4`.  That causes unnecessary GPU breaks.

The planner should instead ask whether `S1` can be prepared independently:

```text
software prerender S1 into a temporary surface or mask
GPU command list: H1 -> H2 -> composite(S1) -> H3 -> H4
```

This keeps the main hardware island intact when the unsupported operation does
not need to read the current framebuffer.

Backend-Aware Command Chain Plan v1 adds the current standalone preview layer
for these islands. It reads already prepared frame-plan passes, preserves pass
and dependency order, merges only adjacent work with compatible outcome,
fallback class, barriers, and encodable state gaps, and records why each chain
breaks. The preview is exposed through public C/Rust analysis types and
generated diagnostics only; no renderer, planner execution path, Trace runtime
event, vector, golden, backend cap, submit path, or hardware target behavior
uses it yet.

Command Island Stitch Preview v1 then asks whether adjacent native chains can
remain one hardware island through an independent fallback bridge. It accepts
only already-planned virtual fallback surfaces and synthetic composites as
bridge evidence, reports the island and break reason, and still leaves actual
execution order unchanged.

If an unsupported operation depends on already-rendered framebuffer contents,
for example backdrop blur or read-modify-write filtering, the planner must
insert a barrier:

```text
GPU pass A -> barrier -> software/filter pass -> GPU pass B
```

That path is valid but expensive.  UI systems should mark these effects as
costly so they can be avoided or cached on constrained devices.

## Fallback Islands

Unsupported operations should be treated as islands, not as a signal to abandon
the whole frame.

The planner should classify fallback into:

```text
independent_fallback
  Can be rendered before the main hardware pass into a mask or surface.

dependent_fallback
  Needs pixels already produced by previous operations.

readback_fallback
  Requires reading the current render target into CPU-visible memory.

uncacheable_fallback
  Changes every frame or depends on live framebuffer contents.

cacheable_fallback
  Static or mostly static.  Can be reused across frames.
```

Fallback Classification Planner v1 adds the first lightweight version of this
classification to render passes:

```text
IndependentPrerender
  Bounded 2D software fallback that can later be rendered into a temporary
  surface and composited by a backend with basic 2D composite capability.

OrderedDirectSoftware
  Fallback that must currently remain in display-list order and render directly
  through the software path.

ReadbackRequired
  Reserved for future effects that need already-rendered framebuffer contents.
```

The v1 classifier is declarative only.  It records the fallback class and
temporary byte estimate, but it does not allocate a temporary surface, insert a
synthetic composite command, or reorder passes.  Bounded 2D operations such as
gradients, masks, and paths can become `IndependentPrerender` when the backend
has basic 2D composite capability.  3D fallback remains
`OrderedDirectSoftware` until offscreen, depth, and stencil semantics are
planned explicitly.

Virtual Fallback Surface Planner v1 turns those independent fallback hints into
a more concrete, still declarative plan:

```text
IndependentPrerender pass
  -> virtual fallback surface
  -> synthetic composite descriptor
```

The virtual surface records an id, bounds, target-format storage, tightly
packed stride, estimated bytes, producer pass index, and the native pass where
the result could be composited.  The synthetic composite records the virtual
surface id, target bounds, blend mode, insertion point, and eligible backend
kind.  No memory is allocated, no fallback pixels are rendered, and no display
list command is inserted in v1.  If the caller-provided C plan storage or the
Rust planner limits are too small, the pass downgrades back to
`OrderedDirectSoftware` and the overflow is visible in frame-plan stats.

Software Oracle / Fallback Intervention v1 fixes the current implementation
contract for that path.  The ordinary render, vector dump, SDL viewer, and
golden verification paths still execute the complete software oracle.  The
opt-in planned path may independently prerender only bounded 2D fallback whose
state is safe and whose target format, source texture format, blend/filter
mode, scratch/workspace, composite ability, and cache key are all supported by
the selected backend contract.  Path, mask, and affine fallback use that path
only when those conditions are true.  3D fallback, layer fallback, readback
risk, unsafe or stateful paths, and workspace shortage stay
`OrderedDirectSoftware`.  A pass that cannot be rendered correctly through the
software fallback model must report `Unsupported`; it must not silently appear
successful.

The ideal path is an independent, cacheable fallback:

```text
prepare software result once
composite result inside a larger hardware island
```

The most expensive path is readback fallback:

```text
submit GPU work
wait
flush/invalidate cache
read framebuffer
software render
restore hardware path
```

Readback fallback should be visible in profiling output so UI authors can
remove or redesign those effects.

## Render Graph

The planner should treat a frame as a dependency graph rather than a flat list.

Each node records:

```text
operation kind
input resources
output target
clip bounds
blend mode
transform
ordering requirements
framebuffer read dependency
cacheability
estimated cost
```

The graph allows the planner to:

- merge adjacent compatible hardware operations;
- merge adjacent software fallback operations;
- pre-render static masks, shadows, glyphs, and paths;
- cache stable layers;
- avoid unnecessary target switches;
- avoid framebuffer readback unless the effect requires it.

## Resource Ownership And Synchronization

`fgfx` must track who owns each buffer.  Cache maintenance and barriers should
be derived from ownership transitions, not scattered through backend code.

Suggested resource states:

```text
CPU_READ
CPU_WRITE
GPU_READ
GPU_WRITE
DISPLAY_READ
CLEAN
DIRTY_CPU
DIRTY_GPU
```

Common transitions:

```text
CPU_WRITE -> GPU_READ
  flush CPU cache for the written range

GPU_WRITE -> CPU_READ
  wait fence, invalidate CPU cache for the written range

GPU_WRITE -> DISPLAY_READ
  wait or signal display fence, flush if scanout requires it

DISPLAY_READ -> GPU_WRITE
  wait for safe scanline, front porch, or next framebuffer
```

This is one of the most important lessons from TouchGFX-style systems: the
rendering API and the display scanout API are separate but must share ownership
rules.

## Framebuffer Strategies

Framebuffers are resources chosen by policy and target constraints.

Supported strategies should include:

```text
single_full
  Smallest memory footprint.  Requires scanout-safe scheduling.

double_full
  Simple and fast.  Requires two full framebuffers.

triple_full
  Better producer/display decoupling.  Higher memory cost.

partial_blocks
  Uses a small buffer and updates visible blocks.

tile_scratch
  Renders dirty regions through tiles into the final target.

direct_target
  Renders directly into display memory or a memory-mapped LCD target.
```

The strategy should be selected by display size, framebuffer format, available
RAM, scanout restrictions, and backend capabilities.

## Local Fallback

Software fallback must be local whenever possible.

Preferred fallback examples:

```text
complex path -> alpha mask tile -> hardware blend
unsupported gradient -> temporary color surface -> hardware composite
glyph run -> glyph atlas -> hardware blit
unsupported image format -> converted scratch image -> hardware blit
small unsupported widget -> bounded temporary surface -> hardware composite
```

Whole-frame software rendering is the last resort.  It is still required for
simulation, validation, very small targets, and emergency fallback, but it
should not be the normal response to a single unsupported operation.

## Caches

`fgfx` should include small, explicit caches.  They should be optional and
budgeted, not hidden global memory users.

Useful cache types:

```text
glyph_bitmap_cache
glyph_atlas_cache
decoded_image_cache
converted_image_cache
mask_cache
fallback_surface_cache
command_template_cache
pipeline_state_cache
```

Cache entries must record:

```text
format
dimensions
stride
memory class
owner state
last used frame
generation id
quality settings
```

The planner should be able to ask whether a cache hit avoids a barrier,
readback, software pass, or format conversion.  That lets cache policy become
part of frame planning instead of an isolated asset system.

## Software Backend

The software backend is a first-class backend, not an afterthought.

It should provide complete reference semantics for:

```text
solid fill
rectangles
lines
image blit
nearest and bilinear sampling
alpha blend
clip
basic transforms
masks
glyphs
paths
gradients
```

The first software backend can be conservative and tile-based.  It should be
written so hardware backends can call it to prepare temporary surfaces, masks,
or converted resources.

## Implementation Status

Baseline label: `v0`

The first implementation milestone is the software reference backend,
implemented in both Clang/C and Rust. Rust keeps it under
`fgfx-backends::soft`; Clang/C keeps it under `src/backends/soft`.

The v0 source layout is:

```text
clang/
  include/fgfx/             public Clang/C ABI
  src/core/                 display list, context, planner, resources, encoder walker
    fgfx_display_list.c     display-list lifecycle and command storage
    fgfx_display_list_state.c  state stack, clipping, opacity, transforms
    fgfx_display_list_2d.c  2D display-list commands
    fgfx_display_list_3d.c  3D display-list commands
    fgfx_transform.c        transform helpers
    fgfx_planner.c          high-level planner orchestration
    planner/                staged planner policy/report C modules
      fgfx_planner_chain_internal.h  private chain/island-stage contracts
      fgfx_planner_command_islands.c command islands and bridge decisions
      fgfx_planner_chain_resources.c command-chain resource/state pressure
      fgfx_planner_chain_readiness.c command-chain readiness diagnostics
      fgfx_planner_resource_internal.h  private resource-stage contracts
      fgfx_planner_resource_records.c  resource requirement records
      fgfx_planner_resource_inputs.c   resource requirement command inputs
      fgfx_planner_resource_requirements.c  resource requirement plan construction
      fgfx_planner_resource_contracts.c     island resource contracts
      fgfx_planner_cost_policy.c    cost policy decisions
      fgfx_planner_dry_run_encode.c dry-run encode reports
      fgfx_planner_policy_internal.h  private policy-stage contracts
      fgfx_planner_abstract_internal.h  private abstract command-list contracts
      fgfx_planner_abstract_packets.c   abstract command-list packet records
      fgfx_planner_abstract_blockers.c  abstract command-list blocker mapping
      fgfx_planner_abstract_commands.c  abstract command-list manifest construction
      fgfx_planner_command_splits.c     command-list capacity splits
      fgfx_planner_encode_adapter.c     abstract encode-adapter reports
      fgfx_planner_fallback_placement_internal.h  private fallback placement contracts
      fgfx_planner_fallback_placement_bridge.c  fallback bridge lookup
      fgfx_planner_fallback_placement_records.c fallback placement blockers/summaries
      fgfx_planner_fallback_placement.c  fallback placement plan construction
      fgfx_planner_fallback_workspace.c  fallback workspace-budget accounting
      fgfx_planner_capability.c     capability-rule reports
      fgfx_planner_capability_support.c  capability support dispatch/shared predicates
      fgfx_planner_capability_2d.c       2D command capability support
      fgfx_planner_capability_3d.c       3D capability dispatch
      fgfx_planner_capability_3d_state.c 3D render-state capability support
      fgfx_planner_capability_3d_basic.c basic 3D draw capability support
      fgfx_planner_capability_3d_material.c  material 3D draw capability support
      fgfx_planner_capability_3d_vertex.c  vertex-array 3D draw capability support
      fgfx_planner_capability_blockers.c  shared capability blocker helpers
      fgfx_planner_capability_blockers_2d.c  2D capability blocker attribution
      fgfx_planner_capability_blockers_3d.c  3D capability blocker dispatch
      fgfx_planner_capability_blockers_3d_state.c  3D state blocker attribution
      fgfx_planner_capability_blockers_3d_basic.c  basic 3D draw blockers
      fgfx_planner_capability_blockers_3d_material.c  material 3D draw blockers
      fgfx_planner_capability_blockers_3d_vertex.c  vertex-array 3D draw blockers
      fgfx_planner_chains.c         render-pass to command-chain grouping
      fgfx_planner_pass_capability.c  capability blocker attribution
      fgfx_planner_pass_classify.c  pass outcome/access/fallback classification
      fgfx_planner_pass_cost.c      pass cost estimates
      fgfx_planner_pass_storage.c   pass/fallback plan storage helpers
      fgfx_planner_pass_records.c   pass record assembly and overflow plan
      fgfx_planner_pass_build.c     render-pass construction
      fgfx_planner_pass_fallback_cache.c  virtual fallback cache planning
    fgfx_geometry.c         rect, region, tile, and geometry helpers
    fgfx_planner_dirty.c    dirty analysis
    fgfx_planner_pass_internal.h  private render-pass planner contracts
    fgfx_context.c          context init, default render, workspace entry points
    fgfx_frame_graph.c      ordered frame-graph execution
    fgfx_fallback_cache.c   planned fallback cache
    fgfx_planned_executor.c planned executor
    fgfx_resource.c         resource registry entry points
    fgfx_resource_cache.c   resource cache
    fgfx_text.c             glyph/text expansion helpers
    fgfx_surface_state.c    surface ownership and barrier helpers
    fgfx_*_internal.h       private core implementation contracts
  src/backends/soft/        Clang/C software correctness backend
    fgfx_soft.c             backend entry, caps, estimates, render dispatch
    fgfx_soft/common.c      shared pixel, state, layer, and clip helpers
    fgfx_soft/ops2d.c       2D raster, path, stroke, blit, and mask helpers
    fgfx_soft/ops3d.c       3D clip, raster, depth/stencil, and material helpers
    fgfx_soft_internal.h    private soft-backend implementation contract
  src/backends/blitter2d/   generic DMA2D-like 2D blitter encoder
  src/backends/nemap/        NemaGFX-like command-list encoder
  src/diagnostics/trace/    trace event recorder for planner/encoder diagnostics
  tests/                    Clang/C smoke, planner, encoder, and vector tests
rust/
  crates/fgfx-core/         Rust core model, planner, resources, typed errors,
                            and encoder contract
    display_plan.rs         public display-list/frame-plan API and module exports
    display_plan/           staged planner policy/report Rust modules
      command_traits.rs     command classification helpers
      state.rs              planner state replay
      bounds.rs             dirty bounds and viewport clipping
      capability_support.rs shared capability support dispatch
      capability_support_2d.rs 2D command capability support
      capability_support_3d.rs 3D capability dispatch
      capability_support_3d_state.rs 3D render-state capability support
      capability_support_3d_basic.rs basic 3D draw capability support
      capability_support_3d_material.rs material 3D draw capability support
      capability_support_3d_vertex.rs vertex-array 3D draw capability support
      capability_blockers.rs shared blocker helpers and state command rules
      capability_blockers_2d.rs 2D capability blocker attribution
      capability_blockers_3d.rs 3D capability blocker dispatch
      capability_blockers_3d_state.rs 3D state blocker attribution
      capability_blockers_3d_resource.rs mesh/index and vertex-array helpers
      capability_blockers_3d_basic.rs basic 3D draw blockers
      capability_blockers_3d_material.rs material 3D draw blockers
      capability_blockers_3d_vertex.rs vertex-array 3D draw blockers
      fallback_placement_bridge.rs fallback bridge lookup
      fallback_placement_records.rs fallback placement blockers/summaries
      fallback_placement.rs fallback placement plan construction
      fallback_workspace.rs fallback workspace-budget accounting
      resource_records.rs resource requirement records
      resource_inputs.rs  resource requirement command inputs
      resource_requirements.rs resource requirement plan construction
      resource_contracts.rs island resource contracts
      cost_policy.rs      cost policy decisions
      dry_run_encode.rs   dry-run encode reports
      abstract_packets.rs abstract command-list packet records
      abstract_blockers.rs  abstract command-list blocker mapping
      abstract_commands.rs  abstract command-list manifest construction
      pass_classify.rs    pass outcome/access/fallback classification
      pass_cost.rs        pass cost estimates and accumulation
      pass_records.rs     pass record assembly and overflow plan
      passes.rs           render-pass construction loop and chain prep
      chains.rs           planner pipeline facade and chain queries
      chain_islands.rs    command islands and bridge decisions
      chain_resources.rs  command-chain resource/state pressure
      chain_readiness.rs  command-chain readiness diagnostics
      encode.rs           PlanEncoder callback contract and walker
      encode_commands.rs  command identity and blend helpers
      encode_cache.rs     fallback cache-key helpers
      encode_fallbacks.rs virtual fallback surface construction
      encode_tiles.rs     region area and tile splitting helpers
  crates/fgfx-backends/     Rust soft, DMA2D-like blitter, nemap encoders
    soft/mod.rs             facade and public re-exports
    soft/common.rs          shared pixel, state, layer, and clip helpers
    soft/ops2d.rs           2D raster, path, stroke, blit, and mask helpers
    soft/ops3d.rs           3D clip, raster, depth/stencil, and material helpers
    soft/render.rs          backend impl, dispatch, planned-render execution
    soft/fallback.rs        planned fallback cache and executor stats
    soft/frame_graph.rs     ordered frame-graph execution and diagnostics
  crates/fgfx-diagnostics/  Rust Trace diagnostics backend
  crates/fgfx-ffi/          reserved Rust/Clang ABI bridge
  tools/                    Rust host tools
tests/vectors/              shared vector schema
tools/                      host-side test helpers, drift gates, layout gates
```

The v0 software backend is intentionally a correctness oracle before it is a
fast renderer.  It covers:

```text
fgfx-2d:
  clear, fill/stroke rect, line, gradient rect, blit, mask blend,
  RGBA8888/ARGB8888/RGB565/A8, nearest/bilinear sampling, src-over blending

fgfx-3d:
  vertex/index input, points/lines/triangles/triangle strips, MVP transform,
  perspective divide, culling, depth test/write, stencil compare/update,
  color write masks, texture sampling, fixed material color/texture modulation
```

The 3D state is intentionally small and fixed-function in v0.  It includes
cull mode, depth compare/write, blend mode, color-write mask, and stencil
state.  The software raster order is:

```text
scissor / coverage
  -> stencil test
  -> depth test
  -> shade and blend
  -> color mask write
  -> depth/stencil update
```

This gives hardware backends an exact correctness target without importing an
OpenGL/Vulkan-sized programmable pipeline.

## Shared Vector Tests

`tests/vectors/**/*.json` is the only hand-written source for cross-language
correctness vectors.  The JSON schema remains deliberately small: target
surface, commands or explicit passes, and checks. Multi-pass vectors can name
offscreen render targets and sample them only from later completed passes.

The generated files are build artifacts:

```text
tools/fgfx_vector_codegen.py
  -> build/clang/generated/fgfx_vector_tests.inc
  -> build/clang/generated/fgfx_vector_scenes.inc
  -> Rust OUT_DIR/fgfx_vector_tests.rs
  -> Rust OUT_DIR/fgfx_vector_scenes.rs
```

The Clang/C smoke target includes the generated `.inc` file.  The Rust
`fgfx-backends` crate runs the same codegen from `build.rs` for the soft
backend and includes the generated test module at compile time.

`docs/FGFX_VECTOR_CATALOG.md` is generated from the same vector tree plus the
committed golden manifest. It provides a per-scene audit table with the scene
name, vector path, target, covered operation/data categories, check kinds, and
golden PPM. The `fgfx_vector_catalog` CTest runs the generator in `--check`
mode so the catalog cannot silently drift from the vector corpus.

Current vectors cover:

```text
2d vectors:
  clear, fill, stroke rect, line, gradient, mask blend, glyph-like masks,
  blit, affine blit, state reset/concat, clip, transform, opacity, path fill,
  path stroke, ARGB/RGBA/RGB565/A8 resources, alpha and clipping edges

3d vectors:
  point/line/triangle/triangle-strip rasterization, indexed draws, culling,
  texture sampling, RGB565 alpha, clip/scissor, depth compare paths, stencil
  update paths, color-write masks, mesh resources, texture/material resources,
  render-target texture feedback, and primitive edge cases
```

Generated files are not committed.  Adding a new correctness case should mean
adding or editing a JSON vector first, then letting both implementations prove
they agree with it.

## Golden Images And Hashes

Golden correctness is committed under `tests/golden/`:

```text
<scene-name>.ppm   visual PPM/P6 RGB reference
manifest.json      scene metadata, PPM SHA256, raw RGBA8888 SHA256
```

The PPM files are useful for visual review.  The raw RGBA8888 hash in the
manifest covers the full framebuffer, including alpha, and is the strict
machine-checkable baseline.

The golden workflow is:

```text
fgfx_vector_dump       Clang/C no-SDL renderer
fgfx-vector-dump       Rust no-SDL renderer
tools/fgfx_golden.py   update/check coordinator
```

`update` renders every scene with both implementations and only writes golden
files if the C and Rust PPM bytes and raw RGBA8888 bytes are identical.
`check-c` and `check-rust` compare a single implementation against the
committed manifest and PPMs. `check-all` runs both sides, writes
`manifest.actual.json` for Clang/C and Rust, and writes
`build/golden-check/manifest.compare.json` to prove both actual manifests and
the committed manifest match. No tolerance is used. Check runs keep the latest
generated PPM/RGBA artifacts in `build/golden-check/clang` and
`build/golden-check/rust` by default, so rendered verification output remains
available for inspection after each run. `check-all --diag` additionally emits
generated `*.diag.json` trace/plan/cost artifacts beside those outputs and
writes `build/golden-check/diagnostics.compare.json` after normalized C/Rust
comparison. These diagnostics are review artifacts, not committed golden
baselines.

## Host Simulation

PC-side simulation is split into layers:

```text
soft reference backend
  -> RGBA8888 memory surface
  -> optional SDL presenter
  -> PC window
```

SDL is only a presenter.  It creates a window, uploads the framebuffer, handles
basic keyboard input, and presents pixels.  It is not an `fgfx` backend, it does
not define rendering semantics, and it is not part of embedded targets.

The first SDL host viewer is a JSON vector viewer.  It reuses generated scene
catalogs from `tools/fgfx_vector_codegen.py` so Clang/C and Rust can show the
same scenes without adding runtime JSON parsers.

Viewer v1 supports:

```text
--list
--scene <name>
--scale <n>
--dump <file.ppm>
--dump-dir <dir>
```

The dump path writes PPM/P6 RGB files and does not open a window.  The
interactive SDL window supports Left/Right scene switching, `D` to dump the
current scene into `build/dumps/`, `R` to rerender, and Esc to quit.

Future hardware simulators should sit beside the SDL presenter, not inside it:

```text
fgfx display list
  -> hardware backend command encoder
  -> backend emulator: registers / command list / queue / IRQ model
  -> RGBA8888 memory surface
  -> SDL presenter
```

That keeps three responsibilities separate:

```text
soft backend:
  correctness oracle

backend emulator:
  hardware-flow validation on PC

SDL presenter:
  visual output only
```

The register-level emulator is a planned but deliberately later layer. Known
hardware families such as NemaGFX/NemaP, DMA2D-like blitters, Dave2D, Vivante,
and Mali can eventually get PC-side emulators that model their register blocks,
command lists or queues, memory windows, IRQ/fence behavior, and cache/ordering
constraints. Those emulators should let the same code that writes hardware
registers or command buffers run against a deterministic simulated device, then
compare the resulting framebuffer against the soft backend.

That is not the current priority. The near-term priority is to make the FGFX
protocol stack itself complete and excellent:

- keep the soft backend as the full-featured correctness oracle for all defined
  FGFX 2D/3D profiles;
- expand shared vectors and golden baselines until every public operation and
  render state has deterministic C/Rust coverage;
- continue strengthening planner, resource lifetime, fallback, cache, and
  executor semantics independently of any one GPU IP;
- keep hardware-shaped encoders as validation scaffolding, not as the center of
  the design.

In other words: hardware register emulation is a real requirement, but it
should consume a mature FGFX protocol and software oracle rather than drive the
protocol too early.

## Implementation Progress

Current completed pieces:

```text
fgfx-core:
  display list, surface model, fine-grained 2D caps, 2D/3D state model
  Clip/Transform State Stack v1 for clip/scissor, affine transform, opacity,
  and bounded push/pop replay
  Layer/Offscreen Group Composition v1 for bounded offscreen groups,
  group opacity/blend, and explicit caller-owned workspace
  Layer Planned Executor + Planner Tightening v1 for layer-aware dirty bounds
  and planned executor workspace binding
  2D Shape/Stroke Oracle Completeness v1 for rounded rect and ellipse/circle
  fill/stroke display-list operations and capability bits
  Stroke Style Oracle Completeness v1 for styled line/path/rect/rounded
  rect/ellipse strokes, cap/join/dash state, and independent corner radii
  Path/State Oracle Tightening v1 planner bounds and fallback classification
  for stateful path work
  3D Oracle Coverage + Raster Determinism v1 for fixed-function primitive
  raster, scissor, color-mask, culling, texture, and depth/stencil coverage
  3D Viewport/Sampler/Clip Oracle v1 for viewport, depth range, sampler
  wrap/filter, depth clipping, MVP matrices, and viewport/clip intersection
  3D Homogeneous Near-Plane Clipping v1 for conservative `clip_w >= 1.0e-6`
  clipping of points, lines, triangles, and triangle strips in the software
  oracle
  3D Full Homogeneous Frustum Clipping v1 for canonical `-w <= x/y/z <= w`
  clipping before perspective divide
  Depth Clip Policy v1 for explicit canonical/clamp/disabled z clipping modes
  3D Mesh/Geometry Resource Model v1 for CPU-visible vertex/index/mesh
  resources, resource IDs/generations, and `DrawMesh` display-list commands
  3D Texture/Material Resource Model v1 for reusable texture wrappers,
  fixed-function material resources, and material draw commands
  Offscreen Render Target + Texture Feedback v1 for render-target resource
  identity, generation tracking, and texture feedback from completed passes
  Material/Light v2 for vertex normals, unlit/Lambert material shading, and
  fixed-function ambient, directional, and point light state
  3D Camera/Transform State v1 for explicit model/view/projection transform
  draw paths, camera-style matrices, and normal-matrix handling
  3D Vertex Layout / Attribute Stream Model v1 for descriptive vertex arrays,
  caller-owned C streams, owned Rust streams, and Float2/3/4 plus U8x4Unorm
  attribute decoding
  Ordered Frame Graph / Multi-Pass API v1 for caller-ordered render passes,
  pass callbacks, workspace validation, and same-pass feedback rejection
  Frame Graph Vector/Gate Integration v1 for generated multi-pass vectors and
  golden checks that exercise the public frame graph render entry
  Frame Graph Planner + Diagnostics v1 for graph-level per-pass planning,
  aggregate cost/outcome stats, and Trace diagnostics without scheduling
  Frame Graph Resource Hazard Validation v1 for ordered graph resource
  access records, strict same-pass/future/stale feedback rejection, and Trace
  resource access/hazard diagnostics
  Frame Graph Resource Transition + Barrier Plan v1 for graph-level
  declarative cross-pass resource transitions and barrier diagnostics
  Frame Graph Dependency Plan v1 for standalone producer/consumer dependency
  edges without changing execution order
  Frame Graph Schedule Preview v1 for standalone stable topological pass-order
  previews layered on dependency edges without changing execution order
  BlitAffine v2 core operation and capability bit for transformed texture blits
  stateful backend ABI for Clang/C and stateful Rust Backend trait usage
  dirty region collection, caller-owned C regions, Rust frame plans, tile splits
  declarative surface ownership state and barrier planning
  Frame Planner v1 aggregation of dirty regions, tiles, barriers, caps, stats
  Capability/Cost Planner v1 outcome counts and deterministic rough costs
  Render Island Planner v1 ordered pass grouping for native/software/fallback
  Fallback Classification Planner v1 independent-vs-ordered fallback hints
  Virtual Fallback Surface Planner v1 declarative fallback surface/composite
  plans
  BlitAffine Planned Fallback + Cache Safety v1 for transformed source blits

soft backend:
  Clang/C and Rust software reference renderers
  shared 2D state replay for clip, transform, opacity, and 3D scissor writes
  nested layer replay with target-format temporary surfaces and explicit
  workspace for Clang/C plus bounded Rust workspace accounting
  planned layer execution through caller-provided layer workspace
  deterministic rounded rect and ellipse/circle fill/stroke under clip,
  transform, opacity, blend, and layer workspace
  deterministic styled strokes for lines, paths, rects, rounded rects, and
  ellipses with butt/square/round caps, miter/bevel/round joins, dash
  patterns, miter limits, and independent corner radii
  state-aware path fill/stroke oracle with non-invertible transform no-op
  deterministic 3D points, lines, triangles, triangle strips, indexed draws,
  RGB565 texture sampling, and color-write-mask behavior in Clang/C and Rust
  fixed-function 3D viewport/depth-range mapping, sampler clamp/repeat
  behavior, non-identity MVP transform support, and depth-clip rejection
  homogeneous near-plane and canonical fixed-frustum clipping before
  perspective divide, plus explicit clamp/disabled depth clip policy modes
  DrawMesh expansion through the same fixed-function path as DrawVertices,
  including non-indexed, u16 indexed, and u32 indexed mesh resources
  material draw expansion through the fixed-function path with vertex-color,
  solid-color, textured, and textured-vertex-color modes
  fixed-function Gouraud Lambert lighting for material draws, with per-vertex
  normal evaluation before clipping and RGB-only light modulation
  vertex-array layout decoding into canonical fixed-function vertices, covering
  position, texcoord0, color0, and normal attributes before the existing 3D
  raster path
  render-target feedback through existing Surface objects, with completed
  offscreen passes sampled by later passes as texture/material input
  CPU-write target prepare/commit integration
  Planned Fallback Execution v1 opt-in temporary fallback executor
  Safe Fallback Execution + Cache Hints v1 for bounded path fallback and
  declarative fallback cacheability
  Fallback Surface Cache v1 opt-in cache for static fallback surfaces
  External Resource Identity + Cache Safety v1 for resource-dependent fallback
  BlitAffine planned fallback execution and external-resource cache safety
  Resource Lifetime Registry v1 for optional ID/generation ownership
  Resource-Specific Cache Policy v1 for opt-in budget and priority eviction
  Resource Cache Users + Glyph Atlas Scaffolding v1 for converted/decoded
  image, mask, and A8 glyph-atlas cache infrastructure
  Text/Image Adapter + Cache User v1 for pre-shaped glyph layout and
  caller-decoder image cache helpers

correctness:
  shared JSON vectors, Clang/C generated tests, Rust generated tests
  committed PPM/hash golden baselines
  Golden Verification Gate v2 check-all command with Clang/C and Rust
  manifest.actual.json artifacts plus manifest.compare.json
  Clip/Transform State Stack v1 vectors for nested clip, transformed blit,
  mask/path opacity, and 3D scissor behavior
  Path/State Oracle Tightening v1 vector and planned-executor tests for
  transformed/clipped/opaque path correctness
  Vector Coverage + Golden Baselines v1 for stroke/line/blit, masks,
  path edge cases, indexed/textured/cull 3D, and depth/stencil edge cases
  3D Oracle Coverage + Raster Determinism v1 vectors for clipped point/line
  primitives, triangle-strip culling, and RGB565 textured alpha blending
  Vector Coverage + Golden Gate v2 vectors for state reset/concat,
  ARGB/alpha blend edges, mask/blit clipping, depth compare matrices, stencil
  operation matrices, and primitive edge cases
  Layer/Offscreen Group Composition v1 vectors for group opacity, nested
  layer composition, and layer interaction with path/3D writes
  Layer Planned Executor + Planner Tightening v1 vectors for empty layers,
  target-clipped layer composites, transform-prefixed layer groups, and nested
  opacity/path/mask groups
  Layer State Prefix Oracle Alignment v1 for `clip_rect`/transform/push-pop
  prefixes on `begin_layer(bounds)` in Clang/C and Rust
  2D Shape/Stroke Oracle Completeness v1 vectors for rounded rects,
  ellipses/circles, and shape rendering through transform plus layer
  Stroke Style Oracle Completeness v1 vectors for cap/join/dash strokes,
  independent rounded corner radii, styled ellipses, and transform/layer
  composition
  3D Viewport/Sampler/Clip Oracle v1 vectors for viewport depth range,
  sampler repeat/clamp, perspective MVP, and viewport/clip intersection;
  3D Homogeneous Near-Plane Clipping v1 vectors for clipped lines, triangles,
  and textured triangles
  3D Full Homogeneous Frustum Clipping v1 vectors for x/y line and triangle
  clipping, z-plane triangle clipping, and textured strip clipping
  Depth Clip Policy v1 vectors for clamp and disabled z clip behavior;
  3D Mesh/Geometry Resource Model v1 vectors for mesh triangle, indexed
  textured mesh, and strip/depth-policy mesh behavior; 3D Texture/Material
  Resource Model v1 vectors for solid, textured, and sampler-override material
  draws; Offscreen Render Target + Texture Feedback v1 vectors for 2D blit
  feedback, layer feedback, and 3D material texture feedback; Material/Light
  v2 vectors for directional light, point attenuation, textured lighting, and
  normal-driven mesh lighting; 3D Camera/Transform State v1 vectors for
  model lighting, camera view/projection, non-uniform normal matrices, and
  transformed textured meshes; 3D Vertex Layout / Attribute Stream Model v1
  vectors for interleaved, separate-stream, and material-transform vertex
  arrays; 2D Golden/Vector Coverage v3 vectors for gradient state, bilinear
  alpha blit, even-odd path edges, and dash-phase strokes; Software Oracle /
  Fallback Intervention v1 vectors for fallback cache timing, mask cache,
  path downgrade, layer workspace, depth/stencil, sampler, vertex-layout, and
  clip/culling edges; Software Oracle Edge Closure v2 vectors for affine
  state/alpha, layer format/blend, styled shape degenerates, vertex-layout
  offset padding, depth/stencil/color-mask interlock, and material light/clip/
  transform edges; Software Oracle Vector Coverage v3 vectors for state
  restore through layer replay, source-boundary format blits, degenerate
  path/stroke layers, point/line stencil reads, u32 indexed cull/transform
  behavior, and perspective textured clip/wrap behavior; Software Backend
  Completeness Closure v1 vectors for layer/state stack interlock and
  point/line depth-stencil writes; Software Oracle Feedback Coverage v1
  vectors for RGB565 render-target blit feedback, A8 render-target mask
  feedback, affine/layer render-target feedback, and 3D depth/stencil texture
  feedback; Shape Fallback Oracle Closure v1 vectors for shape fallback state
  restore and styled shape fallback inside layers; OBJ Vector Adapter Sample
  v1 vector for a converted truncated-icosahedron mesh; check-all validates
  103 scenes; OBJ Vector Adapter Fixture v1 covers source OBJ conversion;
  Software Oracle Vector Coverage v4 adds transform reset, line/stroke,
  mask/gradient stack, vertex-array material, alpha/depth blend, and 3D layer
  material edge vectors; check-all validates 109 scenes; Software Oracle Vector
  Coverage v5 adds empty/negative clip, nested layer alpha precision,
  path/stroke miter transform, vertex-array material defaults, mesh transform/
  cull/depth, and 3D multipass material layer feedback vectors; check-all
  validates 115 scenes; Software Oracle Vector Coverage v6 adds line/stroke
  transform reset, A8 glyph-like mask layer state, shape render-target
  feedback, textured vertex-array material streams, mesh/material stencil-alpha,
  and render-target vertex-array material feedback vectors; check-all validates
  121 scenes; Software Oracle Vector Coverage v7 adds multipass path/stroke
  feedback, A8/RGB565 render-target feedback, indexed vertex-array material
  cull/depth, normal-matrix alpha layer, and stencil texture feedback vectors;
  check-all validates 127 scenes; Matrix-Guided Software Oracle Coverage v1
  adds 2D layer/resource and 3D material/feedback vectors from conformance
  matrix thin spots; check-all validates 133 scenes; Matrix-Guided Software
  Oracle Coverage v2 adds another focused set of 2D state/resource/layer and
  3D resource/material/frame-graph feedback vectors from the same matrix;
  check-all validates 139 scenes; Matrix-Guided Software Oracle Coverage v3
  adds 2D layer/mask/affine and RGB565/A8 state feedback plus 3D
  RGB565-texture vertex-array, alpha/stencil mesh layer, and
  vertex-array-to-mesh feedback vectors; check-all validates 145 scenes;
  Matrix-Guided Software Oracle Coverage v4 adds resource-atlas layer feedback,
  nested-layer mask reset feedback, RGB565 path/shape affine feedback,
  texture-atlas vertex-array depth feedback, textured normal-matrix mesh
  feedback, and stencil/alpha mesh feedback vectors; check-all validates 151
  scenes; Matrix-Guided Software Oracle Coverage v5 adds nested
  layer/resource/state feedback plus 3D vertex-array, normal-matrix, RGB565
  material/depth feedback vectors; check-all validates 157 scenes;
  Matrix-Guided Software Oracle Coverage v6 adds six bounded 2D
  layer/state/resource/frame-graph feedback vectors; check-all validates 163
  scenes; Matrix-Guided Software Oracle Coverage v7 adds six 3D
  resource/material/frame-graph feedback vectors; check-all validates 169
  scenes;
  Fallback Diagnostics
  Ergonomics v1 names trace flag semantics for plan overflow, pass fallback
  class, layer fallback, fallback-surface cache hints, and stable cache keys
  NemaGFX-like Affine Blit v2 vector and golden baseline
  BlitAffine rotate/shear vector and golden baseline

host simulation:
  optional Clang/C SDL vector viewer, optional Rust SDL vector viewer,
  PPM/P6 dump and dump-dir support, CPU-read prepare before pixel export
  Backend Encoder Contract v1 shared plan walker for Trace and blitter encoders
  Trace Emulator Backend v1 in-memory event stream for planned backend work
  DMA2D-like 2D Blitter Encoder v1 in-memory command buffer scaffold
  NemaGFX-like Command List Encoder v1 in-memory command-list scaffold
  NemaGFX-like Affine Blit v2 native command-list encoding
```

Current stage:

```text
v0 correctness, committed golden checks, and host visualization are usable for
small 2D/3D vectors. Planner v1 can analyze dirty regions and tiles without
changing rendered pixels. Resource/barrier v1 can describe CPU/GPU/display
ownership handoff and cache/fence intent without executing platform-specific
cache maintenance. Frame Planner v1 combines those analysis results with
backend capabilities and lightweight stats, but still does not submit hardware
work or change rendering output. Capability/Cost Planner v1 adds deterministic
cost estimates and native/software/fallback outcome counts so planner decisions
are explainable before real hardware backends exist. Render Island Planner v1
turns those outcomes into ordered render passes without reordering operations:
adjacent native operations merge, adjacent software operations merge, and
software fallback remains ordered direct software until a later prerender /
composite-surface stage exists. Fallback Classification Planner v1 marks
bounded 2D fallback as independent prerender candidates when the backend can
composite them, estimates temporary bytes, and keeps 3D or overflow fallback on
the ordered direct software path. Virtual Fallback Surface Planner v1 now
turns independent 2D fallback into virtual surfaces plus synthetic composite
descriptors, while still avoiding real temporary allocation, display-list
mutation, backend submit, or pixel changes. Planned Fallback Execution v1 adds
an opt-in reference executor: native passes are still soft-emulated,
`GradientRect` and `MaskBlend` independent fallback can render into temporary
surfaces and composite back. Safe Fallback Execution + Cache Hints v1 extends
that opt-in path to bounded `FillPath` and `StrokePath` fallback when the
blend mode is `SrcOver` or `Add`; `Replace`, overflow, and unsupported cases
still downgrade to ordered direct software. Path `SrcOver` temporary output is
normalized back to straight-alpha form before compositing so the result remains
pixel-equivalent to the full software oracle. Virtual fallback surfaces now
also expose declarative cache hints: gradients and paths are
`StaticCommand`, while mask fallback is `ExternalResourceDependent`. The cache
key is a deterministic runtime key for the current process, not a persistent
ABI. Fallback Surface Cache v1 uses those static-command hints in the opt-in
planned executor: cache hits composite a cached temporary surface back to the
target, cache misses render and optionally store the temporary surface, and
store failures fall back to normal no-cache execution. External Resource
Identity + Cache Safety v1 adds `resource_id` and `generation` fields to
surfaces. `ExternalResourceDependent` fallback can now use the cache only when
all external inputs have stable resource identities; anonymous external
surfaces still execute normally without lookup/store. Resource Lifetime
Registry v1 adds an optional caller-owned resource registry for persistent
surfaces, images, masks, glyph atlases, and fallback surfaces. It provides
capacity-bounded ID allocation, generation tracking, release, and resource
specific fallback-cache invalidation. The default renderer, vector dump, and
SDL viewer still use the full software oracle path. Resource-Specific Cache
Policy v1 builds on that registry/cache foundation with shared cache classes
for fallback surfaces, decoded images, converted images, masks, and glyph
atlases. Fallback cache policy is opt-in: without a bound policy the cache uses
the previous behavior, while a policy can enforce class budgets, entry budgets,
store bypass, deterministic LRU eviction, and pinned entries that cannot be
automatically evicted. Policy decisions are diagnostics and safety hints for
planned execution; cache misses, store failures, and policy rejects still
degrade to no-cache execution without changing rendered pixels. Vector
Coverage + Golden Baselines v1 expands the shared JSON corpus with
vector-local RGBA/RGB565/A8 resources, stroke rectangles, lines, stroke paths,
nearest/bilinear blits, A8 glyph-like masks, indexed and textured 3D draws,
triangle strips, culling, and additional depth/stencil/color-mask edge cases.
The new vectors intentionally flushed out C/Rust sampling convention gaps; the
software oracle now uses the same pixel-center blit mapping and deterministic
bilinear truncation on both implementations. New PPM and raw RGBA hashes are
committed as strict golden baselines. Stateful Backend ABI + Trace Emulator
Backend v1 establishes the first backend-emulator scaffold. C backends now
receive their `fgfx_backend_t` self pointer and may carry `userdata`; Rust
already had the same shape through `&self`. The new Trace backend is
backend-neutral: it consumes an existing frame plan and emits an in-memory
event stream for caps, plan summary, passes, barriers, encoded operations,
fallback surfaces, synthetic composites, unsupported operations, and overflow.
It does not write target pixels, allocate fallback resources, execute cache
maintenance, or model any specific GPU register map. DMA2D-like 2D Blitter
Encoder + Fine-Grained 2D Caps v1 adds the first hardware-shaped encoder on top
of this planning foundation. Backend caps now distinguish `clear`, `fill_rect`,
`stroke_rect`, `line`, `blit`, scaled blit, nearest sampling, and bilinear
sampling instead of treating the whole 2D profile as a single yes/no switch.
The generic blitter backend reports only clear/fill/basic same-size blit as
native and emits deterministic in-memory commands: `Fill`, `Blit`, `Barrier`,
`SoftwareHandoff`, `Unsupported`, and `Overflow`. It still does not write
pixels, submit hardware, or replace the software oracle. Backend Encoder
Contract v1 now factors the common frame-plan traversal out of both Trace and
Blitter. The shared walker emits callbacks in one deterministic order:
frame begin, caps and summary, pass-local barriers, pass begin, optional op
callbacks, pass end, virtual fallback surfaces, synthetic composites, and
frame end. A pass callback may consume the whole pass so narrow encoders can
emit one software-handoff command, while Trace can continue recording every op.
This keeps existing wrapper APIs source-compatible and gives future
Nema/Dave2D/Vivante/Mali encoders a single traversal contract to adapt.
NemaGFX-like Command List Encoder v1 is the first richer command-list shaped
backend experiment on that shared walker. It reports native support for
clear/fill, stroke rectangles, lines, scaled nearest/bilinear blits,
gradients, and A8 mask blend; path and 3D draws remain software fallback.
The encoder emits deterministic in-memory commands such as `SetTarget`,
`SetClip`, `Fill`, `StrokeRect`, `Line`, `Blit`, `Gradient`, `MaskBlend`,
`Barrier`, `SoftwareHandoff`, `FallbackSurface`, `Composite`, `Unsupported`,
and `Overflow`. It is not a vendor SDK wrapper, does not depend on vendor source,
and does not submit hardware work. NemaGFX-like Affine Blit v2 adds a real
`BlitAffine` operation to the protocol stack. The op carries a 16.16
`dst_to_src` transform that maps target pixel-center coordinates to source
pixel-center coordinates, plus explicit source clipping, filter, blend, and
alpha-mode state. The software oracle implements deterministic nearest and
bilinear affine sampling; DMA2D-like blitter caps intentionally reject it and
fall back to ordered software; the nemap encoder reports native
`blit_affine` capability and emits deterministic `BlitAffine` commands into
its in-memory command list. The JSON vector corpus now includes
`2d-affine-blit`, with strict C/Rust PPM and raw RGBA golden hashes.
BlitAffine Planned Fallback + Cache Safety v1 extends that operation into the
same planner/executor path as other bounded 2D fallback. If a backend lacks
native `blit_affine` but can composite fallback surfaces, `SrcOver` and `Add`
affine blits become `IndependentPrerender` candidates; `Replace`, overflow,
and non-compositing backends stay ordered direct software. Virtual fallback
surfaces for affine blits are marked `ExternalResourceDependent`. Cache
lookup/store is only enabled when the source surface carries stable
`resource_id` and `generation` metadata, and the cache key includes source
identity/generation, source geometry, destination bounds, transform, filter,
blend, and alpha mode. The opt-in planned executor translates target-space
affine transforms into temporary-surface local coordinates, renders the
temporary with `Replace`, then composites with the original blend. Cache misses
and store failures continue down the no-cache planned path; cache hits can
composite the stored temporary even with no scratch buffer. The default
software renderer, vector dump, and SDL viewer still use the full oracle path.
The vector corpus now also includes `2d-affine-blit-rotate`, with committed
strict C/Rust PPM and raw RGBA golden hashes.
Clip/Transform State Stack v1 fills the next protocol-level gap before deeper
hardware adaptation. Display lists now carry state commands for push/pop,
clip rectangles, transform set/concat/reset, and opacity. State commands do
not draw pixels and do not count as native/software drawing operations, but
they do split render islands because subsequent operations can require
different backend state. The initial state is target-sized clip, identity
transform, and full opacity. `Clear` keeps render-target clear semantics and
ignores state; clip acts as a target-space scissor for 2D and 3D pixel writes;
2D transforms and opacity affect subsequent 2D drawing only. `clip_rect` is
transformed to a target-space AABB and intersected with the current clip, and
non-invertible 2D transforms are treated conservatively as no-op for affected
area operations. Clang/C and Rust both use a fixed state-stack depth of 32.
The software oracle replays state consistently for fills, lines, gradients,
blits, affine blits, masks, paths, and 3D scissor. The planner also replays
state for dirty bounds, tile bounds, pass grouping, and fallback
classification; generic blitter and nemap caps stay conservative for
`transform_2d` and `opacity` so they do not claim native support before the
hardware-shaped encoders can honor that state. NEMAP exposes only the narrow
`fill_rect_transform`, `stroke_rect_transform`, `line_transform`,
`blit_transform`, `mask_transform`, and `gradient_transform` subsets for
`SetTransform + FillRect`, `SetTransform + StrokeRect`, `SetTransform + Line`,
solid butt/square/round and dashed butt `SetTransform + LineStyled`, solid butt/square bevel
`SetTransform + StrokeRectStyled`, `SetTransform + Blit`, `SetTransform +
MaskBlend`, and `SetTransform + GradientRect`; other transformed 2D commands
still fall back unless a backend declares full `transform_2d`.
New shared vectors cover nested
clip/transform/opacity, transformed blit/mask/path behavior, and 3D clip
scissor, with committed strict golden PPM and raw RGBA hashes.
Path/State Oracle Tightening v1 closes the main remaining state corner for the
software oracle. `FillPath` and `StrokePath` now apply current clip, affine
transform, opacity, and blend consistently in both Clang/C and Rust, and path
draws under a non-invertible transform are treated as no-op. Planner dirty
bounds replay the same state for path work, while planned execution keeps
state-modified path fallback on the ordered-direct software path instead of
creating a virtual fallback surface too early. The new
`2d-path-state-oracle` vector covers transformed and clipped path fill,
opacity, push/pop restoration, and non-invertible no-op behavior. Rust build
scripts now also watch vector directories so adding a new JSON vector reliably
regenerates generated tests and scene catalogs.
3D Oracle Coverage + Raster Determinism v1 tightens the fixed-function 3D
oracle before more hardware-specific work. Points and lines now honor the
current state clip/scissor consistently on both Clang/C and Rust, and point,
line, and triangle fragments share stencil test, depth test, stencil update,
depth write, and color-write mask semantics. The shared
vector set now covers indexed point draws, clipped line draws, triangle-strip
culling behavior, RGB565 texture sampling, and alpha blending through the 3D
pipeline. 3D dirty bounds remain conservative full-target bounds clipped by
the current scissor; 3D fallback continues to be ordered-direct software and
does not create temporary fallback surfaces.
3D Viewport/Sampler/Clip Oracle v1 extends that fixed-function profile with
explicit viewport/depth-range state, sampler filter/wrap state, depth clipping,
and non-identity MVP matrices. The software oracle now maps vertices through
MVP, perspective divide, viewport, and depth range, then restricts fragment
writes to the intersection of target bounds, viewport, and the current clip
scissor. Texture sampling is per-draw state with nearest/bilinear filtering
and clamp/repeat wrap. The planner keeps 3D dirty bounds conservative, but now
clips those bounds by viewport and current clip. Four shared vectors cover
viewport depth range, sampler wrap, perspective MVP, and viewport/clip
intersection; that stage brought the committed golden set to 41 scenes before
near-plane clipping vectors were added.
3D Homogeneous Near-Plane Clipping v1 keeps the same public 3D API but adds
clip-space vertex handling inside the Clang/C and Rust software oracles. The
near plane is defined as `clip_w >= 1.0e-6`: points behind it are rejected,
crossing lines are shortened by inserting a clipped endpoint, and triangles or
triangle-strip triangles use Sutherland-Hodgman clipping to emit zero, one, or
two triangles before the existing perspective divide, viewport, sampler,
depth/stencil, and color-mask paths run. Newly generated vertices interpolate
clip-space coordinates, UVs, colors, and depth inputs linearly. That stage did
not yet do full left/right/top/bottom/far frustum clipping and did not grant
native 3D support to hardware-shaped 2D encoders. Three shared vectors cover
line, triangle, and textured-triangle near-plane clipping, bringing the
committed golden set to 44 scenes.
3D Full Homogeneous Frustum Clipping v1 extends the same clip-space path from
the projection safety plane to the canonical homogeneous frustum:
`-w <= x <= w`, `-w <= y <= w`, and `-w <= z <= w`. In canonical mode, points
outside any plane are rejected, lines are clipped as segments, and triangles or
triangle strips are clipped with fixed-stack Sutherland-Hodgman polygon
clipping before fan triangulation. Depth Clip Policy v1 keeps canonical as the
default, but adds explicit `clamp` and `disabled` modes for long-term backend
and content needs. `clamp` still enforces the projection safety plane and x/y
frustum planes, skips z frustum clipping, and clamps mapped depth into
`[0, 1]`. `disabled` still enforces projection safety and x/y frustum planes,
but skips z clipping and z clamping. `depth_clip=true` remains an additional
per-fragment mapped-depth rejection after projection. Hardware-shaped 2D
encoders still do not advertise native 3D support. The frustum and depth-policy
vectors bring the committed golden set to 50 scenes.
Source Layout Cleanup v1 keeps the same public APIs but moves encoder and
diagnostic implementations to match their role. `core` now owns the portable
display-list, planner, resource, and shared encoder-walker logic. The
DMA2D-like blitter and NemaGFX-like command-list scaffolds live under
`backends/`, while Trace lives under `diagnostics/` because it records planner
behavior instead of modeling a hardware target. Rust mirrors the same split
with dedicated crates: `fgfx-core` for protocol/planner/resource logic,
`fgfx-backends` for soft/blitter2d/nemap implementations, and
`fgfx-diagnostics` for Trace. The old standalone `fgfx-soft` crate is folded
into `fgfx-backends::soft` so all render and encoder backends share one crate
boundary.
Planner Stage Source Split v1 keeps the same public C ABI, Rust API, planner
behavior, backend caps, Trace schema, vectors, golden artifacts, and hardware
target state, but gives the largest planner policy surfaces explicit source
ownership. Clang/C keeps `fgfx_planner.c` as the orchestration translation unit
and builds staged policy/report bodies as normal `clang/src/core/planner/*.c`
compilation units. Rust keeps `display_plan.rs` as the module/API entry point
and moves analysis, capability, pass, chain, resource, policy, command-list,
fallback, and encoding stage bodies into `fgfx-core/src/display_plan/*.rs`
modules. This is a source-layout guardrail before target selection: future
hardware work should extend caps, cost models, resource/upload contracts,
encode adapters, and submit backends without folding SDK or submit logic back
into the neutral planner stages.
Planner Source Ownership Gate v1 extends that guardrail to the remaining C
render-pass planner surface and makes the source split testable. C
render-pass planning now lives directly in named `planner/fgfx_planner_pass_*`
modules, with pass-private cross-module declarations kept in
`clang/src/core/fgfx_planner_pass_internal.h` instead of the top-level planner
header.
Capability support predicates, blocker attribution, cost estimates, pass
building, and fallback cache planning each have named C owners. Capability
support now has a small shared dispatch layer plus separate 2D and
3D rule groups, with 3D split again into render-state, basic draw, material
draw, and vertex-array draw predicates. Future hardware targets can extend a
command family without editing the blocker attribution stage. Capability
blocker attribution follows the same shape: shared blocker helpers, 2D rules,
3D dispatch, 3D render-state blockers, basic 3D draw blockers, material
blockers, and vertex-array blockers are separate source owners. Rust mirrors
the same boundary by keeping command traits, state replay, dirty bounds, shared
capability support, 2D capability support, matching 3D support predicates, and
matching blocker attribution modules in separate `display_plan/*` modules
instead of a single analysis file. Render-pass construction follows the same
rule: outcome/access/fallback classification, cost math, storage helpers, and
pass record assembly are named source owners, leaving the pass build module as
the sequencing loop. Fallback planning is split between placement decisions
and workspace-budget accounting so cache/workspace pressure cannot accumulate
in the same file as placement eligibility. Resource planning is split between
requirement collection and island-level contracts so upload/readback/barrier
rules do not grow in one resource file. Policy planning is split between cost
policy decisions and dry-run encode reporting so submit/cost acceptance does
not share a source owner with encode-readiness diagnostics. The
`fgfx_planner_source_layout_check.py`
CTest reads the table below as the ownership manifest: files must exist, stay
within their line ceilings, C sources must appear in the CMake source list,
Rust stage sources must appear as `mod` declarations from `display_plan.rs`,
every `clang/src/core/planner/*.c` and
`rust/crates/fgfx-core/src/display_plan/*.rs` source file must have an owner row
in the table, and neutral planner code must avoid text-included stages plus
direct hardware SDK/IP or Trace/diagnostics bindings.
Planner Backend View v1 narrows the only allowed backend contact point for
planning. C extracts a small `fgfx_planner_backend_view_t` from the public
backend object, carrying only caps, planned backend kind, and the estimate
callback path. Rust exposes the same decision as `Backend::planned_backend()`,
so `DisplayList::plan_for_backend()` no longer classifies the backend role
itself. Backend implementations may declare their role, while neutral planner
stages continue to consume caps, costs, resource contracts, fallback plans, and
encode-adapter reports rather than SDK handles or diagnostic emitters.

| Stage | C source | Rust source | C max lines | Rust max lines | Boundary |
| --- | --- | --- | --- | --- | --- |
| main plan entry | `clang/src/core/fgfx_planner.c` | `rust/crates/fgfx-core/src/display_plan.rs` | `900` | `1500` | `neutral-planner` |
| C planner internal contract | `clang/src/core/fgfx_planner_internal.h` | `-` | `150` | `-` | `neutral-planner` |
| C pass internal contract | `clang/src/core/fgfx_planner_pass_internal.h` | `-` | `120` | `-` | `neutral-planner` |
| C capability internal contract | `clang/src/core/planner/fgfx_planner_capability_internal.h` | `-` | `150` | `-` | `neutral-planner` |
| C policy internal contract | `clang/src/core/planner/fgfx_planner_policy_internal.h` | `-` | `100` | `-` | `neutral-planner` |
| dirty bounds | `clang/src/core/fgfx_planner_dirty.c` | `rust/crates/fgfx-core/src/display_plan/bounds.rs` | `900` | `500` | `neutral-planner` |
| command traits | `-` | `rust/crates/fgfx-core/src/display_plan/command_traits.rs` | `-` | `200` | `neutral-planner` |
| planner state replay | `-` | `rust/crates/fgfx-core/src/display_plan/state.rs` | `-` | `300` | `neutral-planner` |
| capability support dispatch | `clang/src/core/planner/fgfx_planner_capability_support.c` | `rust/crates/fgfx-core/src/display_plan/capability_support.rs` | `700` | `300` | `neutral-planner` |
| 2D capability support | `clang/src/core/planner/fgfx_planner_capability_2d.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_2d.rs` | `300` | `200` | `neutral-planner` |
| 3D capability dispatch | `clang/src/core/planner/fgfx_planner_capability_3d.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_3d.rs` | `200` | `100` | `neutral-planner` |
| 3D render-state capability support | `clang/src/core/planner/fgfx_planner_capability_3d_state.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_3d_state.rs` | `200` | `100` | `neutral-planner` |
| basic 3D draw capability support | `clang/src/core/planner/fgfx_planner_capability_3d_basic.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_3d_basic.rs` | `400` | `300` | `neutral-planner` |
| material 3D draw capability support | `clang/src/core/planner/fgfx_planner_capability_3d_material.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_3d_material.rs` | `500` | `350` | `neutral-planner` |
| vertex-array 3D draw capability support | `clang/src/core/planner/fgfx_planner_capability_3d_vertex.c` | `rust/crates/fgfx-core/src/display_plan/capability_support_3d_vertex.rs` | `300` | `200` | `neutral-planner` |
| capability blocker helpers | `clang/src/core/planner/fgfx_planner_capability_blockers.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers.rs` | `100` | `100` | `neutral-planner` |
| 2D capability blockers | `clang/src/core/planner/fgfx_planner_capability_blockers_2d.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_2d.rs` | `200` | `150` | `neutral-planner` |
| 3D capability blocker dispatch | `clang/src/core/planner/fgfx_planner_capability_blockers_3d.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d.rs` | `120` | `100` | `neutral-planner` |
| 3D render-state capability blockers | `clang/src/core/planner/fgfx_planner_capability_blockers_3d_state.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d_state.rs` | `100` | `100` | `neutral-planner` |
| basic 3D draw capability blockers | `clang/src/core/planner/fgfx_planner_capability_blockers_3d_basic.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d_basic.rs` | `200` | `150` | `neutral-planner` |
| material 3D draw capability blockers | `clang/src/core/planner/fgfx_planner_capability_blockers_3d_material.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d_material.rs` | `250` | `150` | `neutral-planner` |
| 3D resource blocker helpers | `-` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d_resource.rs` | `-` | `100` | `neutral-planner` |
| vertex-array 3D draw capability blockers | `clang/src/core/planner/fgfx_planner_capability_blockers_3d_vertex.c` | `rust/crates/fgfx-core/src/display_plan/capability_blockers_3d_vertex.rs` | `200` | `150` | `neutral-planner` |
| C pass capability evaluation | `clang/src/core/planner/fgfx_planner_pass_capability.c` | `-` | `300` | `-` | `neutral-planner` |
| pass classification | `clang/src/core/planner/fgfx_planner_pass_classify.c` | `rust/crates/fgfx-core/src/display_plan/pass_classify.rs` | `250` | `200` | `neutral-planner` |
| pass cost | `clang/src/core/planner/fgfx_planner_pass_cost.c` | `rust/crates/fgfx-core/src/display_plan/pass_cost.rs` | `300` | `150` | `neutral-planner` |
| C pass storage | `clang/src/core/planner/fgfx_planner_pass_storage.c` | `-` | `200` | `-` | `neutral-planner` |
| pass record assembly | `clang/src/core/planner/fgfx_planner_pass_records.c` | `rust/crates/fgfx-core/src/display_plan/pass_records.rs` | `200` | `150` | `neutral-planner` |
| pass build loop | `clang/src/core/planner/fgfx_planner_pass_build.c` | `rust/crates/fgfx-core/src/display_plan/passes.rs` | `300` | `500` | `neutral-planner` |
| C pass fallback cache | `clang/src/core/planner/fgfx_planner_pass_fallback_cache.c` | `-` | `700` | `-` | `neutral-planner` |
| C chain internal contract | `clang/src/core/planner/fgfx_planner_chain_internal.h` | `-` | `100` | `-` | `neutral-planner` |
| command islands | `clang/src/core/planner/fgfx_planner_command_islands.c` | `rust/crates/fgfx-core/src/display_plan/chain_islands.rs` | `500` | `350` | `neutral-planner` |
| command-chain resource pressure | `clang/src/core/planner/fgfx_planner_chain_resources.c` | `rust/crates/fgfx-core/src/display_plan/chain_resources.rs` | `350` | `200` | `neutral-planner` |
| command-chain readiness | `clang/src/core/planner/fgfx_planner_chain_readiness.c` | `rust/crates/fgfx-core/src/display_plan/chain_readiness.rs` | `350` | `250` | `neutral-planner` |
| Rust command-chain facade and queries | `-` | `rust/crates/fgfx-core/src/display_plan/chains.rs` | `-` | `500` | `neutral-planner` |
| C resource internal contract | `clang/src/core/planner/fgfx_planner_resource_internal.h` | `-` | `120` | `-` | `neutral-planner` |
| resource requirement records | `clang/src/core/planner/fgfx_planner_resource_records.c` | `rust/crates/fgfx-core/src/display_plan/resource_records.rs` | `400` | `400` | `neutral-planner` |
| resource requirement inputs | `clang/src/core/planner/fgfx_planner_resource_inputs.c` | `rust/crates/fgfx-core/src/display_plan/resource_inputs.rs` | `250` | `250` | `neutral-planner` |
| resource requirement build | `clang/src/core/planner/fgfx_planner_resource_requirements.c` | `rust/crates/fgfx-core/src/display_plan/resource_requirements.rs` | `250` | `250` | `neutral-planner` |
| island resource contracts | `clang/src/core/planner/fgfx_planner_resource_contracts.c` | `rust/crates/fgfx-core/src/display_plan/resource_contracts.rs` | `400` | `350` | `neutral-planner` |
| cost policy | `clang/src/core/planner/fgfx_planner_cost_policy.c` | `rust/crates/fgfx-core/src/display_plan/cost_policy.rs` | `500` | `350` | `neutral-planner` |
| dry-run encode | `clang/src/core/planner/fgfx_planner_dry_run_encode.c` | `rust/crates/fgfx-core/src/display_plan/dry_run_encode.rs` | `700` | `500` | `neutral-planner` |
| C abstract command-list internal contract | `clang/src/core/planner/fgfx_planner_abstract_internal.h` | `-` | `100` | `-` | `neutral-planner` |
| abstract command-list packets | `clang/src/core/planner/fgfx_planner_abstract_packets.c` | `rust/crates/fgfx-core/src/display_plan/abstract_packets.rs` | `250` | `250` | `neutral-planner` |
| abstract command-list blockers | `clang/src/core/planner/fgfx_planner_abstract_blockers.c` | `rust/crates/fgfx-core/src/display_plan/abstract_blockers.rs` | `250` | `150` | `neutral-planner` |
| abstract command-list build | `clang/src/core/planner/fgfx_planner_abstract_commands.c` | `rust/crates/fgfx-core/src/display_plan/abstract_commands.rs` | `400` | `350` | `neutral-planner` |
| command-list splits | `clang/src/core/planner/fgfx_planner_command_splits.c` | `rust/crates/fgfx-core/src/display_plan/splits.rs` | `900` | `700` | `neutral-planner` |
| encode adapter | `clang/src/core/planner/fgfx_planner_encode_adapter.c` | `rust/crates/fgfx-core/src/display_plan/encode_adapter.rs` | `700` | `700` | `neutral-planner` |
| C fallback placement internal contract | `clang/src/core/planner/fgfx_planner_fallback_placement_internal.h` | `-` | `100` | `-` | `neutral-planner` |
| fallback placement bridge lookup | `clang/src/core/planner/fgfx_planner_fallback_placement_bridge.c` | `rust/crates/fgfx-core/src/display_plan/fallback_placement_bridge.rs` | `300` | `150` | `neutral-planner` |
| fallback placement records | `clang/src/core/planner/fgfx_planner_fallback_placement_records.c` | `rust/crates/fgfx-core/src/display_plan/fallback_placement_records.rs` | `250` | `150` | `neutral-planner` |
| fallback placement build | `clang/src/core/planner/fgfx_planner_fallback_placement.c` | `rust/crates/fgfx-core/src/display_plan/fallback_placement.rs` | `350` | `300` | `neutral-planner` |
| fallback workspace budget | `clang/src/core/planner/fgfx_planner_fallback_workspace.c` | `rust/crates/fgfx-core/src/display_plan/fallback_workspace.rs` | `500` | `350` | `neutral-planner` |
| capability reports | `clang/src/core/planner/fgfx_planner_capability.c` | `rust/crates/fgfx-core/src/display_plan/capability.rs` | `700` | `900` | `neutral-planner` |
| command-chain grouping | `clang/src/core/planner/fgfx_planner_chains.c` | `-` | `700` | `-` | `neutral-planner` |
| Rust encode callback contract | `-` | `rust/crates/fgfx-core/src/display_plan/encode.rs` | `-` | `250` | `neutral-planner` |
| Rust encode command identity | `-` | `rust/crates/fgfx-core/src/display_plan/encode_commands.rs` | `-` | `150` | `neutral-planner` |
| Rust encode cache keys | `-` | `rust/crates/fgfx-core/src/display_plan/encode_cache.rs` | `-` | `250` | `neutral-planner` |
| Rust virtual fallback construction | `-` | `rust/crates/fgfx-core/src/display_plan/encode_fallbacks.rs` | `-` | `150` | `neutral-planner` |
| Rust encode tile helpers | `-` | `rust/crates/fgfx-core/src/display_plan/encode_tiles.rs` | `-` | `100` | `neutral-planner` |
Resource Cache Users + Glyph Atlas Scaffolding v1 is the first consumer of
the shared non-fallback cache vocabulary. Clang/C now has a caller-owned
resource cache with entry storage plus a pixel arena; Rust has an equivalent
capacity-bounded `ResourceCache`. Both cache converted images, decoded images,
masks, and glyph-atlas surfaces by `resource_id` and `generation`, with
optional cache policy budgets, pinned protection, and deterministic LRU
eviction. A small A8 `GlyphAtlas` scaffold provides deterministic shelf
allocation, glyph bitmap upload, generation bumping, and mask-surface views
for future glyph-run and mask-blend users. It does not parse fonts, rasterize
glyphs, decode image files, submit hardware, or alter the default software
oracle path.
Glyph/Conversion Cache Users + Golden Artifact Manifest v1 turns that scaffold
into practical cache users while keeping rendering on the oracle path. Glyph
runs expand atlas entries into existing `MaskBlend` commands, same-size
surface conversion can populate converted-image cache entries keyed by source
`resource_id`/`generation` plus destination format, and golden checks now leave
a `manifest.actual.json` next to generated PPM/RGBA artifacts so every check
run can be audited against the committed manifest.
Text/Image Adapter + Cache User v1 adds a thin adapter layer above those
helpers without claiming ownership of shaping or decoding. Text layout consumes
already-shaped glyph IDs, advances, offsets, and a baseline, then emits
positioned glyph instances that reuse the existing atlas mask-blend path.
Image decode caching wraps a caller-provided decoder callback: decoded-image
lookup uses `resource_id`, `generation`, and destination format; on miss FGFX
asks the caller to fill a provided surface and only then attempts policy-aware
cache store. Decode failure is reported, but cache miss, policy reject, and
store failure are not rendering errors. These adapters are optional
infrastructure for higher layers; default `fgfx-soft`, vector dump, SDL viewer,
and golden validation still render through the full oracle path.
Resource Upload Contract v1 adds the backend-neutral boundary between
CPU-visible resource identity and future backend upload handles. C exposes
caller-owned upload descriptor/cache helpers; Rust exposes the same model
through `ResourceUploadBackend`, `ResourceUploadDesc`,
`ResourceUploadEntry`, and `ResourceUploadCache`. Descriptors validate
non-zero backend/resource/generation identity, require GPU access, use the
existing barrier model for surface preparation, and keep barrier overflow
visible for a later conservative sync. This stage does not upload bytes,
submit hardware, change backend caps, alter planner behavior, or affect
vectors and golden output.
Layer/Offscreen Group Composition v1 adds the first explicit offscreen group
primitive to the core display list. `begin_layer(bounds, opacity, blend)` maps
the bounded group into a target-format temporary surface, renders nested
commands there, and composites the result back on `end_layer`. Clang/C keeps
the embedded rule strict: layer pixels come from caller-owned
`fgfx_layer_workspace_t` storage, and the default render entry reports a clear
error if a layer is used without workspace. Rust exposes the same protocol
with `LayerWorkspace` and `SoftBackend::render_with_workspace()`. Hardware-
shaped encoders do not claim native layer support yet; non-layer-capable
backends plan layer ranges as ordered software fallback. Three shared vectors
cover group opacity, nested layer composition, and layer interaction with path
and 3D drawing.
Layer Planned Executor + Planner Tightening v1 connects layers to the same
planned-execution and diagnostics path without changing default rendering.
Clang/C planned execution can bind `fgfx_layer_workspace_t` through
`fgfx_executor_workspace_set_layer_workspace()`, while Rust exposes
`SoftBackend::render_planned_with_workspace()`. Missing layer workspace,
workspace shortage, underflow, overflow, and unsupported layer execution
produce explicit errors instead of incorrect pixels. Dirty/tile analysis now
models parent-target dirtiness as the final top-level layer composite bounds;
draws inside the layer no longer pollute parent dirty regions. Layer commands
still split islands, but hardware-shaped encoders do not advertise native
layer support yet, so layer content remains ordered software fallback in
planner diagnostics. Four additional shared vectors cover empty no-op layers,
target-clipped composites, transform-prefixed layer groups, and nested
opacity/path/mask groups.
Layer State Prefix Oracle Alignment v1 tightens the last state-prefix edge:
`begin_layer(bounds)` is evaluated by applying the current 2D transform,
intersecting with the active clip and target bounds, then shifting the saved
state into the temporary surface. Clang/C already used this model in
`soft_begin_layer()`; Rust `render_with_workspace()` now mirrors it, and
planner dirty/tile tests cover clip-prefixed, transform-prefixed, and nested
layer bounds.

2D Shape/Stroke Oracle Completeness v1 extends the FGFX-defined embedded 2D
profile with rounded-rectangle and ellipse/circle fill/stroke commands.
Clang/C and Rust both use deterministic pixel-center software rasterization,
apply the current 2D clip, affine transform, opacity, blend, and layer
workspace, and treat non-invertible transforms as no-op draws. Soft caps
advertise `rounded_rect` and `ellipse`; blitter/nemap hardware-shaped
encoders keep those caps disabled for now, so planner output records ordered
software fallback instead of pretending native shape support. Three shared
vectors cover rounded rects, ellipse/circle strokes, and transformed layer
composition.

Stroke Style Oracle Completeness v1 adds a unified stroke model for cap, join,
dash, miter limit, and thickness across lines, paths, rects, rounded rects, and
ellipses. Rounded rectangles now also have an independent corner-radii API.
The existing unstyled APIs keep their original byte-identical semantics; the
new styled APIs are separate display-list operations. The software oracle
applies clip, affine transform, opacity, blend, and layer workspace to the new
operations, while non-invertible transforms remain no-op draws. Soft caps
advertise `stroke_style`, `dash_stroke`, and `corner_radii`; NEMAP advertises
only the narrower `line_stroke_style` solid butt/square/round line subset,
`line_dash_stroke` dashed butt line subset,
`rect_stroke_style` solid butt/square bevel rectangle subset, and
`rect_dash_stroke` dashed butt/bevel rectangle subset. NEMAP also
advertises `rounded_rect_radii_stroke` only for solid per-corner rounded
rectangle strokes with butt caps and bevel joins, plus
`rounded_rect_radii_dash_stroke` only for dashed butt/bevel per-corner rounded
rectangle strokes under identity transform. The dashed rounded-radii path uses
the same four-arc, 5-step-per-corner closed polyline as the software oracle and
emits on-dash segments as NEMAP styled-line quads. NEMAP advertises
`ellipse_stroke_style` only for solid thickness-only ellipse strokes with butt
caps and bevel joins. The separate `ellipse_dash_stroke` cap covers only
dashed butt/bevel `StrokeEllipseStyled` under identity transform; it samples the
same 40-point closed ellipse path as the software oracle and emits on-dash
segments as NEMAP styled-line quads. NEMAP has a narrow
`stroke_rect_transform` fast path for
unstyled transformed rectangle strokes, while keeping the broad styled-shape
caps disabled. Four shared vectors cover cap/join/dash behavior, independent
corner radii, styled ellipse dashes, and styled strokes through
transform/layer composition.

3D Viewport/Sampler/Clip Oracle v1 adds the next fixed-function 3D state
surface without introducing shaders or hardware emulation. `fgfx_3d_state_t`
and Rust `RenderState3d` now carry viewport, depth range, sampler filter/wrap,
and depth-clip controls, while existing draw paths keep the old defaults:
full-target viewport, `0.0..1.0` depth range, bilinear sampling, and clamp
wrap. The software oracle applies MVP, perspective divide, viewport mapping,
depth-range mapping, viewport/clip scissor intersection, clamp/repeat texture
sampling, and originally used conservative `w <= 0` primitive rejection. Soft
caps advertise
`viewport_3d`, `sampler_state_3d`, and `mvp_matrix`; hardware-shaped 2D
encoders keep 3D native support disabled. Four shared vectors cover the new
state. 3D Homogeneous Near-Plane Clipping v1 replaces all-or-nothing `w <= 0`
line/triangle rejection with conservative near-plane clipping at
`clip_w >= 1.0e-6` for the software oracle. New line, triangle, and textured
triangle vectors bring the committed golden set to 44 scenes. 3D Full
Homogeneous Frustum Clipping v1 then clips all points, lines, triangles, and
triangle strips against canonical `-w <= x/y/z <= w` before perspective divide.
Depth Clip Policy v1 adds explicit canonical, clamp, and disabled z clipping
modes while preserving canonical as the default, raising the committed golden
set to 50 scenes. 3D Mesh/Geometry Resource Model v1 adds CPU-visible
vertex/index/mesh resources, `DrawMesh`, u16/u32 index handling, registry
identity/generation helpers, and three mesh vectors, raising the committed
golden set to 53 scenes. The mesh layer is still a software-oracle and
diagnostics resource model: v1 does not upload GPU buffers, submit hardware,
or introduce a register emulator. 3D Texture/Material Resource Model v1 adds
texture and material resource identities, fixed-function material draw commands,
and three material vectors, raising the committed golden set to 56 scenes. It
also remains software-oracle-first: textures wrap existing surfaces, materials
select fixed shading modes, and no GPU upload, shader API, or register emulator
is introduced. Offscreen Render Target + Texture Feedback v1 keeps `Surface`
as the sole pixel-owning render-target container, adds render-target resource
identity/caps, and lets completed offscreen passes become texture/material
inputs in later passes. Three multi-pass vectors raise the committed golden set
to 59 scenes; same-pass feedback and hardware upload remain out of scope.
Material/Light v2 extends that fixed-function resource layer with vertex
normals, unlit/Lambert material shading, ambient light, up to four directional
or point lights, and deterministic per-vertex Gouraud lighting in the software
oracle. Four lighting vectors raise the committed golden set to 63 scenes. This
is still a shader-free, software-oracle protocol stage: no GPU upload, hardware
submit, or register emulator is introduced. 3D Camera/Transform State v1 adds
additive transform draw APIs that keep the older direct-MVP APIs compatible.
Transform draws use column-major model/view/projection matrices with
`projection * view * model * vertex`; Lambert lighting evaluates positions and
normals in world space, using an explicit normal matrix or a deterministic
inverse-transpose of the model matrix. Four camera/transform vectors raise the
committed golden set to 67 scenes, still without shader APIs, scene-graph
ownership, GPU upload, hardware submit, or register emulation.

3D Vertex Layout / Attribute Stream Model v1 adds a descriptive vertex-array
front end to the same fixed-function software oracle. C callers provide
caller-owned stream and attribute descriptors, while Rust owns bounded stream
data. Supported attributes are position, texcoord0, color0, and normal, with
`Float2`, `Float3`, `Float4`, and `U8x4Unorm` formats. Missing optional
attributes use deterministic defaults, and position remains required. The soft
backend decodes each vertex array into canonical vertices before reusing the
existing MVP, material, lighting, clipping, depth/stencil, sampler, and blend
paths. Hardware-shaped encoders do not gain native 3D support in this stage;
they continue to diagnose these draws as ordered software fallback. Three
vertex-layout vectors raise the committed golden set to 70 scenes.

2D Golden/Vector Coverage v3 adds four focused edge scenes on top of the
existing 2D oracle. The new vectors cover gradient rendering under clip,
opacity, transform, `SrcOver`, and `Add`; bilinear blits with straight and
premultiplied alpha under clip; even-odd path behavior with degenerate path
input; and dash-phase styled strokes with cap extension, closed joins, and
clip boundaries. No public API, vector schema, renderer capability, or hardware
backend contract changes in this stage. The committed golden set then
contained 74 scenes before later fallback/oracle vectors raised it to 82.

Ordered Frame Graph / Multi-Pass API v1 promotes the existing vector-only
multi-pass/offscreen feedback path into public Clang/C and Rust APIs. It is an
ordered executor rather than a scheduler: passes run exactly in caller order,
each pass owns its target/list/workspace binding, optional prepare/complete
callbacks can refresh render-target texture or material feedback, and v1
rejects same-pass feedback. This stage adds validation and unit tests but no
new golden scenes or pixel changes.

Frame Graph Vector/Gate Integration v1 connects the shared multi-pass vector
codegen to that public execution path. Clang/C generated pass scenes now build
`fgfx_frame_graph_t` / `fgfx_frame_graph_pass_t` and call
`fgfx_context_render_frame_graph()`. Rust generated multi-pass scenes render
each ordered pass through `SoftBackend::render_frame_graph()` so render-target
feedback snapshots are refreshed at the same points as the existing software
oracle path. The C pass list pointer is mutable in v1.1 so prepare callbacks
can populate or refresh pass-local resources before validation and render. No
golden scenes or pixels changed in that stage; the corpus remained 67 scenes
until later vertex-layout vectors raised the current total to 70.

Frame Graph Planner + Diagnostics v1 adds graph-level planning on top of the
same ordered pass model. Each graph pass can bind its existing per-pass
`FramePlan` storage; prepared planning analyzes current pass lists without
running callbacks, while planned render executes prepare, validates, builds the
pass plan, renders, and then runs complete. The graph plan aggregates pass
count, rendered/planned count, feedback reads, generation syncs, costs,
outcomes, barriers, fallback surfaces, synthetic composites, and overflow
flags. Trace diagnostics can now encode one graph-level begin/end wrapper with
per-pass plan summaries and pass/barrier/fallback/composite events. This is
diagnostics only: no cross-pass scheduling, hardware submission, register
emulation, new vectors, or pixel changes are introduced.

Frame Graph Resource Hazard Validation v1 adds ordered-graph resource access
analysis on top of that plan. Each pass records its target write plus surface,
mask, direct texture, and material texture reads. Resource matching prefers
`resource_id` and falls back to anonymous pointer/format/size/stride aliasing.
Same-pass feedback, future-pass reads, and stale generation reads are strict
validation errors; previous-pass reads with current generation are legal, and
anonymous previous-pass aliases are allowed with diagnostics because generation
freshness cannot be proven. Trace diagnostics can emit graph-level
`ResourceAccess` and `ResourceHazard` events. This remains validation and
diagnostics only: pass order is unchanged, no scheduler or barrier insertion is
introduced, and that stage does not change golden pixels.

Frame Graph Resource Transition + Barrier Plan v1 builds on the hazard report
and produces declarative cross-pass resource transitions. Each target write is
modeled as a completed CPU/GPU/display access from the pass plan, and each
previous-pass source read is prepared as CPU read or GPU read based on the
render island that consumes it. The graph barrier plan reuses the existing
surface `prepare`/`commit` semantics to emit `FlushCpu`, `WaitGpu`,
`InvalidateCpu`, `DisplaySync`, and `OwnershipTransfer` records on resource
state copies. It does not mutate real surfaces, call platform cache/fence APIs,
submit hardware work, reorder passes, or change pixels. Trace can emit
`ResourceTransition` plus graph-level barrier events, and this graph-planning
stage leaves the golden corpus unchanged.

Frame Graph Dependency Plan v1 adds standalone dependency edges above the same
hazard/access report. Each legal previous-pass graph-target read becomes a
dependency edge from producer pass to consumer pass, preserving the source
access index, command kind, resource identity/generation, and anonymous alias
marker. Same-pass, future-pass, stale-generation, and overflow cases still fail
through the existing hazard layer.

Frame Graph Schedule Preview v1 adds a separate schedule analysis layer on top
of those dependency edges. It performs stable topological ordering with the
lowest pass index as the tie-breaker, reports per-pass dependency counts, and
keeps the current valid graph order equal to declared pass order because
future-pass reads remain invalid. This does not add a scheduler, change
execution order, alter Trace events, submit hardware, or affect golden pixels.

Frame Graph Schedule Diagnostics v1 exposes that preview in generated
diagnostic artifacts. Frame-graph scenes get a top-level schedule object with
dependency edges, ordered steps, and overflow/cycle flags; non-graph scenes
emit `null`. This keeps strict C/Rust normalized comparison while leaving the
runtime Trace event schema, planner, execution order, vectors, and golden
pixels unchanged. The current generated diagnostics summary covers 56 scheduled
graph scenes, 65 dependency edges, 115 schedule steps, and zero schedule
overflow/cycle scenes.

Backend-Aware Command Chain Plan v1 adds a separate prepared-frame-plan
analysis layer for hardware islands / command chains. It reports native,
software-fallback, software-op, and unsupported chain segments with concrete
break reasons, fallback/composite counts, estimated submit/context restart
pressure, and accumulated costs. Generated diagnostics now include a top-level
`chains` object for both single-list and frame-graph scenes. The current
`check-all --diag` summary covers all 169 scenes, 228 software-oracle chains,
56 graph-chain scenes, and zero chain/source-plan overflow scenes. This is
backend-aware audit scaffolding only and does not change pass execution order,
planner behavior, Trace runtime event schema, vectors, golden pixels, backend
caps, hardware target selection, or submit scope.

Command Island Stitch Preview v1 adds the next standalone layer above command
chains. It identifies native hardware islands that can stitch across
independent software fallback only when the existing virtual fallback surface
and synthetic composite metadata form a complete bridge into the following
native chain. Ordered software, readback, unsupported work, barriers, missing
bridge metadata, and overflow remain visible island breaks. Generated
diagnostics now include top-level `islands`; current soft-oracle dumps cover
all 169 scenes with zero hardware islands, which matches the unselected
hardware target state.

Backend Preview Diagnostics v1 evaluates every scene against the current
non-submit backend roles: soft reference, Trace diagnostics, Blitter2D-like,
and nemap. These are backend role previews, not four equivalent rendering
backend candidates. It prepares a frame plan from each role's current caps,
then builds command-chain and command-island summaries without calling backend
render, encode, submit, wait, or fence paths. Each `backend_previews` entry
declares its role semantics: `soft` is the software oracle that draws pixels,
`trace` is diagnostics-only and is not a hardware island candidate, and
Blitter2D-like/nemap are non-submit command-encoder scaffolds. The executed
soft-oracle `plan`/`chains`/`islands` fields remain as the primary diagnostic
path; the top-level `backend_previews` list is audit-only and reports zero real
submit entries. The current generated summary covers 169 previews per role
with zero preview errors or overflows, and shows where the frozen Blitter2D-like
and nemap caps would form native chains/islands before a real target is
selected. Any future backend candidate scorecard should exclude `trace` from
hardware-candidate scoring by default while still reporting it as a diagnostics
baseline.

Chain Readiness and Cost Diagnostics v1 adds a backend-neutral readiness layer
above prepared command chains and islands. It records per-chain future
requirements and blockers: GPU-read resources, GPU-write targets, opaque upload
handles, barriers, readback risk, fallback bridgeability, submit candidacy,
neutral cost-pressure buckets, and finer break-detail categories such as
unsupported operation, non-encodable state, barrier requirement, command
capacity, and semantic ordering. The generated top-level `chain_readiness`
object follows the executed soft-oracle path, and each backend role preview
also carries a readiness summary built from that role's current caps. This is
diagnostic scaffold only: upload handles are reported as future requirements,
Trace stays diagnostics-only and never reports submit candidates, and no pass
order, island stitching, render output, Trace runtime event, backend cap,
hardware target, or submit behavior changes.

Resource Requirement Manifest v1 turns chain readiness into a compact
per-chain prerequisite list. It is built from a prepared `FramePlan`,
`CommandChainPlan`, `CommandIslandPlan`, and `CommandChainReadinessPlan`; it
does not rerun planner classification or alter execution. The public C/Rust
analysis structs record GPU-read resources, anonymous GPU-write targets, future
upload-handle needs, barriers, fallback surfaces, synthetic composites, and
readback risk. Generated diagnostics include top-level
`resource_requirements` for the executed soft-oracle path plus matching
manifests in each backend role preview. This is still scaffold only: no upload
handle is allocated, no fallback surface is executed, no backend submit is
performed, and Trace remains diagnostics-only.

Island Resource Contract v1 groups chain-level resource prerequisites by
hardware island. It is built from prepared `CommandChainPlan`,
`CommandIslandPlan`, and `ResourceRequirementManifest` data and emits
caller-owned C/Rust contract rows without rerunning planning, allocating
fallback workspace, creating upload handles, or changing cost-policy/dry-run
decisions. Generated diagnostics include top-level
`island_resource_contracts` for the executed soft-oracle path plus matching
objects in backend role previews. The current soft-oracle path has zero
hardware island contracts; Blitter2D-like/nemap previews expose
island-level GPU-read/write/upload/barrier/fallback/readback preconditions as
non-submit analysis data.

Island Resource Contract Drift Gate v1 locks that generated baseline with
`tools/fgfx_island_resource_contract_drift_check.py`. It keeps top-level
soft-oracle contracts at zero, applies contract/readiness floors to
Blitter2D-like/nemap, and enforces upload/barrier/readback/overflow
ceilings from `docs/FGFX_ISLAND_RESOURCE_CONTRACT.md`.

Backend Capability Rule Manifest v1 adds an analysis-only rule layer beside
prepared frame plans. It records one row per command with stable graph/pass/op
indices, planned outcome, native/soft support booleans, state-command marker,
primary blocker, and blocker bitmask. The builder replays state only to
classify blockers such as unsupported op, source/target format gap,
non-encodable state, resource gap, 3D state gap, material gap, vertex-layout
gap, validation failure, texture-feedback gap, or unavailable command-list
path. Generated diagnostics include top-level `capability_rules` for the
executed soft-oracle path plus matching objects in each backend role preview.
The existing boolean planner path remains unchanged and remains the execution
contract; capability rules explain decisions for audit and future hardware
selection.
Capability Rule Drift Gate v1 turns that manifest into a host-side regression
gate over generated `diagnostics.summary.json`: soft/Trace capability blockers
must stay at zero, candidate native-supported counts must not drop below the
documented floors, candidate blocker counts must stay under documented
ceilings, and rule/source overflow scenes must remain zero.

Backend Candidate Scorecard v1 is the decision-layer report above backend role
previews, chain readiness, resource requirements, and capability rules. It adds
`backend_candidate_scorecard` to `diagnostics.summary.json`, using raw metrics
and hard gates rather than weighted scores. The scorecard keeps `soft` as the
software oracle baseline,
keeps `trace` as a diagnostics-recorder baseline with zero submit candidates,
and compares only the current non-submit Blitter2D-like/nemap command
encoder scaffolds against the documented floor/ceiling policy. This remains a
host-side audit gate and does not select a backend or alter planner/render
behavior.

Backend Candidate Selection Preview v1 is the advisory choice layer above the
scorecard, dry-run encode, and abstract command-list summaries. It adds
`backend_candidate_selection` to `diagnostics.summary.json`, excludes `soft`
and `trace`, compares only the current non-submit Blitter2D-like/nemap
scaffolds, and uses deterministic raw-metric tie-breaks. A selected role means
"best current scaffold candidate for this scene's future-submit-shaped work",
not runtime backend selection and not real hardware submit.

Selected Candidate Execution Manifest v1 carries that same advisory choice
back into each generated per-scene diagnostic artifact as
`selected_execution_manifest`. The manifest records the selected role, candidate
reasons, excluded baseline roles, compact resource/fallback/workspace-budget
summaries, and the selected encode-adapter execution units that would form a
future handoff. It is
derived from `backend_previews` and remains a non-submit diagnostics artifact,
not an execution scheduler or backend selector.

Selected Execution Manifest Drift Gate v1 locks that handoff baseline with
`tools/fgfx_selected_execution_drift_check.py`. It validates selected
status/role counts, ready execution-unit floors, blocker/packet-pressure
ceilings, selected workspace-budget pressure/overflow, zero
real-submit/error/overflow entries, and consistency with Backend Candidate
Selection v1.

Future Submit Handoff Contract v1 defines `selected_execution_manifest` as the
canonical advisory handoff payload for a future executor and freezes the
pre-hardware scaffold boundary. It adds no new per-scene diagnostics layer and
does not add runtime backend selection, command submission, caps, vectors, or
golden output changes. The selected-execution drift checker reads the handoff
freeze table by default so soft/Trace stay excluded, Blitter2D-like/nemap
remain non-submit scaffolds, and selected real-submit/error/overflow counts
stay zero until a concrete hardware target evidence bundle is selected.

Backend-Neutral Cost Policy Interface v1 adds an advisory policy layer above
prepared command chains, islands, chain readiness, resource requirements, and
capability rules. The public C/Rust analysis structs carry conservative
integer ceilings for submit/context/target/resource/state/barrier/fallback and
command-capacity pressure plus booleans for missing upload handles, required
barriers, readback risk, and fallback bridge dependencies. Generated
diagnostics include top-level `cost_policy` for the executed soft-oracle path
and matching objects in each backend role preview. `soft` and `trace` are
blocked by role semantics, while Blitter2D-like/nemap accepted decisions
mean "policy candidate only"; no backend submit, pass ordering, planner
classification, caps, Trace runtime event, vector, or golden output changes.
Cost Policy Drift Gate v1 checks the generated `diagnostics.summary.json`
against the documented policy: top-level soft-oracle advisory decisions remain
exact, soft/Trace hardware acceptance remains zero, candidate accepted counts
use floors, blocker counts use ceilings, and all policy overflows remain zero.

Dry-Run Encode Contract v1 adds an analysis-only command-list-shaped readiness
layer after cost policy. The public C/Rust analysis structs classify each
prepared chain as `encoded`, `blocked`, or `skipped` using existing chain,
island, readiness, resource, capability, and cost-policy artifacts. Generated
diagnostics include top-level `dry_run_encode` for the executed soft-oracle
path and matching objects in each backend role preview. `soft` and `trace`
remain zero-encoded baselines; Blitter2D-like/nemap encoded rows mean
non-submit dry-run candidates only. No backend render, encode, submit, upload,
Trace runtime event, planner order, caps, vector, or golden output changes.
Dry-Run Encode Drift Gate v1 turns those generated reports into a host-side
regression gate: top-level dry-run counts stay exact, soft/Trace encoded
candidates stay zero, Blitter2D-like/nemap encoded counts use floors,
blocker counts use ceilings, and all dry-run overflows remain zero.

Abstract Command-List Manifest v1 adds an analysis-only packet-shape layer
after dry-run encode and island resource contracts. The public C/Rust analysis
structs emit one abstract list per island contract plus ordered packet rows for
target binding, resource/upload placeholders, barriers, fallback bridge markers,
readback blockers, and planned commands. A list is `ready` only when island
submit preconditions are satisfied and every native chain in that island has an
`encoded` dry-run row. These packets are backend-neutral markers only: no SDK
packet is emitted, no command buffer is mutated, no upload/fallback workspace is
allocated, and no hardware submit path is called. Generated diagnostics include
top-level `abstract_command_lists` and matching objects in each backend role
preview; Trace remains diagnostics-only and Blitter2D-like/nemap ready
lists remain non-submit future-submit readiness markers.
Abstract Command-List Drift Gate v1 turns those generated reports into a
host-side regression gate: top-level soft-oracle list/packet counts stay exact,
soft/Trace ready lists stay zero, Blitter2D-like/nemap ready counts use
floors, packet/blocker counts use ceilings, and all abstract list/packet
overflows remain zero.

Command-List Capacity Split Preview v1 adds an analysis-only split layer above
abstract command lists. The public C/Rust analysis structs evaluate a
backend-neutral capacity policy for total packets, command packets, barrier
packets, bind packets, fallback bridge packets, and estimated bytes. Ready
abstract lists remain ready split segments unless a capacity or source blocker
applies; blocked and skipped lists keep their status. The builder preserves
source packet order exactly, never duplicates or rewrites packets, and records
continuation rebind needs instead of inserting synthetic rebind packets.
Generated diagnostics include top-level `command_list_splits` and matching
objects in each backend role preview. This is diagnostic packet-shape pressure
only: it does not change planner order, abstract-list readiness, cost-policy,
dry-run, candidate selection, backend encode, or submit behavior.
Command-List Capacity Split Drift Gate v1 checks the generated
`diagnostics.summary.json` against the documented split policy: top-level
soft-oracle split segments stay zero, soft/Trace preview ready split segments
stay zero, candidate ready segment counts use floors, candidate
segment/blocker pressure uses ceilings, and all split overflows remain zero.

Abstract Encode Adapter Contract v1 adds an analysis-only adapter-walk contract
above abstract command lists and command-list capacity splits. The public C
analysis structs and Rust `AbstractEncodeAdapter` trait describe how a future
backend-specific adapter would consume split segments and packets for target
binds, resource binds, barriers, commands, fallback bridge markers, and
readback blockers. Ready split segments are walked in stable packet order;
blocked/skipped segments keep their status and do not invoke callbacks. This
does not replace the existing `fgfx_plan_encoder_t` / Rust `PlanEncoder`, which
continues to walk prepared frame plans. Generated diagnostics include top-level
`encode_adapter` and matching objects in each backend role preview. Soft and
Trace remain zero-accepted baselines; Blitter2D-like/nemap accepted rows
are non-submit abstract adapter walks only.
Abstract Encode Adapter Drift Gate v1 checks the generated
`diagnostics.summary.json` against the documented encode-adapter policy:
top-level soft-oracle adapter rows stay zero, soft/Trace accepted rows stay
zero, candidate accepted counts use floors, candidate item/blocker pressure
uses ceilings, and all encode-adapter overflows remain zero.

Fallback Placement Policy Preview v1 adds an analysis-only policy layer for
software-fallback chains after island resource contracts and abstract command
lists. The public C/Rust analysis structs report whether fallback stays
ordered direct, can be independently prerendered, can bridge back into a native
island, is cache-reuse eligible, or is blocked by missing bridge/workspace,
barrier, readback, resource-contract, abstract-list, or source-overflow
preconditions. Generated diagnostics include top-level `fallback_placement`
and matching objects in each backend role preview. The layer does not allocate
fallback surfaces, render fallback pixels, touch cache state, mutate command
buffers, change cost-policy/dry-run/selection decisions, or submit work.
Fallback Placement Drift Gate v1 checks the generated
`diagnostics.summary.json` against the documented fallback-placement policy:
top-level soft-oracle placement rows stay zero, soft/Trace preview placement
rows stay zero, candidate bridge/cache eligibility counts use floors,
candidate placement/blocker pressure uses ceilings, and all placement
overflows remain zero.

Fallback Workspace Budget Preview v1 adds an analysis-only budget layer above
fallback placement. The public C/Rust analysis structs report one budget item
per fallback placement row, copying graph/chain/island/pass/op ranges,
fallback kind, placement kind, bridge/cache/preserves-island flags, estimated
temporary bytes, and synthetic composite pressure. Ordered-direct placements
are skipped, blocked placements stay blocked, bridge/prerender/cache
candidates can fit under conservative temporary-byte and composite ceilings,
and tight-policy unit tests cover over-budget behavior. Generated diagnostics
include top-level `fallback_workspace_budget` and matching objects in each
backend role preview. The layer does not allocate fallback surfaces, touch
cache state, render fallback pixels, mutate command buffers, change
cost-policy/dry-run/selection decisions, or submit work.
Fallback Workspace Budget Drift Gate v1 checks the generated
`diagnostics.summary.json` against the documented workspace-budget policy:
top-level soft-oracle budget rows stay zero, soft/Trace preview budget rows
stay zero, candidate bridge/cache eligibility counts use floors, candidate
item/pressure/blocker/over-budget counts use ceilings, and all budget
overflows remain zero.

Planner/Frame-Graph Diagnostics Tightening v1 locks the diagnostic shape of
those existing fields. Trace plan summaries now carry dirty/tile/barrier/pass
plus fallback-surface and synthetic-composite overflow bits. C/Rust tests assert
concrete resource access, hazard, transition, and graph-barrier event fields,
aggregate graph stats, and typed `Unsupported`/`Overflow` outcomes. This is
still diagnostic contract work only; public APIs, vector schema, pass ordering,
and golden pixels remain unchanged.

Protocol Conformance / API Cleanup v1 aligns Rust public errors with the C
status contract. Clang/C keeps the existing `fgfx_status_t` ABI and numeric
values, while Rust exposes `FgfxStatus`, `FgfxError`, and `FgfxResult<T>`.
Public Rust APIs, backend traits, frame graph callbacks, and image decode
callbacks now return typed errors; tests assert status categories instead of
string messages. A Clang/C API contract test fixes representative
`Invalid`, `NoMem`, `Unsupported`, and `Overflow` public error paths.

Public API / FFI Follow-up Audit v1 tightens that contract without changing
the C ABI or freezing a Rust/C unsafe ABI. Rust public/runtime paths now use
explicit typed error constructors instead of heuristic message classification
where the status is known. `fgfx-ffi` remains a safe re-export placeholder, and
a host-side codegen audit CTest verifies generated vector scenes keep using
public DisplayList helpers rather than raw command construction.

Software Oracle / Fallback Intervention v1 pauses real hardware, SDK, submit,
and register-emulator work and tightens FGFX itself. The full software oracle
remains the correctness authority for render/vector/golden paths. Rust `Caps`
now carries `surface_formats`, `texture_formats`, and `blend_modes` helpers
aligned with the C `fgfx_caps_t` bit contract, and both planners use target
format, source texture format, blend, filter, layer, scratch/workspace, and
cache-key safety to choose native, independent prerender, ordered direct
software, or explicit `Unsupported`. Safe bounded 2D fallback can independently
prerender and composite; unsafe path/mask/affine cases, layers, 3D, readback
risk, and workspace shortage remain ordered direct software. Eight shared
vectors raise the committed golden corpus to 82 scenes.

Software Oracle Edge Closure v2 keeps small vectors as the correctness
contract and adds six more targeted scenes without extending public APIs or the
JSON schema. The added scenes cover affine blit under clip/opacity/transform
with straight and premultiplied alpha, layer format/blend interaction across
ARGB/RGB565/A8 resources, styled degenerate shapes, padded vertex streams with
non-zero attribute offsets, stencil/color-mask interlock, and lit material
draws under transform plus clip. Targeted C/Rust tests also assert planned
executor cache-store failure pixel equivalence and typed `Invalid` status for
vertex-layout/material contract failures. The committed golden corpus now
contains 88 scenes.

Software Oracle Vector Coverage v3 continues the same small-vector strategy
without adding renderer APIs, hardware submit, or schema fields. The added
scenes cover state restore through layer replay, source-boundary blits across
RGBA/RGB565/A8 resources, degenerate path/stroke layers, point/line stencil
read behavior, u32 indexed geometry under cull/transform state, and perspective
textured clipping with wrap/filter/depth-range state. The committed golden
corpus now contains 94 scenes.

Software Backend Completeness Closure v1 closes two semantic gaps in the
current software oracle instead of adding broad new feature areas. State pushes
may now legally wrap layer begin/end in the Rust planned path without replay
underflow, and both C/Rust point and line primitives share the same fragment
contract as triangles for stencil test, depth test, stencil update, depth
write, and color-write mask. Rust also exposes additive `DisplayList` helpers
for gradients, masks, blits, and direct vertex draws so generated vectors can
exercise public validation paths. Two focused vectors raise the committed
golden corpus to 96 scenes.

Software Oracle Feedback Coverage v1 extends the same small-vector oracle
strategy through multi-pass render-target feedback. The vector codegen now
emits existing state, gradient, mask, affine blit, and direct vertex commands
inside frame-graph passes through the public display-list helpers, rather than
special-casing only simple pass commands. Four focused vectors cover RGB565
offscreen blit feedback, A8 offscreen mask feedback, RGBA affine/layer replay
feedback, and 3D offscreen color produced under depth/stencil before being
sampled by a later textured draw. The committed golden corpus now contains
100 scenes.

Shape Fallback Oracle Closure v1 fixes the planned-executor contract for
rounded rectangles, per-corner rounded rectangles, ellipses, and styled shape
commands under limited backend capability. These shapes remain ordered direct
software instead of entering independent prerender/cache fallback, and targeted
C/Rust tests assert pixel equivalence, fallback stats, state restoration, layer
workspace use, and typed `NoMem` behavior when layer workspace is insufficient.
Two focused vectors cover shape fallback state-restore edges and styled shape
fallback inside layers. The committed golden corpus now contains 102 scenes.

OBJ Vector Adapter Sample v1 adds a host-side converter for small Wavefront OBJ
meshes without making OBJ a runtime FGFX dependency. The converter emits the
existing 3D vector schema by fan-triangulating polygon faces, fitting the mesh
into clip space, generating flat outward normals, and binding a simple solid
Lambert material. A truncated-icosahedron OBJ sample is committed as a converted
vector/golden contract. OBJ Vector Adapter Fixture v1 also adds the small source
OBJ under `tests/fixtures/obj/` and a host-tool CTest that regenerates a
temporary vector, checks the converter's geometry/material/light contract, and
runs all current codegen outputs against it. The fixture validates the
asset-adapter path without turning OBJ loading into FGFX runtime behavior. The
committed golden corpus remains 103 scenes.

Software Oracle Vector Coverage v4 continues the small-vector strategy with
three 2D and three 3D scenes: transform reset inside layered state stacks,
line/stroke clipping under opacity and transform, mask/gradient state-stack
interactions, mixed vertex-array material attributes, alpha/depth material
blending, and material point/line/triangle draws inside a 3D layer. The
committed golden corpus now contains 109 scenes.

Software Oracle Vector Coverage v5 continues the same small-vector strategy
with three more 2D and three more 3D edge scenes: empty and negative clip
bounds, nested layer alpha/blend precision, path/stroke miter behavior under
transform, vertex-array material defaults, mesh transform/cull/depth edges, and
3D multipass material/layer feedback. The committed golden corpus now contains
115 scenes.

Software Oracle Vector Coverage v6 keeps the same small-vector strategy and
targets the thinnest remaining current-protocol combinations: line/stroke
transform reset behavior, A8 glyph-like masks inside layer/state replay, shape
render-target feedback, textured vertex-array material streams, mesh/material
stencil-alpha interlock, and render-target vertex-array material feedback. The
committed golden corpus now contains 121 scenes.

Software Oracle Vector Coverage v7 continues the small-vector strategy with
three 2D and three 3D scenes for multipass line/path/stroke feedback, A8 stroke
mask render-target feedback, RGB565 stroke affine layer feedback, indexed
vertex-array material depth/cull behavior, normal-matrix alpha layer material
draws, and multipass stencil texture feedback. The committed golden corpus now
contains 127 scenes.

Matrix-Guided Software Oracle Coverage v1 follows the generated conformance
matrix rather than adding broad coverage blindly. It adds three 2D
layer/resource/frame-graph feedback scenes and three 3D
resource/material/frame-graph feedback scenes, raising the committed golden
corpus to 133 scenes.

Matrix-Guided Software Oracle Coverage v2 continues that matrix-guided path.
It adds three more 2D state/resource/layer feedback scenes and three more 3D
resource/material/frame-graph feedback scenes, raising the committed golden
corpus to 139 scenes.

Matrix-Guided Software Oracle Coverage v3 adds the next focused matrix-guided
layer. It adds three more 2D layer/resource/state/frame-graph feedback scenes
and three more 3D resource/material/frame-graph feedback scenes, raising the
committed golden corpus to 145 scenes.

Matrix-Guided Software Oracle Coverage v4 continues the same matrix-guided
route. It adds three more 2D resource/state/layer/frame-graph feedback scenes
and three more 3D texture/material/mesh/frame-graph feedback scenes, raising
the committed golden corpus to 151 scenes.

Matrix-Guided Software Oracle Coverage v5 continues the same current-only
software-oracle route. It adds three more 2D state/resource/layer/frame-graph
feedback scenes and three more 3D resource/material/frame-graph feedback
scenes, raising the committed golden corpus to 157 scenes without changing
runtime APIs, backend caps, planner behavior, Trace schema, or hardware scope.

Matrix-Guided Software Oracle Coverage v6 keeps the same bounded route and
focuses on the current thinnest 2D intersections. It adds six more
state/resource/layer/frame-graph feedback scenes for RGB565 layer
clip/opacity feedback, A8 nested-layer masks, state-stack affine resource
feedback, path/resource masks, mixed-format edge sampling, and opacity restore
layer feedback, raising the committed golden corpus to 163 scenes without
changing runtime APIs, backend caps, planner behavior, Trace schema, or
hardware scope.

Matrix-Guided Software Oracle Coverage v7 rebalances the bounded route toward
3D resource/material/frame-graph feedback. It adds six compact two-pass
software-oracle scenes for RGB565 indexed mesh feedback, interleaved
vertex-array layer feedback, normal-matrix/cull feedback, stencil/color-mask
material feedback, sampler wrap/bilinear feedback, and vertex-array-to-mesh
depth-layer feedback, raising the committed golden corpus to 169 scenes
without changing runtime APIs, backend caps, planner behavior, Trace schema, or
hardware scope.

Software Oracle Coverage Convergence Gate v1 codifies the post-v7 corpus as the
current bounded software-oracle baseline. The 169-scene corpus is considered
balanced enough for the current scope (`fgfx-2d` 80, `fgfx-3d` 89), capability
groups are covered but not exhaustive, and future vector additions require a
named trigger: new command/schema/API surface, renderer regression coverage,
selected hardware backend capability boundary, or a matrix group falling below
policy after refactor. The gate is documentation plus host-side drift checking
only and does not add scenes, APIs, backend caps, planner behavior, Trace schema,
golden pixel changes, or hardware submit work.

Hardware Target Selection Gate v1 records that no concrete chip/IP target is
selected yet. It freezes the current Blitter2D-like and nemap
hardware-shaped encoders as validation scaffolds, requires all current backend
rows to keep `Real submit = no`, and lists the evidence required before target
specific caps, SDK bindings, register emulators, submit/wait/fence/cache hooks,
or backend capability expansion can be introduced. This gate is documentation
plus host-side drift checking only and does not change runtime APIs, backend
caps, planner behavior, rendering, vectors, golden artifacts, or hardware scope.

Fallback Diagnostics Ergonomics v1 does not add golden scenes and tightens the
diagnostic artifact contract. Trace plan summaries now use named overflow flag
bits, pass-begin events classify native, software, unsupported, ordered direct
software, independent prerender, and layer fallback outcomes, and fallback
surface events expose cache hint plus stable cache-key bits. C/Rust tests also
assert synthetic composite fields and executor stats for cache hit/miss/store
failure, downgrade, unsupported, and layer workspace paths.

Diagnostic Artifact Ergonomics v1 also does not add golden scenes; it adds
generated C/Rust diagnostics JSON beside the golden check output. The C and
Rust vector dump tools now accept `--diag-json` for a selected scene and
`--diag-dir` for bulk dumps. `fgfx_golden.py check-all --diag` writes
`build/golden-check/diagnostics.compare.json` after normalized comparison, so
trace event order, plan stats, costs, barrier fields, and fallback data can be
audited without making diagnostics part of the committed pixel baseline.

Diagnostic Compare Ergonomics v1 keeps the same generated diagnostics contract
but makes the artifacts easier to audit. `check-all --diag` now also writes
`build/golden-check/diagnostics.summary.json` with per-scene target metadata,
plan stats, graph stats, event counts, event-kind counts, schedule/chain
summaries, and normalized hashes.
If normalized C/Rust diagnostics diverge, it writes
`build/golden-check/diagnostics.diff.json` with deterministic field-level
differences before failing. A host-tool CTest covers the diagnostics helper
normalization, validation, summary, and diff behavior.

Diagnostic Trace Ergonomics v2 keeps the 151-scene pixel corpus unchanged and
tightens the generated diagnostics audit surface. Resource access, hazard, and
transition trace flags now use named C/Rust constants with non-overlapping
resource-transition bitfields for anonymous, desired access, and completed
access data. Generated diagnostics JSON still uses the same top-level schema,
but each event now carries decoded kind/pass/outcome/fallback/barrier/backend
names plus a `flags_decoded` object. `diagnostics.summary.json` now includes
aggregate profile, event-kind, flag, plan-stat, graph-stat, fallback, hazard,
overflow, and max-event-count totals, while `diagnostics.diff.json` includes
event index/kind/pass/op context for mismatches. Diagnostics remain generated
audit artifacts under `build/golden-check/`, not committed golden baselines.

Backend-Neutral Planner/Fallback Contract v1 does not add golden scenes or
hardware work. It locks the current planner contract with C/Rust table-driven
tests for safe bounded 2D independent fallback, cache hints, stable resource
keys, synthetic composites, no-composite downgrade, unsafe state, shape, 3D,
and fallback-surface/composite capacity overflow. Blitter2D and nemap
encoders remain frozen validation scaffolds; this work only strengthens the
backend-neutral planner and fallback semantics.

Backend-Neutral Planner/Fallback Contract v2 keeps bounded 2D fallback
classification conservative when the current 2D state is not default.
`GradientRect`, `MaskBlend`, `FillPath`, `StrokePath`, and `BlitAffine`
`SrcOver`/`Add` can stay independent only under the target clip, identity
transform, and full opacity. If clip, opacity, or transform is active, C/Rust
planner tests now require ordered direct software with zero fallback surfaces
and zero synthetic composites, and planned executor tests assert pixel
equivalence against the full software oracle.

Conformance Profiles v1 keeps profiles host-side and backend-neutral. The
shared vector corpus now uses only `fgfx-2d` and `fgfx-3d` as top-level vector
profiles, while `tools/fgfx_profile_check.py` derives non-exclusive coverage
tiers for 2D core, 2D advanced, 3D core, 3D resource/material, and frame-graph
feedback. The derived tiers are documented in
`docs/FGFX_CONFORMANCE_PROFILES.md` and in the generated vector catalog. They
are coverage/audit groupings, not a new runtime ABI or Rust API.

Conformance Profile Matrix v1 extends the same host-side tooling with
capability group counts and a generated `docs/FGFX_CONFORMANCE_MATRIX.md`.
The matrix groups coverage by 2D state, raster, resources, layers, 3D
primitives, depth/stencil, resources/materials, and frame-graph feedback. It
guides future vector review and does not describe native hardware support.

Matrix-Guided Software Oracle Coverage v1 uses that matrix to target thin
coverage groups without changing the runtime API. It adds six focused 2D/3D
software-oracle vectors for layer/resource stack feedback, A8/RGB565
mask/layer feedback, affine resource feedback, vertex-array texture feedback,
mesh material normal-matrix feedback, and stencil/material texture feedback.
Matrix-Guided Software Oracle Coverage v2 adds the next focused layer of
matrix-guided software-oracle coverage for 2D state/layer/resource reset
feedback, mask/gradient format feedback, path/shape affine feedback stacks,
vertex-array material layer feedback, mesh stencil/normal feedback, and
multipass texture alpha/depth feedback.
Matrix-Guided Software Oracle Coverage v3 continues the same route with
2D layer/mask affine clip feedback, RGB565/A8 layer state feedback,
path/stroke/resource layer feedback, RGB565-textured vertex-array layer
feedback, alpha/stencil mesh layer feedback, and vertex-array-to-mesh
multipass feedback.
Matrix-Guided Software Oracle Coverage v4 adds resource-atlas layer feedback,
nested-layer mask reset feedback, RGB565 path/shape affine feedback,
texture-atlas vertex-array depth feedback, textured normal-matrix mesh
feedback, and stencil/alpha mesh feedback.
Matrix-Guided Software Oracle Coverage v5 adds nested 2D
layer/resource/state feedback plus 3D vertex-array texture/stencil,
normal-matrix texture, and RGB565 material/depth feedback.
Matrix-Guided Software Oracle Coverage v6 adds six bounded 2D
layer/state/resource/frame-graph feedback scenes for RGB565/A8 formats,
state-stack affine replay, path/resource masks, mixed-format edge sampling,
and opacity restore behavior.
Matrix-Guided Software Oracle Coverage v7 adds six bounded 3D
resource/material/frame-graph feedback scenes for RGB565 indexed meshes,
interleaved vertex arrays, normal-matrix/cull, stencil/color masks,
sampler wrap/bilinear filtering, and vertex-array-to-mesh feedback.
Software Oracle Coverage Convergence Gate v1 freezes the post-v7 169-scene
corpus as the current bounded baseline for this scope and gates future vector
growth on named triggers documented in
`docs/FGFX_SOFTWARE_ORACLE_COVERAGE_CONVERGENCE.md`.
```

## Roadmap Snapshot

The current execution direction is still aligned with the original goal:
`fgfx` is an embedded graphics protocol stack that can replace ad-hoc
OpenGL-style assumptions on small systems, while still allowing capable
hardware backends to accelerate the parts they actually support.

The immediate baseline is:

```text
current correctness baseline:
  local protocol stack baseline committed on main
  local main contains unpushed baseline and API/FFI contract audit commits
  Clang/C and Rust software oracles
  C/Rust implementation behavior aligned by shared vectors and golden gate
  Rust typed error/status model aligned with C fgfx_status_t
  Public API / FFI follow-up audit v1 keeps C ABI unchanged and fgfx-ffi safe
  backend format/blend capability contract aligned across C and Rust
  planned fallback intervention rules covered by C/Rust contract tests
  software backend completeness closure v1 covered by shared 2D/3D vectors
  render-target feedback coverage covered by shared 2D/3D vectors
  shape fallback oracle closure covered by shared 2D vectors
  OBJ adapter sample covered by a shared 3D vector
  OBJ source fixture covered by a host-tool converter/codegen CTest
  software oracle vector coverage v4 covered by shared 2D/3D vectors
  software oracle vector coverage v5 covered by shared 2D/3D vectors
  software oracle vector coverage v6 covered by shared 2D/3D vectors
  software oracle vector coverage v7 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v1 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v2 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v3 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v4 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v5 covered by shared 2D/3D vectors
  matrix-guided software oracle coverage v6 covered by shared 2D vectors
  matrix-guided software oracle coverage v7 covered by shared 3D vectors
  software-oracle coverage convergence gate covered by a host CTest
  hardware target selection gate covered by a host CTest
  generated vector catalog covers every committed shared vector scene
  host-side conformance profiles cover all committed shared vector scenes
  host-side conformance matrix covers tier/capability group counts
  fallback diagnostics ergonomics covered by C/Rust trace and stats tests
  diagnostic artifact dumps covered by C/Rust normalized check-all --diag
  diagnostic compare summaries and mismatch diffs covered by a host-tool CTest
  diagnostic trace decoded flags, aggregate summaries, and event-context diffs
  covered by C/Rust trace tests and the host diagnostics helper CTest
  schedule diagnostics covered by generated C/Rust check-all --diag artifacts
  command-chain/island diagnostics covered by generated C/Rust check-all --diag artifacts
  backend role preview diagnostics covered by generated C/Rust check-all --diag artifacts
  resource requirement manifests covered by C/Rust unit tests and generated check-all --diag artifacts
  island resource contracts covered by C/Rust unit tests and generated check-all --diag artifacts
  backend capability rules covered by C/Rust unit tests, generated check-all --diag artifacts, and host diagnostics/drift CTests
  backend candidate scorecard covered by generated check-all --diag summary and host checker tests
  backend candidate selection covered by generated check-all --diag summary and host checker tests
  selected candidate execution manifest covered by generated check-all --diag artifacts and host drift CTest
  future submit handoff contract covered by the selected-execution host drift CTest
  backend-neutral cost policy covered by C/Rust unit tests, generated check-all --diag artifacts, and host drift CTest
  dry-run encode contract covered by C/Rust unit tests and generated check-all --diag artifacts
  abstract command-list manifest covered by C/Rust unit tests, generated check-all --diag artifacts, and host drift CTest
  abstract encode adapter contract covered by C/Rust unit tests, generated check-all --diag artifacts, and host drift CTest
  fallback placement policy preview covered by C/Rust unit tests, generated check-all --diag artifacts, and host drift CTest
  fallback workspace budget preview covered by C/Rust unit tests, generated check-all --diag artifacts, and host drift CTest
  backend-neutral planner/fallback contract covered by C/Rust table tests
  backend-neutral stateful fallback downgrade covered by C/Rust executor tests
  169 committed golden scenes
  C 35/35, Rust workspace 334 tests, check-all 169 scenes
  check-all --diag 169 normalized diagnostic artifacts
  check-all --diag schedule summary: 56 graph scenes, 65 dependency edges,
  115 schedule steps, zero overflow/cycle scenes
  check-all --diag command-chain summary: 169 scenes, 228 software-oracle
  chains, 56 graph-chain scenes, zero chain/source-plan overflow scenes
  check-all --diag command-island summary: 169 scenes, zero hardware islands
  in the current soft-oracle dump path
  check-all --diag backend-role-preview summary: 169 previews per current role;
  Trace is diagnostics-only, hardware-candidate scoring excludes it by default,
  zero preview errors/overflows/real-submit entries
  check-all --diag chain-readiness summary: 169 scenes, 228 software-oracle
  readiness items, 56 future GPU-read/upload-handle requirements, zero
  top-level submit candidates, zero readiness/source overflow scenes
  check-all --diag resource-requirement summary: 169 scenes, 130 top-level
  soft-oracle manifest items, 65 GPU-read resources, 65 future upload-handle
  requirements, 56 graph manifest scenes, zero requirement overflow scenes
  check-all --diag island-resource-contract summary: 169 scenes, zero
  top-level soft-oracle hardware island contracts, 130 unassigned
  soft-oracle requirements, 56 graph contract scenes, zero
  contract/requirement/source overflow scenes; backend previews report 235
  Blitter2D-like contracts and 237 nemap contracts, with 212
  submit-precondition-satisfied contracts in each candidate role
  check-all --diag island-resource-contract drift gate: top-level counts
  exact, soft/Trace real-submit entries zero, Blitter2D-like/nemap
  contract/readiness floors and blocker ceilings enforced from docs
  check-all --diag capability-rule summary: 169 scenes, 1160 top-level
  soft-oracle rules, 1160 native/soft-supported rules, 434 state-command
  rules, zero rule/source-pass overflow scenes
  check-all --diag backend capability-rule preview summary: 1160 rules per
  role; soft/Trace have zero blockers, Blitter2D-like has 500 native-supported
  rules, nemap has 545 native-supported rules, all with zero rule overflow
  check-all --diag cost-policy summary: 169 scenes, 228 top-level advisory
  decisions, zero soft-oracle accepted decisions, 56 missing-upload-handle
  blockers, zero policy overflow scenes; backend previews report 212 accepted
  Blitter2D-like decisions and 208 accepted nemap decisions as non-submit
  policy candidates
  check-all --diag cost-policy drift gate: top-level counts exact, soft/Trace
  accepted decisions zero, Blitter2D-like/nemap accepted floors and blocker
  ceilings enforced from docs
  check-all --diag dry-run encode summary: soft/Trace zero-encoded baselines,
  228 top-level soft-oracle items, zero encoded soft-oracle candidates,
  Blitter2D-like/nemap command-list-shaped candidates reported as
  non-submit diagnostics (212/208 encoded respectively), zero dry-run overflow
  scenes, zero real-submit entries
  check-all --diag dry-run encode drift gate: top-level counts exact,
  soft/Trace encoded candidates zero, Blitter2D-like/nemap encoded floors
  and blocker ceilings enforced from docs
  check-all --diag abstract-command-list summary: zero top-level soft-oracle
  lists, 228 skipped Trace lists, 211 ready Blitter2D-like lists, 208 ready
  nemap lists, zero packet/list overflow scenes, zero real-submit entries
  check-all --diag abstract-command-list drift gate: top-level counts exact,
  soft/Trace ready lists zero, Blitter2D-like/nemap ready floors and
  packet/blocker ceilings enforced from docs
  check-all --diag encode-adapter summary: zero top-level soft-oracle accepted
  rows, 228 skipped Trace rows, 211 accepted Blitter2D-like adapter rows, 208
  accepted nemap adapter rows, zero adapter/report overflow scenes, zero
  real-submit entries
  check-all --diag encode-adapter drift gate: top-level counts exact,
  soft/Trace accepted rows zero, Blitter2D-like/nemap accepted floors and
  blocker ceilings enforced from docs
  check-all --diag fallback-placement summary: zero top-level soft-oracle,
  soft-preview, and Trace-preview placement rows; Blitter2D-like/nemap
  report 296/262 fallback placements, 260/242 ordered-direct rows, and zero
  placement overflow scenes
  check-all --diag fallback-placement drift gate: top-level counts exact,
  soft/Trace placement rows zero, Blitter2D-like/nemap bridge/cache floors
  and placement/blocker ceilings enforced from docs
  check-all --diag fallback-workspace-budget summary: zero top-level
  soft-oracle, soft-preview, and Trace-preview budget rows; Blitter2D-like
  reports 296 rows with 260 skipped, 36 blocked, one bridge/cache candidate,
  144 estimated temporary bytes, and one synthetic composite; nemap
  reports 262 rows with 242 skipped and 20 blocked; zero budget overflow scenes
  check-all --diag fallback-workspace-budget drift gate: top-level counts
  exact, soft/Trace budget rows zero, Blitter2D-like/nemap bridge/cache
  floors and pressure/blocker/over-budget ceilings enforced from docs
  check-all --diag capability-rule drift gate: top-level counts exact,
  soft/Trace blockers zero, Blitter2D-like/nemap native-supported floors
  and blocker ceilings enforced from docs
  check-all --diag backend-candidate scorecard summary: raw metrics only,
  soft/Trace excluded from hardware-candidate scoring, Blitter2D-like/nemap
  checked against documented current floor/ceiling policy, zero preview errors,
  zero preview overflows, zero real-submit entries, zero Trace submit candidates
  check-all --diag backend-candidate selection summary: 168 selected scenes,
  148 nemap advisory choices, 20 Blitter2D-like advisory choices, one
  blocked scene, zero selected real-submit/error/overflow entries
  check-all --diag selected-execution manifest summary: 168 selected scenes,
  212 selected execution units, 212 ready-for-future-submit units, zero
  selected real-submit/error/overflow entries
  check-all artifacts under build/golden-check/
  display-list, resource, planner, frame graph, and diagnostic paths in place
  planner/frame-graph diagnostics tightened with field-level C/Rust trace and
  stats assertions
  planner policy/report stages split into named C and Rust source slices and
  guarded by the planner source-layout CTest
  backend role/caps/estimate contact isolated behind C/Rust planner backend
  view boundaries

current hardware boundary:
  no concrete chip/IP target is selected
  hardware target selection gate is in place
  Trace diagnostics exists
  DMA2D-like blitter encoder exists
  NemaGFX-like 2D command-list encoder exists
  no backend is allowed to claim support for semantics it cannot encode
  these hardware-shaped encoders are frozen validation scaffolds only
  future submit handoff is defined by selected_execution_manifest only
  no new horizontal diagnostics scaffold layers are planned before target selection
  no further Blitter2D or nemap implementation/hardening happens until a
  concrete chip/IP target is selected
  no real hardware submit, SDK dependency, or register emulator is active yet
```

Pre-target freeze state:

```text
hardware-shaped backend work:
  Blitter2D and nemap encoders remain in the tree as historical validation
  scaffolds and baseline tests
  no new capability hardening, SDK binding, submit path, register emulator, or
  chip-specific caps are added before a concrete target chip/IP is chosen
  the hardware target selection gate must be updated in the same change that
  selects a target
  future backend work should start from that target's documented capabilities
  and then revalidate against the software oracle and shared vectors
```

After target selection:

```text
hardware command encoders:
  mature DMA2D-like, nemap, Dave2D-like, Vivante/Mali-style paths as
  separate backends with explicit caps and fallback behavior

register-level emulators:
  let the same code that writes registers or command buffers run against a
  deterministic simulated device on PC

platform integration:
  add real cache maintenance, fence/wait, IRQ/display sync, and memory-window
  hooks only behind platform-specific backend layers

optimization:
  use planner cost, dirty/tile regions, resource state, fallback cache, and
  frame graph dependencies to reduce submissions, bandwidth, temporary memory,
  and whole-frame fallback
```

Final target:

```text
FGFX should be a small, portable graphics protocol stack with:
  - a complete software correctness backend;
  - strict generated conformance vectors and golden artifacts;
  - explicit 2D/3D/resource/frame-graph profiles;
  - planner-visible backend capability, cost, fallback, and barrier decisions;
  - hardware backends that accelerate only what they can prove correct;
  - PC-side emulators and real platform backends validated against the same
    software oracle.
```

The default render path still uses the soft correctness backend, but explicit
planner and encoder tests can target Trace, the generic blitter backend, or the
nemap command-list backend. The backend/capability interfaces are kept
explicit so NemaGFX, DMA2D, Dave2D, Vivante, and Mali backends can be added
without redesigning the core model.

## Small Hardware Backends

Not all acceleration backends are full GPUs.  Some are DMA or 2D blitter blocks
with a narrow operation set.

`fgfx` should treat these as valuable backends:

```text
DMA2D / ChromART class
  fill, copy, color conversion, alpha blend, A4/A8 glyph mask blend

Dave2D class
  2D raster operations, gradients, masks, paths depending on IP version

NemaGFX class
  command lists, textured blits, transforms, vector paths, stencil resources

NemaP class
  programmable command stream and richer composition paths
```

A small backend can be preferred over a large GPU when the operation is tiny or
when waking the large GPU would waste power.

## Backend Contract

Each hardware backend should implement:

```text
probe()
get_caps()
validate_surface()
estimate_op()
plan_op()
prepare_resources()
encode_op()
submit()
wait()
signal()
flush_cache()
invalidate_cache()
get_fence()
```

The backend decides how to encode its own commands.  The planner decides how to
split the frame and which backend path to use.

Backends may return:

```text
Supported
SupportedWithConversion
SupportedWithDecomposition
RequiresSoftwarePrerender
RequiresBarrier
RequiresReadback
Unsupported
```

Backends should also declare their command model:

```text
immediate
queued_blit_ops
linear_command_list
linked_command_lists
circular_command_buffer
kernel_or_userspace_submit
```

This lets the planner decide whether to batch many operations or keep them as
small independent submissions.

## Clang/C and Rust Implementations

`fgfx` intentionally supports both Clang/C and Rust implementations.

The Clang/C implementation should be:

- the smallest portability baseline;
- easy to embed in NuttX, RTOS, bootloaders, and vendor SDK projects;
- ABI-stable enough for C applications and existing graphics libraries.

The Rust implementation should explore:

- stronger type safety for resources, lifetimes, and command ownership;
- safer backend boundaries;
- safer temporary allocation and synchronization;
- optional `no_std` operation;
- higher-level planner experimentation.

The two implementations should share the same concepts and test vectors even
when their internal code is different.

## Backend Families

Initial target backend families:

```text
soft        reference software renderer
nemap        Think Silicon NemaGFX / NemaP / NemaDC
dave2d      Renesas Dave2D
vivante     Vivante GC355 2D path and related 3D-capable families where useful
mali        Arm Mali class 3D GPU path, long-term
```

Not every backend needs to support every operation.  The value of `fgfx` is
that the planner can combine capabilities without forcing every backend to be
identical.

## Lessons Incorporated

From LVGL, `fgfx` should take:

```text
draw tasks with explicit bounds and clips
backend evaluation before dispatch
dirty area collection and merging
dependency checks based on overlap
tile rendering under memory limits
software renderer as the correctness baseline
small reusable caches
```

From TouchGFX, `fgfx` should take:

```text
explicit frame lifecycle
framebuffer ownership and swap policy
VSYNC/front-porch synchronization
DMA queue and blit capability model
NemaGFX command-list resource setup
cache maintenance around CPU/GPU/display transitions
external Flash/PSRAM memory placement
font and compressed resource caches
```

What `fgfx` should improve beyond both:

```text
global frame planner instead of only per-task dispatch
multi-backend islands inside one frame
explicit cost model instead of a single preference score
policy profiles for memory, latency, throughput, power, and quality
backend-neutral command-list abstraction
Clang/C and Rust implementations sharing test vectors
```

## First Milestones

1. Define display list types, formats, surfaces, transforms, 2D ops, 3D ops,
   and blend/depth state.
2. Implement Clang/C and Rust soft correctness backends.
3. Add shared vector tests for 2D and 3D software output.  Initial JSON
   codegen is in place for Clang/C and Rust.
4. Implement dirty region collection, merging, and tile splitting.  The v1
   conservative planner is in place.
5. Implement resource ownership states and cache/barrier transitions.
6. Implement planner decisions for native, decomposed, and software fallback
   paths.
7. Add one small hardware backend and use it to validate the capability and
   fallback model.
8. Add one command-list backend and use it to validate hardware islands.

## Design Principle

Correctness belongs to `fgfx-core` and `fgfx-backend-soft`.
Performance belongs to the hardware backends.
Choosing the cheapest correct path belongs to `fgfx-planner`.
