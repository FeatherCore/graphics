# FGFX Abstract Encode Adapter Contract

Version: `v1`
Status: current analysis contract

This document defines the current abstract encode-adapter contract. It is an
analysis-only layer above Abstract Command-List Manifest v1 and Command-List
Capacity Split Preview v1. It describes how a future backend-specific encoder
would consume backend-neutral split segments and packets.

This is not a replacement for the existing `fgfx_plan_encoder_t` or Rust
`PlanEncoder`. The existing encoder contract walks prepared frame plans. The
new abstract encode-adapter contract consumes abstract command-list split
segments.

It does not emit backend command buffers, call SDK/register code, submit work,
allocate resources, upload data, mutate packets, change planner decisions,
change pass order, alter rendering, change caps, change Trace runtime events,
change vector schema, or change golden pixels.

中文：本文定义抽象 encode adapter contract，描述未来 backend-specific encoder
如何消费 backend-neutral split segment 和 packet。它不会生成真实 backend command
buffer、调用 SDK/寄存器代码、提交硬件、分配/上传资源、修改 packet、改变 planner/pass
顺序/渲染/caps/Trace runtime event/vector schema/golden pixel。

## Scope

Abstract Encode Adapter Contract v1 answers one question per split segment:

> Could a future backend adapter walk this ready abstract command-list segment
> in stable packet order?

The helper consumes already prepared artifacts:

- `AbstractCommandListManifest`
- `CommandListSplitPlan`
- an adapter callback table or Rust `AbstractEncodeAdapter` implementation
- caller-owned report storage

Ready split segments are walked in source packet order. Blocked and skipped
segments remain blocked/skipped and do not invoke packet callbacks.

## Adapter Callbacks

The C `fgfx_abstract_encode_adapter_t` and Rust `AbstractEncodeAdapter` cover:

- segment begin
- packet handling for `bind_target`
- packet handling for `bind_resource`
- packet handling for `barrier`
- packet handling for `command`
- packet handling for `fallback_surface`
- packet handling for `fallback_composite`
- packet handling for `readback_blocker`
- segment end

Callbacks return an abstract result: continue, reject, or unsupported. Rejection
and unsupported results become diagnostics only; no packet is emitted and no
backend state is mutated.

## Status Vocabulary

| Status | Meaning |
| --- | --- |
| `accepted` | A ready split segment was walked successfully by the adapter. This is still abstract and non-submit. |
| `blocked` | The source segment or adapter contract blocked the walk. |
| `skipped` | The source segment was a baseline/non-candidate path and was not walked. |

## Blockers

| Blocker | Meaning |
| --- | --- |
| `none` | No blocker was recorded. |
| `role_excluded` | The role is a baseline such as `soft` or `trace`. |
| `source_blocked` | The source split segment was already blocked. |
| `source_skipped` | The source split segment was skipped. |
| `command_list_unavailable` | The adapter reports that command-list-shaped work is unavailable. |
| `missing_callback` | A required adapter callback was absent. |
| `unsupported_packet` | The adapter reported an unsupported packet kind. |
| `adapter_rejected` | The adapter explicitly rejected a segment or packet. |
| `source_overflow` | A source manifest or split plan overflowed before adapter walking. |
| `report_overflow` | Caller-owned encode-adapter report storage overflowed. |

## Diagnostics

Generated diagnostics include top-level `encode_adapter` for the executed
soft-oracle path and `backend_previews[*].encode_adapter` for each current
backend role preview.

Soft and Trace remain baselines:

- `soft` is the software oracle and never reports accepted hardware encode
  candidates.
- `trace` is diagnostics-only and never reports accepted hardware encode
  candidates.
- Blitter2D-like and Nema-like may report accepted abstract adapter rows, but
  `real_submit` remains `false`.

The generated summary includes:

- `encode_adapter_stat_totals`
- `encode_adapter_overflow_scenes`
- per-role `encode_adapter_*` totals in `backend_preview_role_totals`
- raw backend candidate scorecard fields

Backend Candidate Selection v1 tie-breaks are intentionally unchanged by this
contract. Encode-adapter counts are report inputs only.
Selected Candidate Execution Manifest v1 copies the selected role's
encode-adapter rows into compact `execution_units` for per-scene handoff audit;
those rows remain abstract adapter walks and still do not represent real command
buffers or submit work.

## Current Baseline and Drift Policy

The current baseline is from the verified 169-scene `check-all --diag` run.
These tables are consumed by `tools/fgfx_encode_adapter_drift_check.py`.
Top-level counts are exact. `soft` and `trace` role counts are exact.
Candidate accepted and ready-for-future-submit counts are floors, while
candidate item, blocked, skipped, packet/byte pressure, blocker, and overflow
counts are ceilings.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with encode-adapter diagnostics | 169 |
| Items | 0 |
| Accepted | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Ready for future submit | 0 |
| Estimated packet count | 0 |
| Estimated packet bytes | 0 |
| Source blocked | 0 |
| Source skipped | 0 |
| Missing callback | 0 |
| Command-list unavailable | 0 |
| Adapter rejected | 0 |
| Unsupported packet | 0 |
| Source overflow | 0 |
| Report capacity overflow | 0 |
| Overflow scenes | 0 |

Backend role preview baseline:

| Role | Items | Accepted | Blocked | Skipped | Ready for future submit | Estimated packets | Estimated bytes | Source blocked | Source skipped | Missing callback | Command-list unavailable | Adapter rejected | Unsupported packet | Source overflow | Report capacity overflow | Report overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 0 | 1427 | 22832 | 0 | 228 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 235 | 211 | 24 | 0 | 211 | 544 | 8704 | 24 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `nema` | 237 | 208 | 29 | 0 | 208 | 597 | 9552 | 29 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

Trace skipped rows are diagnostics classification artifacts, not hardware
encode candidates. Blitter2D-like and Nema-like accepted rows mean a mock
abstract adapter could walk the ready split segment; they do not mean a real
backend command buffer exists.

## Relationship To Adjacent Layers

Abstract Command-List Manifest v1 builds backend-neutral packet outlines.
Command-List Capacity Split Preview v1 cuts those outlines into stable split
segments under a backend-neutral capacity policy. Abstract Encode Adapter
Contract v1 walks ready split segments through callback hooks, recording whether
a future backend-specific adapter contract could consume them.

Dry-Run Encode Contract v1 and Cost Policy Interface v1 decide whether a chain
is a candidate before packet/list construction. Island Resource Contract v1
describes resource/barrier/fallback preconditions. Fallback Placement Policy
Preview v1 explains software fallback bridge/cache pressure. None of these
layers execute backend work.

## Legal Updates

Encode-adapter diagnostics may legitimately change when the same change
intentionally updates one of these inputs:

- abstract command-list packet vocabulary
- command-list split semantics or capacity policy
- backend role semantics
- adapter callback contract
- source chain/island/resource/capability/cost/dry-run decisions
- planner diagnostics bug fixes
- concrete hardware target selection with documented evidence

Otherwise, encode-adapter output should be treated as a regression signal in
generated diagnostics and backend candidate scorecard summaries.

## Usage

Generate diagnostics:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Inspect the aggregate fields in:

```text
build/golden-check/diagnostics.summary.json
```

Run the drift gate against the resulting summary:

```sh
python3 tools/fgfx_encode_adapter_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_ENCODE_ADAPTER_CONTRACT.md \
  --check
```
