# FGFX Backend Capability Rules

Version: `v1`
Status: current analysis contract

This document defines the analysis-only capability-rule manifest. It explains
why each display-list command is or is not natively encodable for a current
backend role. It does not change backend caps, planner outcomes, rendering,
Trace runtime events, vectors, golden pixels, submit behavior, or hardware
target selection.

中文：本文定义只用于分析的 capability-rule manifest，用来解释每条 display-list
command 在当前 backend role 下为什么能或不能 native encode。它不会改变 backend
caps、planner 结果、渲染、Trace runtime event、vector、golden pixel、submit 行为或
硬件目标选择。

## Contract

Capability rules are built from an already prepared `FramePlan`, the source
display list, and the target surface. The builder replays state only to explain
capability decisions; it does not rerun planning or mutate the source plan.

Each rule records:

| Field | Meaning |
| --- | --- |
| `graph_pass_index`, `pass_index`, `op_index` | Stable location of the command in the source plan. |
| `command_kind` | Existing command kind id used by diagnostics. |
| `planned_outcome` | Outcome already chosen by the prepared frame plan. |
| `native_supported` | Whether the current role caps can encode the command under replayed state. |
| `soft_supported` | Whether the software oracle supports the command under replayed state. |
| `state_command` | Whether this row describes a state command rather than a draw command. |
| `primary_blocker` | Highest-priority blocker category for review. |
| `blocker_mask` | Bitmask containing every blocker category that applies. |

The boolean planner path remains authoritative for execution. Capability rules
only add explanatory detail beside that path.

## Blockers

Blocker vocabulary v1:

| Name | Meaning |
| --- | --- |
| `none` | No blocker for the current role. |
| `profile_disabled` | Required 2D/3D profile is disabled. |
| `op_unsupported` | Command kind has no native op support. |
| `source_format_unsupported` | Source texture/resource format is not encodable. |
| `target_format_unsupported` | Render target format is not encodable. |
| `blend_mode_unsupported` | Blend mode is not supported by role caps. |
| `state_not_encodable` | Current clip, opacity, transform, or layer state is not encodable. |
| `resource_not_encodable` | Required texture/resource binding is not encodable. |
| `three_d_state_unsupported` | Required 3D state is not encodable. |
| `material_unsupported` | Material/shading/lighting/sampler requirements are not encodable. |
| `vertex_layout_unsupported` | Vertex layout/indexing requirements are not encodable. |
| `validation_failed` | Command data is invalid for analysis. |
| `texture_feedback_unsupported` | Texture feedback rule is not encodable. |
| `command_list_unavailable` | Role cannot provide a command-list encode path. |

## Role Semantics

Capability rules follow backend role preview semantics:

| Role | Class | Hardware candidate | Notes |
| --- | --- | --- | --- |
| `soft` | `software_oracle` | `no` | Pixel oracle baseline; capability blockers should remain zero for committed vectors. |
| `trace` | `diagnostics_recorder` | `no` | Diagnostics-only baseline, currently classified from soft caps; it must never be scored as a hardware candidate. |
| `blitter2d` | `command_encoder_scaffold` | `yes` | Non-submit 2D command-encoder scaffold. |
| `nemap` | `command_encoder_scaffold` | `yes` | Non-submit command-list scaffold. |

## Drift Policy

The current verified baseline is the 169-scene converged software-oracle
corpus. Generated top-level diagnostics contain one `capability_rules` object
for the executed soft-oracle path and one per backend role preview.

This section is also the source policy for
`tools/fgfx_capability_rule_drift_check.py`. Top-level soft-oracle counts are
exact-match checks. Backend role `Rules` and `Soft supported` are exact-match
checks. `soft` and `trace` native support and blockers must remain exact. For
candidate command-encoder scaffolds, `Native supported` is a floor and blocker
columns are ceilings. `Rule overflows` are ceilings for every role and must
remain zero in the current policy.

Top-level soft-oracle summary:

| Metric | Count |
| --- | ---: |
| Scenes with capability rules | 169 |
| Capability rules | 1160 |
| Native-supported rules | 1160 |
| Soft-supported rules | 1160 |
| State-command rules | 434 |
| No-blocker rules | 1160 |
| Rule overflow scenes | 0 |
| Source-pass overflow scenes | 0 |

Backend role preview summary:

| Role | Rules | Native supported | Soft supported | `op_unsupported` | `state_not_encodable` | `resource_not_encodable` | `three_d_state_unsupported` | `material_unsupported` | `vertex_layout_unsupported` | Rule overflows |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 1160 | 1160 | 1160 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1160 | 1160 | 1160 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 1160 | 500 | 1160 | 219 | 365 | 83 | 145 | 93 | 32 | 0 |
| `nemap` | 1160 | 545 | 1160 | 77 | 365 | 83 | 145 | 93 | 32 | 0 |

These counts are explanatory diagnostics, not backend support promises. A
future change may update the baseline when it changes caps intentionally,
selects a concrete hardware target, adds command/schema surface, or fixes a
renderer/planner bug with corresponding tests.

## Usage

Generate diagnostics first:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Then run the drift gate:

```sh
python3 tools/fgfx_capability_rule_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_BACKEND_CAPABILITY_RULES.md \
  --check
```
