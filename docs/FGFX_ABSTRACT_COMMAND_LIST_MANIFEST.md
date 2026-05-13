# FGFX Abstract Command-List Manifest

Version: `v1`
Status: current analysis contract

This document defines the current abstract command-list manifest. It is an
analysis-only layer above dry-run encode and island resource contracts. It does
not emit backend command buffers, allocate resources, upload data, submit work,
change planner decisions, change pass order, alter rendering, change caps,
change Trace runtime events, change vectors, or change golden pixels.

中文：本文定义当前的抽象 command-list manifest。它只是在 dry-run encode
和 island resource contract 之上的分析层，用来描述未来硬件 submit 可能需要的
backend-neutral packet 形状；它不会生成真实命令缓冲、分配资源、上传数据、提交硬件，
也不会改变 planner、pass 顺序、渲染、caps、Trace runtime event、vector 或 golden pixel。

## Scope

Abstract Command-List Manifest v1 answers one question per hardware island:

> What backend-neutral packet shape would a future hardware submit unit need?

The builder consumes already prepared artifacts:

- `DisplayList`
- `CommandChainPlan`
- `CommandIslandPlan`
- `CommandIslandResourceContractPlan`
- `DryRunEncodeReport`

It emits one abstract list for each island resource contract. The rows are
markers only: they describe target bindings, resource/upload placeholders,
barriers, fallback bridge markers, readback blockers, and ordered command
packets. They are not SDK packets and are not executable command buffers.

## Packet Vocabulary

| Packet kind | Meaning |
| --- | --- |
| `bind_target` | A GPU-write target precondition for the island. |
| `bind_resource` | A GPU-read resource or future upload-handle placeholder. |
| `barrier` | A barrier/cache/ownership precondition. |
| `command` | A planned command in stable chain/op order. |
| `fallback_surface` | A virtual independent fallback surface marker. |
| `fallback_composite` | A synthetic composite marker that bridges fallback output back into native work. |
| `readback_blocker` | A readback-risk marker that prevents future-submit readiness. |

Lists use these status values:

| Status | Meaning |
| --- | --- |
| `ready` | The island contract preconditions are satisfied and every native chain in the island has an `encoded` dry-run row. This is still future-submit readiness only. |
| `blocked` | The island exists but current analysis reports a blocker. Marker packets may still be present for diagnostics. |
| `skipped` | The role/path is baseline-only, role-excluded, or otherwise not a future hardware submit candidate. |

## Blockers

| Blocker | Meaning |
| --- | --- |
| `role_excluded` | The role is a baseline such as `soft` or `trace`. |
| `dry_run_not_encoded` | A native chain in the island did not dry-run as `encoded`. |
| `missing_upload_handle` | A future backend upload handle would be required. |
| `barrier_required` | Barrier/cache/ownership work is still a precondition. |
| `readback_risk` | Readback risk prevents future-submit readiness. |
| `fallback_bridge_required` | Fallback bridge metadata is required before the island can be ready. |
| `capability_blocker` | Capability-rule analysis blocks at least one command. |
| `resource_contract_blocker` | Island resource contract blockers are present. |
| `command_list_unavailable` | The role/path cannot produce command-list-shaped work. |
| `command_capacity` | Command capacity pressure blocks readiness. |
| `source_overflow` | A source analysis artifact overflowed. |
| `list_capacity_overflow` | Caller-owned abstract-list storage was too small. |
| `packet_capacity_overflow` | Caller-owned packet storage was too small. |

## Diagnostics

Generated diagnostics include top-level `abstract_command_lists` for the
executed soft-oracle path and `backend_previews[*].abstract_command_lists` for
each current backend role preview. The generated summary includes aggregate
`abstract_command_list_stat_totals`, overflow scene lists, per-role totals, and
raw scorecard fields.

