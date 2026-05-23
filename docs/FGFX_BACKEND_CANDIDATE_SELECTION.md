# FGFX Backend Candidate Selection Preview

Version: `v1`
Status: current advisory selection policy

This document defines the current backend candidate selection preview. It is a
host-side advisory layer over generated diagnostics summary data. It does not
choose a runtime backend, rank hardware performance, change caps, change
planner or render behavior, emit Trace runtime events, submit work, or select a
hardware target.

中文：本文定义当前 backend candidate selection preview。它只是在宿主侧把
diagnostics summary 转成可解释的建议选择，不是运行时 backend 选择、硬件性能排名，
也不会改变 caps、planner、渲染、Trace runtime event、submit 或硬件目标选择。

## Scope

Selection Preview v1 consumes existing summary data:

- `backend_previews`
- `backend_candidate_scorecard`
- `dry_run_encode`
- `abstract_command_lists`
- `fallback_placement`

The only selectable roles are the current non-submit command-encoder scaffolds:

| Role | Selection handling |
| --- | --- |
| `soft` | Software-oracle baseline; always excluded from hardware candidate selection. |
| `trace` | Diagnostics-recorder baseline; always excluded from hardware candidate selection. |
| `blitter2d` | Non-submit command-encoder scaffold; may be selected as advisory future-submit candidate. |
| `nemap` | Non-submit command-list scaffold; may be selected as advisory future-submit candidate. |

`blitter2d` and `nemap` selections are future-submit readiness signals only.
They do not mean real command buffers, SDK packets, fences, waits, cache
operations, or hardware submit exist.

## Policy

Selection uses raw metrics only. It does not emit weighted scores or rankings.
A role is selectable for a scene only when all conditions hold:

- role is `blitter2d` or `nemap`
- `candidate_for_hardware_island == true`
- `real_submit == false`
- preview status is OK
- preview overflow flags are clear
- at least one abstract command list is ready for future submit

When both roles are selectable, the deterministic tie-break is:

1. higher `abstract_ready_for_future_submit_count`
2. higher `dry_run_encoded_count`
3. lower `abstract_blocked_count`
4. lower `abstract_packet_count`
5. stable role order: `nemap`, then `blitter2d`

The final tie-break intentionally prefers the richer command-list scaffold when
all raw metrics are otherwise equal.

## Diagnostics Summary

Generated `diagnostics.summary.json` contains
`aggregate.backend_candidate_selection` with:

- one `scene_rows[]` entry per vector scene
- status totals for `selected`, `blocked`, and `no_candidate`
- selected-role totals
- primary reason totals
- selected metric totals

Fallback-placement counts are carried as raw selected-role diagnostics so
reviewers can see whether the advisory choice depends on ordered, bridged,
cacheable, or blocked fallback work. They do not alter the v1 selection
tie-break policy.

Per-scene rows include selected role, status, primary reason, candidate-role
metrics, excluded baseline roles, and whether the selected role has ready
abstract command lists.

Generated per-scene diagnostics also include top-level
`selected_execution_manifest`. It applies this same policy directly to each
scene's `backend_previews` and records the selected role, execution units,
resource/fallback summaries, and excluded baseline roles for audit. The
manifest is documented in `FGFX_SELECTED_EXECUTION_MANIFEST.md`.

## Drift Policy

The following tables are consumed by
`tools/fgfx_backend_candidate_selection_check.py`. Top-level counts are exact.
Candidate selected/ready/encoded counts are floors. Candidate blocker/packet
pressure and real-submit/overflow counts are ceilings.

Top-level current baseline:

| Metric | Count |
| --- | ---: |
| Scenes | 169 |
| Selected scenes | 168 |
| Blocked scenes | 1 |
| No-candidate scenes | 0 |
| Selected ready abstract lists | 212 |
| Selected real-submit entries | 0 |
| Selected preview errors | 0 |
| Selected preview overflows | 0 |

Selected-role current baseline:

| Role | Selected floor | Ready abstract-list floor | Dry-run encoded floor | Blocked ceiling | Packet ceiling | Real submit ceiling | Preview overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `blitter2d` | 20 | 30 | 30 | 2 | 77 | 0 | 0 |
| `nemap` | 148 | 182 | 182 | 17 | 451 | 0 | 0 |

Current 169-scene status totals are:

| Status | Count |
| --- | ---: |
| `selected` | 168 |
| `blocked` | 1 |
| `no_candidate` | 0 |

Current primary reasons are:

| Reason | Count |
| --- | ---: |
| `ready_abstract_list` | 168 |
| `no_ready_abstract_list` | 1 |

## Legal Updates

Selection drift changes are legitimate when the same change intentionally
updates one of these inputs:

- backend role semantics or caps
- dry-run encode decisions
- island resource contracts
- abstract command-list readiness
- scorecard inclusion policy
- planner bug fixes that deliberately change chain/island/readiness output
- concrete hardware target selection with documented evidence

Otherwise, selection output should be treated as a regression signal: it means a
refactor changed how much current command-list-shaped work can be explained as
a future backend candidate.

## Usage

Generate diagnostics:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Run the drift gate:

```sh
python3 tools/fgfx_backend_candidate_selection_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_BACKEND_CANDIDATE_SELECTION.md \
  --check
```
