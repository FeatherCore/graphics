# FGFX Fallback Workspace Budget Preview

Version: `v1`
Status: current analysis contract

This document defines the current fallback workspace budget preview. It is an
analysis-only layer above `FallbackPlacementPlan`. It explains temporary memory
and synthetic-composite pressure for future software prerender, bridge, or
cache-reuse candidates without allocating fallback surfaces, touching cache
state, rendering fallback pixels, emitting command buffers, submitting work, or
selecting a hardware target.

中文：本文定义当前 fallback workspace budget preview。它只基于
`FallbackPlacementPlan` 统计未来软件 prerender、bridge 或 cache-reuse 可能带来的
临时内存和 synthetic composite 压力；它不会分配 fallback surface、访问 cache、渲染
fallback pixel、生成 command buffer、提交硬件或选择硬件目标。

## Scope

Fallback Workspace Budget Preview v1 consumes prepared fallback-placement rows
only. It does not rerun planning, inspect renderer state, allocate workspace,
mutate packets, call backend encode paths, change cost-policy/dry-run/
selection decisions, or alter render output.

The conservative default policy is intentionally high enough that the current
169-scene corpus does not create over-budget rows. Tight-policy C/Rust unit
tests cover byte and composite budget failures.

## Status Vocabulary

| Status | Meaning |
| --- | --- |
| `fit` | The placement row is a workspace-backed candidate and fits the policy ceilings. |
| `blocked` | The source placement is blocked or a source analysis artifact overflowed. |
| `skipped` | The placement row is ordered direct or not a workspace-backed candidate. |
| `over_budget` | The row is otherwise a candidate but exceeds byte or composite ceilings. |

## Blockers

| Blocker | Meaning |
| --- | --- |
| `none` | No blocker. |
| `ordered_direct` | Ordered direct software does not use future workspace-backed bridge budgeting. |
| `not_workspace_candidate` | The placement kind is not bridge/prerender/cache eligible. |
| `placement_blocked` | The source fallback placement row already has blockers. |
| `temporary_bytes` | Estimated temporary bytes exceed the policy ceiling. |
| `synthetic_composites` | Synthetic composite count exceeds the policy ceiling. |
| `source_placement_overflow` | The fallback placement plan overflowed. |
| `source_plan_overflow` | A source frame/chain plan overflowed. |
| `chain_overflow` | The source chain plan overflowed. |
| `island_overflow` | The source island plan overflowed. |
| `requirement_overflow` | The source resource requirement manifest overflowed. |
| `contract_overflow` | The island resource contract plan overflowed. |
| `abstract_list_overflow` | The abstract command-list manifest overflowed. |
| `report_capacity_overflow` | Caller-owned workspace budget report storage was too small. |

## Diagnostics

Generated diagnostics include top-level `fallback_workspace_budget` for the
executed soft-oracle path and `backend_previews[*].fallback_workspace_budget`
for each backend role preview. The generated summary includes aggregate
`fallback_workspace_budget_stat_totals`, overflow scene lists, per-role totals,
and raw backend scorecard fields.

Current verified 169-scene baseline:

| Scope | Items | Fit | Blocked | Skipped | Over budget | Bridgeable | Pre-renderable | Cacheable | Preserves island | Temporary bytes | Synthetic composites | Placement blocked | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| top-level soft-oracle path | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `soft` preview | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` preview | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` preview | 296 | 0 | 36 | 260 | 0 | 1 | 1 | 1 | 1 | 144 | 1 | 36 | 0 |
| `nema` preview | 262 | 0 | 20 | 242 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 20 | 0 |

The following tables are the drift policy consumed by
`tools/fgfx_fallback_workspace_budget_drift_check.py`. Top-level counts are
exact. `soft`/`trace` role counts are exact. Candidate bridge/cache/fit counts
are floors; candidate item, pressure, blocker, over-budget, and overflow counts
are ceilings.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with fallback-workspace-budget diagnostics | 169 |
| Items | 0 |
| Fit | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Over budget | 0 |
| Bridgeable | 0 |
| Pre-renderable | 0 |
| Cacheable | 0 |
| Preserves island | 0 |
| Temporary bytes | 0 |
| Synthetic composites | 0 |
| Ordered direct | 0 |
| Not workspace candidate | 0 |
| Placement blocked | 0 |
| Temporary bytes over budget | 0 |
| Synthetic composites over budget | 0 |
| Report capacity overflow | 0 |
| Overflow scenes | 0 |

Backend role preview fallback-workspace-budget policy:

| Role | Items ceiling | Fit floor | Blocked ceiling | Skipped ceiling | Over-budget ceiling | Bridgeable floor | Pre-renderable floor | Cacheable floor | Preserves-island floor | Temporary-byte ceiling | Synthetic-composite ceiling | Placement-blocked ceiling | Temporary-over-budget ceiling | Composite-over-budget ceiling | Overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 296 | 0 | 36 | 260 | 0 | 1 | 1 | 1 | 1 | 144 | 1 | 36 | 0 | 0 | 0 |
| `nema` | 262 | 0 | 20 | 242 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 20 | 0 | 0 | 0 |

The top-level soft-oracle path has no hardware fallback-placement rows, so it
has no workspace budget items. `soft` and `trace` remain baselines, not future
submit candidates. Blitter2D-like and Nema-like workspace budget rows are
non-submit scaffold diagnostics only.

## Relationship To Adjacent Layers

Fallback Placement Policy Preview v1 decides whether software fallback remains
ordered direct, can be prerendered, can bridge back into an island, can be
cache-reuse eligible, or is blocked. Fallback Workspace Budget Preview v1
preserves those placement decisions and only adds temporary-byte and
synthetic-composite pressure.

Island Resource Contract v1, Abstract Command-List Manifest v1, Command-List
Capacity Split Preview v1, Dry-Run Encode Contract v1, and the abstract encode
adapter stay unchanged by this layer. Backend Candidate Scorecard v1 records
workspace-budget totals as raw metrics, and Selected Candidate Execution
Manifest v1 mirrors the selected role's compact workspace-budget summary into
the advisory handoff view. Backend Candidate Selection v1 and Selected
Candidate Execution Manifest v1 do not change their tie-breaks or selected-role
policy in this stage.

## Legal Updates

Fallback workspace budget changes are legitimate when the same change
intentionally updates one of these inputs:

- fallback placement kind or blocker classification
- estimated fallback temporary bytes or synthetic composite counts
- workspace budget policy defaults
- source overflow propagation
- planner bug fixes that deliberately change fallback output
- concrete hardware target selection with documented evidence

Otherwise, workspace budget output should be treated as a diagnostic regression
signal: it means a refactor changed future fallback workspace pressure or
bridge/cache eligibility.
