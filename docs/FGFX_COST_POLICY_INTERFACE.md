# FGFX Cost Policy Interface

Version: `v1`
Status: current advisory policy interface

This document defines the current backend-neutral cost-policy interface. It is
an analysis and diagnostics scaffold above prepared command chains, command
islands, chain readiness, resource requirements, and capability rules. It does
not change planner outcomes, pass order, rendering, Trace runtime events,
backend caps, vectors, golden pixels, submit behavior, or hardware target
selection.

中文：本文定义当前 backend-neutral cost-policy interface。它是建立在已准备好的
command chain、command island、readiness、resource requirement 和 capability rule
之上的分析/诊断 scaffold；它不会改变 planner 结果、pass 顺序、渲染、Trace runtime
event、backend caps、vector、golden pixel、submit 行为或硬件目标选择。

## Scope

Cost Policy Interface v1 answers one advisory question per prepared command
chain:

> Would the conservative backend-neutral policy keep this chain as a hardware
> policy candidate, or would it block/split it before a real backend submit?

The answer is emitted as diagnostics only. An accepted decision means "this
chain is clean enough to remain a policy candidate for a future non-submit
encoder scaffold." It does not mean FGFX submitted hardware work.

Current role handling:

| Role | Policy handling |
| --- | --- |
| `soft` | Software-oracle baseline; always excluded from hardware policy acceptance. |
| `trace` | Diagnostics-recorder baseline; always excluded from hardware policy acceptance. |
| `blitter2d` | Non-submit command-encoder scaffold; may produce advisory accepted decisions. |
| `nema` | Non-submit command-encoder scaffold; may produce advisory accepted decisions. |

## Conservative Default

The conservative default policy keeps integer ceilings backend-neutral until a
concrete chip/IP target provides real weights.

| Field | Default |
| --- | ---: |
| `max_submit` | 1 |
| `max_context_restart` | 1 |
| `max_target_switch` | 0 |
| `max_resource_bind` | 0 |
| `max_state_change` | unlimited |
| `max_barrier_cache_ownership` | 0 |
| `max_fallback_allocation` | 0 |
| `max_fallback_composite` | 0 |
| `max_command_capacity` | 0 |
| `allow_missing_upload_handle` | `false` |
| `allow_required_barrier` | `false` |
| `allow_readback_risk` | `false` |
| `allow_fallback_bridge_dependency` | `false` |

The generated backend role previews set the policy hardware-candidate flag from
role semantics: `soft` and `trace` are blocked by role, while Blitter2D-like
and Nema-like are evaluated as non-submit scaffold candidates.

## Decision Reasons

Each decision preserves the original chain submit-candidate flag, records
whether the policy accepted the chain, and exposes a primary reason plus a
reason bitmask. The current reason vocabulary is:

| Reason | Meaning |
| --- | --- |
| `none` | No blocker was recorded. |
| `role_excluded` | The backend role is not a hardware policy candidate. |
| `not_native` | The source command chain is not native hardware work. |
| `not_submit_candidate` | Readiness did not mark the chain as a submit candidate. |
| `missing_upload_handle` | A future backend upload handle is required. |
| `barrier_required` | A barrier/cache/ownership prerequisite blocks the conservative policy. |
| `readback_risk` | The chain or fallback path carries CPU readback risk. |
| `fallback_bridge_required` | The chain depends on a software fallback bridge. |
| `cost_submit` | Submit pressure exceeds the current ceiling. |
| `cost_context_restart` | Context restart pressure exceeds the current ceiling. |
| `cost_target_switch` | Target switch pressure exceeds the current ceiling. |
| `cost_resource_bind` | Resource bind pressure exceeds the current ceiling. |
| `cost_state_change` | State-change pressure exceeds the current ceiling. |
| `cost_barrier_cache_ownership` | Barrier/cache/ownership pressure exceeds the current ceiling. |
| `cost_fallback_allocation` | Fallback allocation pressure exceeds the current ceiling. |
| `cost_fallback_composite` | Fallback composite pressure exceeds the current ceiling. |
| `cost_command_capacity` | Command capacity pressure exceeds the current ceiling. |
| `readiness_overflow` | The source readiness plan overflowed. |
| `resource_requirement_overflow` | The source resource requirement manifest overflowed. |
| `chain_overflow` | The source command-chain plan overflowed. |
| `source_plan_overflow` | A source plan reported overflow before policy evaluation. |

## Current Generated Baseline

The current baseline is produced from the 169-scene converged corpus with
`python3 tools/fgfx_golden.py check-all --diag`. These tables are the drift
policy consumed by `tools/fgfx_cost_policy_drift_check.py`: top-level counts
are exact, baseline roles use exact counts, candidate-role accepted counts are
floors, and candidate blocker/overflow counts are ceilings.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with `cost_policy` | 169 |
| Decisions | 228 |
| Accepted | 0 |
| Blocked | 228 |
| Role excluded | 228 |
| Not native | 228 |
| Not submit candidate | 228 |
| Missing upload handle | 56 |
| Cost resource bind | 56 |
| Readback risk | 0 |
| Decision overflow | 0 |
| Readiness overflow | 0 |
| Requirement overflow | 0 |
| Chain overflow | 0 |
| Source-plan overflow | 0 |

Backend role preview policy decisions:

| Role | Decisions | Accepted | Blocked | Role excluded | Not native | Not submit candidate | Missing upload handle | Barrier required | Fallback bridge required | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 228 | 0 | 228 | 228 | 228 | 228 | 56 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 228 | 228 | 0 | 56 | 56 | 0 | 0 | 0 |
| `blitter2d` | 532 | 212 | 320 | 0 | 296 | 319 | 60 | 238 | 1 | 0 |
| `nema` | 499 | 208 | 291 | 0 | 262 | 287 | 60 | 223 | 0 | 0 |

These counts are descriptive, not a performance ranking. Future hardware target
selection may replace the conservative defaults with target-specific ceilings
and weights in the same change that documents the target evidence bundle.
Legitimate updates to this policy require an intentional caps change, a real
hardware target selection, a new API/schema feature, or a planner/renderer bug
fix that deliberately changes advisory policy classification.

## Usage

Cost policy diagnostics are generated as part of the existing diagnostics gate:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

The resulting `build/golden-check/diagnostics.summary.json` contains aggregate
`cost_policy_stat_totals` plus per-role cost-policy fields inside
`backend_candidate_scorecard`.

Run the drift gate against that summary:

```sh
python3 tools/fgfx_cost_policy_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_COST_POLICY_INTERFACE.md \
  --check
```

Island Resource Contract v1 groups chain-level resource requirements by
hardware island as a future submit-unit precondition summary; it does not alter
these per-chain cost-policy decisions. Dry-Run Encode Contract v1 consumes the
advisory decisions as one of its inputs. A cost-policy accepted decision can
become an `encoded` dry-run row only when role semantics, capability rules,
resource requirements, and readiness are also clean; this still remains
analysis-only and does not emit commands. Abstract Command-List Manifest v1 is
layered after dry-run encode: it turns accepted/encoded island work plus
resource-contract preconditions into backend-neutral packet markers, not real
command buffers.
Fallback Placement Policy Preview v1 is layered after abstract command lists:
it explains whether software fallback can remain ordered, be prerendered,
bridge back into an island, or is blocked. It does not change these
cost-policy decisions.
