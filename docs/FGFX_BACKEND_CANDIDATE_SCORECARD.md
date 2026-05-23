# FGFX Backend Candidate Scorecard

Version: `v1`
Status: current host-side scorecard policy

This document defines the current host-side backend candidate scorecard policy.
It is an audit/reporting layer over generated diagnostics; it is not a hardware
performance ranking and does not select a real hardware target.

中文：本文定义当前宿主侧 backend candidate scorecard 策略。它只是基于已生成
diagnostics 的审计/报告层，不是硬件性能排名，也不会选择真实硬件目标。
`soft` 和 `trace` 是 baseline，`blitter2d` 和 `nemap` 仍只是 non-submit scaffold。

## Policy

Scorecard v1 uses raw metrics plus hard gates only. It intentionally avoids
weighted scores because no concrete chip/IP target has been selected. The
generated `diagnostics.summary.json` aggregate contains
`backend_candidate_scorecard`, derived from existing `backend_previews`,
`chains`, `islands`, `chain_readiness`, `resource_requirements`, and
`island_resource_contracts`, and `capability_rules` summaries plus advisory
`cost_policy`, `dry_run_encode`, `abstract_command_lists`, and
`fallback_placement`, `fallback_workspace_budget`, and `encode_adapter`
diagnostics.

Current role classes:

| Role | Inclusion class | Hardware candidate | Notes |
| --- | --- | --- | --- |
| `soft` | `software_oracle_baseline` | `no` | Pixel correctness oracle only. |
| `trace` | `diagnostics_recorder_baseline` | `no` | Diagnostics recorder only; it must never report submit candidates. |
| `blitter2d` | `hardware_candidate_scaffold` | `yes` | Non-submit 2D command-encoder scaffold. |
| `nemap` | `hardware_candidate_scaffold` | `yes` | Non-submit command-list scaffold. |

Hard gates:

| Gate | Expected value |
| --- | --- |
| Preview errors | `0` |
| Preview overflows | `0` |
| Real submit entries | `0` |
| Trace submit candidates | `0` |
| Soft hardware-candidate flag | `false` |
| Trace hardware-candidate flag | `false` |

## Current Corpus Baseline

The current policy baseline is the 169-scene converged software-oracle corpus.
Candidate floor/ceiling values are deliberately raw counts, not scores. A future
change that legitimately alters these numbers must update this table in the
same change.

| Role | Preview floor | Native island floor | Submit candidate floor | Software fallback ceiling | Barrier blocker ceiling | Upload requirement ceiling | Readback risk ceiling | Unsupported ceiling |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `blitter2d` | 169 | 235 | 213 | 296 | 238 | 60 | 0 | 0 |
| `nemap` | 169 | 237 | 212 | 262 | 223 | 60 | 0 | 0 |

Current generated scorecard expectations:

| Role | Preview count | Candidate native islands | Candidate submit count | Cost-policy accepted | Cost-policy blocked | Software fallbacks | Barrier blockers | Upload requirements | Resource requirements | Capability native-supported | Real submit |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 169 | 0 | 0 | 0 | 228 | 0 | 0 | 56 | 130 | 1160 | 0 |
| `trace` | 169 | 0 | 0 | 0 | 228 | 0 | 0 | 56 | 358 | 1160 | 0 |
| `blitter2d` | 169 | 235 | 213 | 212 | 320 | 296 | 238 | 60 | 676 | 500 | 0 |
| `nemap` | 169 | 237 | 212 | 208 | 291 | 262 | 223 | 60 | 630 | 545 | 0 |

Current capability-rule blocker expectations for candidate roles:

| Role | Rules | `op_unsupported` | `state_not_encodable` | `resource_not_encodable` | `three_d_state_unsupported` | `material_unsupported` | `vertex_layout_unsupported` | Rule overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `blitter2d` | 1160 | 219 | 365 | 83 | 145 | 93 | 32 | 0 |
| `nemap` | 1160 | 77 | 365 | 83 | 145 | 93 | 32 | 0 |

Current cost-policy expectations:

| Role | Decisions | Accepted floor | Blocked ceiling | Missing upload ceiling | Barrier ceiling | Readback ceiling | Decision overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 228 | 0 | 228 | 56 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 228 | 56 | 0 | 0 | 0 |
| `blitter2d` | 532 | 212 | 320 | 60 | 238 | 0 | 0 |
| `nemap` | 499 | 208 | 291 | 60 | 223 | 0 | 0 |

Current island-resource-contract expectations:

