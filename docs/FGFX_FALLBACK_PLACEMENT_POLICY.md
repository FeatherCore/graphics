# FGFX Fallback Placement Policy Preview

Version: `v1`
Status: current analysis contract

This document defines the current fallback placement preview. It is an
analysis-only layer above command chains, command islands, resource
requirements, island resource contracts, and abstract command-list manifests.
It does not change planner decisions, pass order, rendering, caps, Trace
runtime events, vectors, golden pixels, cost-policy decisions, dry-run encode
decisions, candidate selection, submit behavior, or hardware target selection.

中文：本文定义当前 fallback placement preview，用来解释软件兜底是否必须 ordered
direct、是否可独立 prerender、是否能桥接回 hardware island、是否具备 cache reuse
条件，或被哪些前置条件阻塞。它不会改变 planner、pass 顺序、渲染、caps、Trace runtime
event、vector、golden pixel、cost/dry-run/selection 决策、submit 或硬件目标选择。

## Scope

Fallback Placement Policy Preview v1 answers one question per software-fallback
chain:

> Can this fallback remain ordered direct, be independently prerendered, bridge
> back into a hardware island, become cache-reuse eligible, or is it blocked by
> missing preconditions?

The builder consumes already prepared artifacts:

- `FramePlan`
- `CommandChainPlan`
- `CommandIslandPlan`
- `ResourceRequirementManifest`
- `CommandIslandResourceContractPlan`
- `AbstractCommandListManifest`

It emits placement rows only for software-fallback chains. Non-fallback chains
are counted but not emitted. Rows are advisory markers only: no fallback
surface is allocated, no fallback pixels are rendered, no cache is touched, no
command buffer is mutated, and no backend encode/submit path is called.

## Placement Vocabulary

| Placement kind | Meaning |
| --- | --- |
| `none` | No placement decision was emitted. |
| `ordered_direct` | The fallback must remain ordered direct software and does not preserve a native island. |
| `independent_prerender` | The fallback can be prerendered independently but does not currently preserve the island as a bridge. |
| `bridged_prerender` | The fallback has matching virtual surface/composite metadata and the surrounding island/list preconditions allow it to preserve the hardware run. |
| `cache_reuse_candidate` | The fallback has stable cache metadata and may be cache-reuse eligible in a future execution policy. |
| `blocked` | The fallback has explicit blockers that prevent the stronger placement kind. |

## Blockers

| Blocker | Meaning |
| --- | --- |
| `role_excluded` | The source role is a baseline path such as `soft` or `trace`. |
| `not_software_fallback` | The chain is not a software-fallback chain. |
| `ordered_dependency` | Semantic ordering requires direct software placement. |
| `readback_required` | The fallback would require readback and cannot preserve a hardware island. |
| `missing_fallback_surface` | No matching virtual fallback surface is available. |
| `missing_synthetic_composite` | No matching synthetic composite is available. |
| `bridge_target_mismatch` | Bridge metadata exists but does not match the following native target. |
| `workspace_capacity` | Fallback workspace or metadata capacity overflowed. |
| `barrier_required` | Barrier/cache/ownership work blocks the stronger placement. |
| `resource_contract_blocker` | Island resource contract blockers are present. |
| `abstract_list_not_ready` | The corresponding abstract command list is not ready for future submit. |
| `source_plan_overflow` | A source analysis artifact overflowed. |
| `placement_capacity_overflow` | Caller-owned placement storage was too small. |

## Diagnostics

Generated diagnostics include top-level `fallback_placement` for the executed
soft-oracle path and `backend_previews[*].fallback_placement` for each current
backend role preview. The generated summary includes aggregate
`fallback_placement_stat_totals`, overflow scene lists, per-role totals, and
raw scorecard/selection fields.

Current 169-scene baseline:

| Scope | Placements | Ordered direct | Bridged | Blocked | Bridgeable | Pre-renderable | Cacheable | Barrier blockers | Resource-contract blockers | Abstract-list blockers | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| top-level soft-oracle path | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `soft` preview | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` preview | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` preview | 296 | 260 | 0 | 36 | 1 | 1 | 1 | 217 | 1 | 1 | 0 |
| `nema` preview | 262 | 242 | 0 | 20 | 0 | 0 | 0 | 201 | 0 | 0 | 0 |

