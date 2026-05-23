# FGFX Command-List Capacity Split Preview

Version: `v1`
Status: current analysis contract

Command-List Capacity Split Preview v1 is an analysis-only layer above
Abstract Command-List Manifest v1. It previews where a future backend-neutral
command list would need to be cut if packet/count/byte capacity ceilings are
exceeded, while preserving source list packet order exactly.

This is not a submit path. It does not rewrite packets, insert real rebind
commands, change planner output, alter render order, or select a hardware
backend.

中文：本文定义 command-list capacity split 的分析预览，用来说明未来如果 packet/count/byte
容量超限，backend-neutral command list 可能需要在哪里切分。它不是 submit 路径，
不会重写 packet、插入真实 rebind command、改变 planner 输出、改变渲染顺序或选择硬件 backend。

## Contract

The split builder consumes an already prepared `AbstractCommandListManifest` and
a backend-neutral `CommandListCapacityPolicy`.

- Ready source lists produce ready split segments.
- Blocked source lists stay blocked.
- Skipped source lists stay skipped.
- A split occurs before the packet that would exceed policy.
- Continuation segments mark whether target/resource rebinding would be needed.
- Packets are never duplicated, rewritten, or reordered.
- Capacity/report overflow is caller-visible and may produce partial output.

## Capacity Policy

The policy defines integer ceilings for:

- total packets
- command packets
- barrier packets
- bind packets
- fallback bridge packets
- estimated bytes

The conservative default is intentionally high so the current corpus does not
force additional splits. Unit tests cover tight-policy behavior.

## Status Vocabulary

| Status | Meaning |
| --- | --- |
| `ready` | Segment remains future-submit shaped under the policy. |
| `blocked` | Source list or split preconditions block future-submit readiness. |
| `skipped` | Source list is a baseline/non-candidate path and remains skipped. |

## Split Reasons

| Reason | Meaning |
| --- | --- |
| `none` | No split or blocker reason. |
| `source_blocked` | Source abstract list was blocked. |
| `source_skipped` | Source abstract list was skipped. |
| `packet_capacity` | Total packet ceiling would be exceeded. |
| `command_capacity` | Command packet ceiling would be exceeded. |
| `barrier_capacity` | Barrier packet ceiling would be exceeded. |
| `bind_capacity` | Bind packet ceiling would be exceeded. |
| `fallback_bridge_capacity` | Fallback bridge packet ceiling would be exceeded. |
| `byte_capacity` | Estimated byte ceiling would be exceeded. |
| `invalid_policy` | A policy ceiling was zero. |
| `source_overflow` | Source abstract-list manifest reported overflow. |
| `segment_capacity_overflow` | Caller-owned segment storage was too small. |

## Diagnostics

Generated diagnostics include top-level `command_list_splits` for the executed
soft-oracle path and `backend_previews[*].command_list_splits` for each backend
role preview. Soft and Trace remain baselines and must not become future-submit
ready candidates through this layer.

Aggregate diagnostics include `command_list_split_stat_totals`,
`command_list_split_overflow_scenes`, graph scene lists, and backend role totals.
Backend Candidate Scorecard v1 reports the raw split metrics but Candidate
Selection v1 tie-breaks are intentionally unchanged by this stage.

Abstract Encode Adapter Contract v1 consumes this split plan plus the abstract
command-list manifest to walk ready split segments through backend-neutral
adapter callbacks. It does not insert rebind packets, emit command buffers, or
submit work.

## Current Baseline and Drift Policy

The current 169-scene corpus uses the conservative default capacity policy.
It reports no capacity-driven split pressure and no split overflow.

These tables are consumed by
`tools/fgfx_command_list_split_drift_check.py`. Top-level counts are exact.
For candidate roles, ready counts are floors, while segment, blocked, split,
and overflow counts are ceilings. Soft and Trace rows are exact.

| Metric | Current |
| --- | ---: |
| Scenes with command-list split diagnostics | 169 |
| Segments | 0 |
| Ready | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Ready for future submit | 0 |
| Capacity splits | 0 |
| Continuations | 0 |
| Rebind target | 0 |
| Rebind resources | 0 |
| Packet capacity splits | 0 |
| Command capacity splits | 0 |
| Barrier capacity splits | 0 |
| Bind capacity splits | 0 |
| Fallback bridge capacity splits | 0 |
| Byte capacity splits | 0 |
| Invalid policy | 0 |
| Source overflow | 0 |
| Segment capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Segments | Ready | Blocked | Skipped | Ready for future submit | Capacity splits | Continuations | Rebind target | Rebind resources | Packet capacity splits | Invalid policy | Source overflow | Segment capacity overflow | Segment overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 235 | 211 | 24 | 0 | 211 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `nemap` | 237 | 208 | 29 | 0 | 208 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

## Legal Update Triggers

The split policy and baseline expectations may be updated only when a change
intentionally modifies abstract command-list packet shape, adds a real backend
capacity model, fixes a planner/diagnostics bug, or selects a concrete hardware
target with documented command-list limits.

Selected Candidate Execution Manifest v1 consumes the selected role's split and
encode-adapter rows as compact execution-unit cross-references. Split readiness
continues to be diagnostics-only and does not imply real submit.