The following tables are the drift policy consumed by
`tools/fgfx_abstract_command_list_drift_check.py`. Top-level counts are exact,
`soft`/`trace` role counts are exact, candidate ready counts are floors, and
candidate list/packet/blocker/overflow counts are ceilings. Packet and
packet-kind counts are pressure ceilings only; they are not performance
rankings.

Top-level executed soft-oracle path:

| Metric | Count |
| --- | ---: |
| Scenes with abstract command-list diagnostics | 169 |
| Lists | 0 |
| Packets | 0 |
| Ready | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Role excluded | 0 |
| Missing upload handle | 0 |
| Barrier required | 0 |
| Capability blocker | 0 |
| Resource-contract blocker | 0 |
| Readback risk | 0 |
| List capacity overflow | 0 |
| Packet capacity overflow | 0 |
| Overflow scenes | 0 |

Backend role preview baseline:

| Role | Lists | Ready | Blocked | Skipped | Ready for future submit | Packets | Bind target | Bind resource | Barrier packets | Command packets | Missing upload | Barrier required | Capability blocker | Resource-contract blocker | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 228 | 0 | 0 | 228 | 0 | 1427 | 228 | 130 | 0 | 1069 | 56 | 0 | 0 | 56 | 0 | 0 |
| `blitter2d` | 235 | 211 | 24 | 0 | 211 | 544 | 236 | 4 | 22 | 280 | 2 | 21 | 0 | 23 | 0 | 0 |
| `nema` | 237 | 208 | 29 | 0 | 208 | 597 | 237 | 6 | 22 | 332 | 3 | 22 | 0 | 25 | 0 | 0 |

Trace remains diagnostics-only: skipped abstract lists are classification
artifacts, not hardware submit candidates. Blitter2D-like and Nema-like ready
lists are non-submit future-submit readiness markers only.

## Relationship To Adjacent Layers

Island Resource Contract v1 groups resource/barrier/fallback preconditions by
hardware island. Dry-Run Encode Contract v1 decides whether each native chain is
command-list-shaped. Abstract Command-List Manifest v1 combines those two views
into a backend-neutral packet outline for future target-specific work.
Fallback Placement Policy Preview v1 consumes the same island contracts and
abstract lists to explain whether software fallback can preserve, bridge, or
block a hardware island. It does not change abstract-list readiness.
Fallback Workspace Budget Preview v1 consumes fallback placement rows and
reports temporary-byte/composite pressure without changing abstract-list packet
order, readiness, or future-submit markers.

[FGFX_COMMAND_LIST_CAPACITY_SPLIT.md](FGFX_COMMAND_LIST_CAPACITY_SPLIT.md)
layers on top of this manifest to preview capacity-driven cuts without
rewriting packet order or inserting real backend commands.

[FGFX_ENCODE_ADAPTER_CONTRACT.md](FGFX_ENCODE_ADAPTER_CONTRACT.md) layers on
top of this manifest and the split plan to preview whether a future
backend-specific adapter could walk ready split segments in packet order. It is
still analysis-only and does not emit real command buffers.

Backend Candidate Scorecard v1 carries raw abstract-list counts as decision
inputs, but v1 adds no weighted ranking and no hard gate for these fields.

## Legal Updates

Abstract command-list drift changes are legitimate when the same change
intentionally updates one of these inputs:

- backend role semantics or caps
- dry-run encode decisions
- island resource contract grouping or blockers
- abstract packet vocabulary or manifest capacity policy
- planner bug fixes that deliberately change chain/island output
- concrete hardware target selection with documented evidence

Otherwise, abstract command-list output should be treated as a regression
signal in generated diagnostics and backend candidate scorecard summaries.
Selected Candidate Execution Manifest v1 uses the selected role's abstract-list
readiness and encode-adapter rows to summarize the future handoff for each
scene. The detailed abstract packets remain in `backend_previews[*]`.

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
python3 tools/fgfx_abstract_command_list_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_ABSTRACT_COMMAND_LIST_MANIFEST.md \
  --check
```