The following tables are the drift policy consumed by
`tools/fgfx_fallback_placement_drift_check.py`. Top-level counts are exact.
`soft`/`trace` role counts are exact. Candidate bridge/cache eligibility counts
are floors; candidate placement pressure, blocker, and overflow counts are
ceilings.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with fallback-placement diagnostics | 169 |
| Placements | 0 |
| Non-fallback chains | 228 |
| Ordered direct | 0 |
| Independent prerender | 0 |
| Bridged prerender | 0 |
| Cache reuse candidate | 0 |
| Blocked | 0 |
| Bridgeable | 0 |
| Pre-renderable | 0 |
| Cacheable | 0 |
| Preserves island | 0 |
| Estimated temporary bytes | 0 |
| Synthetic composites | 0 |
| Role excluded | 0 |
| Not software fallback | 0 |
| Ordered dependency | 0 |
| Readback required | 0 |
| Missing fallback surface | 0 |
| Missing synthetic composite | 0 |
| Bridge target mismatch | 0 |
| Workspace capacity | 0 |
| Barrier required | 0 |
| Resource-contract blocker | 0 |
| Abstract-list not-ready | 0 |
| Source-plan overflow | 0 |
| Placement capacity overflow | 0 |
| Overflow scenes | 0 |

Backend role preview fallback-placement policy:

| Role | Placements ceiling | Ordered direct ceiling | Blocked ceiling | Bridgeable floor | Pre-renderable floor | Cacheable floor | Preserves-island floor | Barrier ceiling | Resource-contract ceiling | Abstract-list-not-ready ceiling | Readback ceiling | Placement overflow ceiling | Source overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 296 | 260 | 36 | 1 | 1 | 1 | 1 | 217 | 1 | 1 | 0 | 0 | 0 |
| `nema` | 262 | 242 | 20 | 0 | 0 | 0 | 0 | 201 | 0 | 0 | 0 | 0 | 0 |

The top-level soft-oracle path has no hardware islands and therefore no
placement rows. Trace remains diagnostics-only and is not a hardware-candidate
placement path. Blitter2D-like and Nema-like rows are non-submit scaffold
analysis only.

## Relationship To Adjacent Layers

Command Island Stitch Preview v1 tells whether native chains can remain one
island across independent fallback metadata. Island Resource Contract v1 and
Abstract Command-List Manifest v1 tell whether the island has resource/barrier
and future-submit preconditions satisfied. Fallback Placement Policy Preview v1
combines those views for software fallback chains and explains whether a
future scheduler could preserve the native run around them.
Command-List Capacity Split Preview v1 runs after abstract-list generation and
reports capacity-driven segment pressure without changing fallback placement
decisions.
Fallback Workspace Budget Preview v1 consumes the placement rows from this
layer and reports temporary-byte and synthetic-composite pressure for future
prerender, bridge, and cache-reuse candidates. It does not change the
placement kind, allocate workspace, render fallback pixels, or touch cache
state.

Backend Candidate Scorecard v1 and Backend Candidate Selection Preview v1 carry
fallback-placement raw counts as diagnostics inputs, but v1 does not change the
existing gates, selected-role policy, runtime backend choice, or submit scope.
Selected Candidate Execution Manifest v1 copies the selected role's fallback
summary and placement rows into each per-scene diagnostic handoff manifest for
audit. It does not schedule prerenders, allocate fallback surfaces, or change
fallback placement policy.

## Legal Updates

Fallback placement changes are legitimate when the same change intentionally
updates one of these inputs:

- fallback kind classification
- fallback surface or synthetic composite metadata
- command island stitching
- resource requirement or island contract blockers
- abstract command-list readiness
- planner bug fixes that deliberately change fallback output
- concrete hardware target selection with documented evidence

Otherwise, placement output should be treated as a diagnostic regression
signal: it means a refactor changed how much software fallback can be explained
as ordered, prerenderable, bridgeable, cacheable, or blocked.