| Role | Island contracts | Copied requirements | Submit preconditions satisfied | Upload blockers | Barrier blockers | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 358 | 172 | 65 | 0 | 0 | 0 |
| `blitter2d` | 235 | 264 | 212 | 2 | 24 | 0 | 0 |
| `nemap` | 237 | 265 | 212 | 3 | 22 | 0 | 0 |

Current dry-run encode expectations:

| Role | Items | Encoded | Blocked | Skipped | Missing upload | Barrier required | Capability blocker | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 228 | 0 | 0 | 228 | 56 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 56 | 0 | 0 | 0 | 0 |
| `blitter2d` | 532 | 212 | 24 | 296 | 60 | 238 | 296 | 0 | 0 |
| `nemap` | 499 | 208 | 29 | 262 | 60 | 223 | 262 | 0 | 0 |

Current abstract command-list expectations:

| Role | Lists | Ready | Blocked | Skipped | Ready for future submit | Packets | Bind target | Bind resource | Barrier packets | Command packets | Missing upload | Barrier required | Resource-contract blocker | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 0 | 1427 | 228 | 130 | 0 | 1069 | 56 | 0 | 56 | 0 |
| `blitter2d` | 235 | 211 | 24 | 0 | 211 | 544 | 236 | 4 | 22 | 280 | 2 | 21 | 23 | 0 |
| `nemap` | 237 | 208 | 29 | 0 | 208 | 597 | 237 | 6 | 22 | 332 | 3 | 22 | 25 | 0 |

Current fallback-placement expectations:

| Role | Placements | Ordered direct | Bridged | Blocked | Bridgeable | Pre-renderable | Cacheable | Barrier required | Resource-contract blocker | Abstract-list blocker | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 296 | 260 | 0 | 36 | 1 | 1 | 1 | 217 | 1 | 1 | 0 |
| `nemap` | 262 | 242 | 0 | 20 | 0 | 0 | 0 | 201 | 0 | 0 | 0 |

Current fallback-workspace-budget expectations:

| Role | Items | Fit | Blocked | Skipped | Over budget | Bridgeable | Pre-renderable | Cacheable | Preserves island | Temporary bytes | Synthetic composites | Placement blocked | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 296 | 0 | 36 | 260 | 0 | 1 | 1 | 1 | 1 | 144 | 1 | 36 | 0 |
| `nemap` | 262 | 0 | 20 | 242 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 20 | 0 |

Current abstract encode-adapter expectations:

| Role | Items | Accepted | Blocked | Skipped | Ready for future submit | Estimated packets | Estimated bytes | Source blocked | Source skipped | Missing callback | Command-list unavailable | Adapter rejected | Unsupported packet | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 0 | 1427 | 22832 | 0 | 228 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 235 | 211 | 24 | 0 | 211 | 544 | 8704 | 24 | 0 | 0 | 0 | 0 | 0 | 0 |
| `nemap` | 237 | 208 | 29 | 0 | 208 | 597 | 9552 | 29 | 0 | 0 | 0 | 0 | 0 | 0 |

Detailed cost-policy drift is checked separately by
`tools/fgfx_cost_policy_drift_check.py` against
`docs/FGFX_COST_POLICY_INTERFACE.md`; this scorecard only carries the same raw
fields as candidate decision inputs. Dry-run encode counts are also raw
diagnostic inputs: `encoded` means command-list-shaped readiness for a
non-submit scaffold, not real command emission or hardware submit. Abstract
command-list counts are packet-shape readiness inputs: `ready` lists are still
backend-neutral markers, not real command buffers or submit units.
Fallback-placement counts explain software fallback policy pressure and bridge
eligibility; they do not change candidate gates or runtime placement.
Fallback-workspace budget counts explain temporary memory and synthetic
composite pressure for fallback placement rows; they are raw diagnostics and do
not change candidate selection tie-breaks.
Encode-adapter counts explain whether ready split segments can be walked by an
abstract adapter contract; they are not real command-buffer emission and do not
change candidate selection tie-breaks.
Backend Candidate Selection Preview v1 consumes these raw metrics and abstract
command-list readiness fields to choose one advisory non-submit scaffold per
scene when possible. It is documented separately in
`docs/FGFX_BACKEND_CANDIDATE_SELECTION.md` and still does not rank real
hardware performance.
Selected Candidate Execution Manifest v1 then writes that per-scene advisory
choice into generated diagnostics as a compact future handoff manifest. The
scorecard remains raw metrics plus gates and does not use the manifest as a
weighted ranking.

## Usage

Generate the diagnostics summary first:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Then run the scorecard policy check:

```sh
python3 tools/fgfx_backend_scorecard_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_BACKEND_CANDIDATE_SCORECARD.md \
  --check
```
