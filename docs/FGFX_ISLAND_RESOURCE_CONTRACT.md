# FGFX Island Resource Contract

Version: `v1`
Status: current analysis contract

This document defines the current island-level resource/barrier contract. It is
an analysis and diagnostics scaffold above `CommandIslandPlan` and the
chain-level `resource_requirements` manifest. It does not change planner
decisions, pass order, rendering, backend caps, Trace runtime events, vectors,
golden pixels, cost-policy decisions, dry-run encode decisions, submit
behavior, or hardware target selection.

中文：本文定义 island 级 resource/barrier contract。它是建立在
`CommandIslandPlan` 和 chain 级 `resource_requirements` manifest 之上的分析/诊断
scaffold；它不会改变 planner、pass 顺序、渲染、backend caps、Trace runtime event、
vector、golden pixel、cost/dry-run 决策、submit 或硬件目标选择。

## Scope

Island Resource Contract v1 answers one question per hardware island:

> What would the whole island need before it could become a future submit unit?

The builder consumes already prepared analysis artifacts:

- `CommandChainPlan`
- `CommandIslandPlan`
- `ResourceRequirementManifest`

It emits one contract row per hardware island and copies only the chain-level
requirements whose `island_index` maps to that island. Requirements that do not
belong to a hardware island are counted as unassigned and are not copied into
contract rows. The builder does not rerun planning, inspect renderer state,
allocate fallback surfaces, create upload handles, or call backend encode or
submit paths.

## Contract Fields

Each island contract row records:

| Field group | Meaning |
| --- | --- |
| Island range | Stable island index, graph pass index, chain range, pass range, and op range. |
| Requirement range | Slice into copied island requirements. |
| Resource counts | GPU-read resources, GPU-write targets, upload handles, barriers, fallback surfaces, synthetic composites, readback risks, and anonymous resources. |
| Bridge state | Whether independent fallback bridge metadata is satisfied for the island. |
| Submit precondition state | Whether the island has no current resource/barrier/readback/overflow blocker. |

Requirement rows copy the chain-level manifest fields and add
`source_requirement_index` so diagnostics can trace each island requirement back
to the source manifest.

## Blockers

The blocker vocabulary is stable diagnostics vocabulary, not runtime behavior:

| Blocker | Meaning |
| --- | --- |
| `missing_upload_handle` | A future backend upload handle would be required. |
| `barrier_required` | Barrier/cache/ownership work is a precondition for the island. |
| `readback_risk` | A readback-risk requirement prevents submit precondition satisfaction. |
| `missing_fallback_bridge` | The island references fallback bridge work without matching surface/composite metadata. |
| `fallback_bridge_overflow` | Source fallback bridge metadata overflowed. |
| `requirement_overflow` | Source resource requirements overflowed. |
| `island_overflow` | Source island planning overflowed. |
| `chain_overflow` | Source chain planning overflowed. |
| `source_plan_overflow` | A source plan overflowed before contract building. |
| `contract_capacity_overflow` | Caller-owned contract storage was too small. |
| `requirement_capacity_overflow` | Caller-owned copied requirement storage was too small. |

## Diagnostics

Generated diagnostics include top-level `island_resource_contracts` for the
executed soft-oracle path plus one `island_resource_contracts` object in each
backend role preview. `soft` and `trace` remain non-hardware baselines:
`trace` may report diagnostic classification contracts, but it is still
excluded from hardware-candidate scoring and real submit remains `false`.

## Drift Policy

The following tables are consumed by
`tools/fgfx_island_resource_contract_drift_check.py`. Top-level counts are
exact. Baseline roles use exact counts. Candidate-role contract and
submit-precondition counts are floors; requirement, blocker, overflow, and
real-submit counts are ceilings.

| Metric | Current |
| --- | ---: |
| Scenes with island contract diagnostics | 169 |
| Graph island contract scenes | 56 |
| Top-level soft-oracle island contracts | 0 |
| Top-level copied island requirements | 0 |
| Top-level unassigned requirements | 130 |
| Top-level GPU-read resources | 0 |
| Top-level GPU-write targets | 0 |
| Top-level upload handles | 0 |
| Top-level barriers | 0 |
| Top-level fallback surfaces | 0 |
| Top-level synthetic composites | 0 |
| Top-level readback risks | 0 |
| Top-level submit-precondition-satisfied contracts | 0 |
| Top-level bridge-satisfied contracts | 0 |
| Top-level contract overflow scenes | 0 |
| Top-level requirement overflow scenes | 0 |
| Top-level chain overflow scenes | 0 |
| Top-level source-plan overflow scenes | 0 |
| Top-level fallback-bridge overflow scenes | 0 |

Backend role preview policy:

| Role | Contracts | Requirements | Submit preconditions | Upload handles | Barriers | Readback risks | Contract overflow | Requirement overflow | Real submit |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 358 | 172 | 65 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 235 | 264 | 212 | 2 | 24 | 0 | 0 | 0 | 0 |
| `nemap` | 237 | 265 | 212 | 3 | 22 | 0 | 0 | 0 | 0 |

These counts are raw diagnostics and scorecard inputs. They do not imply real
upload ownership, fallback workspace allocation, command emission, fences,
waits, or hardware submit support.

Legal updates to this policy require an intentional change to island resource
contract semantics, resource requirement generation, command island planning,
backend role semantics/caps, planner bug fixes, or a documented hardware target
selection.

Run the drift gate after generating diagnostics:

```sh
python3 tools/fgfx_island_resource_contract_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_ISLAND_RESOURCE_CONTRACT.md \
  --check
```

## Relationship To Adjacent Layers

Resource Requirement Manifest v1 is chain-level: it explains prerequisites for
each chain. Island Resource Contract v1 groups the requirements that already
belong to a hardware island and answers whether the island's submit
preconditions are clean.

Cost Policy Interface v1 and Dry-Run Encode Contract v1 remain unchanged by
this layer. They continue to make per-chain advisory decisions; island
contracts are an additional submit-unit input for future target-specific work.
Abstract Command-List Manifest v1 consumes island contracts plus dry-run encode
reports to describe the backend-neutral packet outline a future submit unit
would need, without emitting real command buffers or changing submit behavior.
Fallback Placement Policy Preview v1 consumes island contracts and abstract
lists to explain whether software fallback can stay ordered, be prerendered,
bridge back into an island, become cache-reuse eligible, or is blocked by
resource/barrier/list preconditions.
Fallback Workspace Budget Preview v1 then consumes those placement rows and
reports conservative temporary-memory and synthetic-composite pressure for
future prerender/bridge/cache candidates without allocating workspace.
