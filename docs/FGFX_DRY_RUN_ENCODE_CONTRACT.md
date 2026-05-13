# FGFX Dry-Run Encode Contract

Version: `v1`
Status: current analysis contract

This document defines the current dry-run encode contract. It is an
analysis-only layer above prepared frame plans, command chains, command
islands, chain readiness, resource requirements, capability rules, and cost
policy decisions. It does not emit command buffers, allocate fallback surfaces,
upload resources, call backend encode/submit paths, change planner behavior,
change Trace runtime events, change vectors, or change golden pixels.

中文：本文定义当前 dry-run encode contract。它只基于已准备好的 frame plan、
command chain/island、readiness、resource requirement、capability rule 和 cost
policy decision 做分析；它不会生成 command buffer、分配 fallback surface、上传资源、
调用 backend encode/submit、改变 planner、Trace runtime event、vector 或 golden pixel。

## Scope

Dry-Run Encode Contract v1 answers one advisory question per command chain:

> If this chain were selected for a hardware-shaped backend role, would FGFX
> be able to describe a command-list-shaped workload from existing analysis
> artifacts?

The answer is diagnostics-only:

| Status | Meaning |
| --- | --- |
| `encoded` | The chain is native, cost-policy accepted, and has no readiness/resource/capability blocker. This still means dry-run only, not real submit. |
| `blocked` | The chain is a hardware candidate path, but an existing blocker prevents command-list-shaped encoding. |
| `skipped` | The chain belongs to a baseline role, direct software, unsupported work, or another non-hardware candidate path. |

Current role handling:

| Role | Dry-run handling |
| --- | --- |
| `soft` | Software-oracle baseline; never encoded as a hardware candidate. |
| `trace` | Diagnostics-recorder baseline; may report classification data, never encoded as a hardware candidate. |
| `blitter2d` | Non-submit command-encoder scaffold; may report encoded dry-run candidates. |
| `nema` | Non-submit command-list scaffold; may report encoded dry-run candidates. |

Blitter2D-like and Nema-like dry-run `encoded` rows are readiness signals only.
They do not imply real command emission, real hardware ownership, fences,
waits, cache operations, or submit support.

## Blockers

The dry-run blocker vocabulary mirrors existing diagnostics so scorecards and
diffs can identify why a chain did not become an encode-shaped candidate.

| Blocker | Meaning |
| --- | --- |
| `none` | No dry-run blocker was recorded. |
| `role_excluded` | The backend role is a baseline, not a hardware candidate. |
| `not_native` | The source command chain is not native hardware work. |
| `cost_policy_blocked` | The advisory cost policy rejected the chain. |
| `missing_upload_handle` | A future backend upload handle would be required. |
| `barrier_required` | A barrier/cache/ownership prerequisite blocks the dry run. |
| `readback_risk` | The chain or fallback path carries CPU readback risk. |
| `fallback_bridge_required` | A software fallback bridge would be required before encoding. |
| `capability_blocker` | Capability-rule analysis found at least one command blocker. |
| `resource_requirement_blocker` | Resource requirement analysis found a blocking prerequisite. |
| `command_list_unavailable` | The role cannot represent this path as command-list-shaped work. |
| `command_capacity` | Command capacity pressure blocks the dry run. |
| `state_not_encodable` | State replay/classification found a non-encodable state requirement. |
| `unsupported_op` | At least one operation is unsupported by current role caps. |
| `validation_failed` | Existing validation data reports invalid command/resource input. |
| `source_overflow` | A source analysis artifact overflowed before dry-run evaluation. |
| `report_overflow` | The caller-owned dry-run report storage overflowed. |

## Diagnostics Shape

Generated diagnostics include:

- top-level `dry_run_encode` for the executed soft-oracle diagnostic path
- `backend_previews[*].dry_run_encode` for each current backend role preview
- aggregate `dry_run_encode_stat_totals` in `diagnostics.summary.json`
- per-role dry-run totals in `backend_preview_role_totals`
- dry-run encoded/blocker counts in `backend_candidate_scorecard`

Dry-run rows carry chain/pass/op range, status, primary blocker, blocker mask,
copied cost-policy acceptance state, capability blocker mask, resource
requirement count, estimated command count/bytes, and neutral cost pressure.
The estimates are pressure counters only, not encoded bytes from a backend SDK.
Island Resource Contract v1 is a sibling island-level precondition summary:
it groups resource/barrier/fallback requirements by hardware island but does
not change dry-run encode status decisions.
Abstract Command-List Manifest v1 consumes dry-run encode rows and island
resource contracts to produce backend-neutral packet outlines for future submit
units. It does not emit command buffers, allocate uploads, or change dry-run
decisions.

## Current Baseline

The current baseline is produced from the 169-scene converged corpus with:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

The following tables are the drift policy consumed by
`tools/fgfx_dry_run_encode_drift_check.py`. Top-level non-estimate counts are
exact, `soft`/`trace` role counts are exact, candidate-role encoded counts are
floors, and candidate blocker/blocked/skipped/overflow counts are ceilings.
Estimated command count/bytes are documented for review and must remain
integer fields, but v1 does not fail solely because those estimates change.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with `dry_run_encode` | 169 |
| Items | 228 |
| Encoded | 0 |
| Blocked | 0 |
| Skipped | 228 |
| Role excluded | 228 |
| Not native | 228 |
| Cost-policy blocked | 228 |
| Missing upload handle | 56 |
| Resource requirement blocker | 56 |
| Readback risk | 0 |
| Estimated command count | 1477 |
| Estimated command bytes | 23632 |
| Overflow scenes | 0 |

Backend role preview dry-run reports:

| Role | Items | Encoded | Blocked | Skipped | Role excluded | Not native | Missing upload handle | Barrier required | Capability blocker | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 228 | 0 | 0 | 228 | 228 | 228 | 56 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 228 | 0 | 56 | 0 | 0 | 0 | 0 |
| `blitter2d` | 532 | 212 | 24 | 296 | 0 | 296 | 60 | 238 | 296 | 0 | 0 |
| `nema` | 499 | 208 | 29 | 262 | 0 | 262 | 60 | 223 | 262 | 0 | 0 |

Candidate-role encoded counts are raw diagnostics and scorecard inputs. They
are not weighted rankings and should not be treated as hardware performance
until a real hardware target evidence bundle supplies command-model and cost
weights.

Abstract Command-List Manifest v1 consumes dry-run encode rows to build
backend-neutral packet outlines. Fallback Placement Policy Preview v1 consumes
those packet outlines plus island resource contracts to explain fallback
ordered/prerender/bridge/cache/blocker policy. Neither layer changes dry-run
status or emits real commands.
Abstract Encode Adapter Contract v1 consumes the resulting abstract
command-list split segments and walks them through adapter callbacks. It is a
contract check for future backend encoders, not command-buffer emission.

## Legal Updates

Dry-run baseline changes are legitimate when the same change intentionally
updates one of these inputs:

- backend caps or role semantics
- cost-policy ceilings or acceptance rules
- resource/upload/barrier contracts
- capability-rule classification
- planner bug fixes that deliberately change chain/island/readiness output
- concrete hardware target selection with documented evidence

Otherwise, dry-run output should be treated as a regression signal in generated
diagnostics and backend candidate scorecard summaries.

## Usage

Dry-run encode diagnostics are generated as part of the existing diagnostics
gate:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Run the drift gate against the resulting summary:

```sh
python3 tools/fgfx_dry_run_encode_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_DRY_RUN_ENCODE_CONTRACT.md \
  --check
```
