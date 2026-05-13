# FGFX Resource Requirement Manifest

Version: `v1`
Status: current analysis contract

This document defines the current resource-requirement manifest scaffold.
It is analysis and diagnostics only: it does not allocate uploads, create
backend handles, change pass order, execute fallback surfaces, submit hardware,
or alter rendered pixels.

中文：本文定义当前 resource-requirement manifest scaffold。它只用于分析和诊断；
不会分配 upload、创建 backend handle、改变 pass 顺序、执行 fallback surface、提交硬件
或改变渲染像素。

## Scope

The manifest is built from already prepared planning data:

- `FramePlan`
- `CommandChainPlan`
- `CommandIslandPlan`
- `CommandChainReadinessPlan`

It records compact per-chain requirements needed before a future backend submit
contract can consume a chain or island. It does not rerun planner
classification and does not make scheduling decisions.

## Requirement Kinds

| Kind | Meaning |
| --- | --- |
| `gpu_read_resource` | A command input has a stable resource id/generation and would need GPU-read ownership. |
| `gpu_write_target` | A native hardware chain would need a GPU-write target. Current v1 records this as anonymous because the final target handle is not part of the chain plan contract. |
| `upload_handle` | A resource-backed input would need a future opaque backend upload handle. |
| `barrier` | The chain has a barrier/cache/ownership precondition. |
| `fallback_surface` | The chain needs virtual fallback-surface workspace metadata. |
| `synthetic_composite` | The chain needs synthetic composite metadata to bridge fallback output. |
| `readback_risk` | The chain/fallback path may require CPU readback and is not a submit candidate. |

## Diagnostics

Generated diagnostics include top-level `resource_requirements` for the
executed soft-oracle path, plus one `resource_requirements` object in each
backend role preview. The object contains summary counts, overflow/source flags,
and compact items carrying chain index, island index, graph pass index, pass/op
index, command kind, resource id/generation, anonymous marker, desired access,
completed access, and fallback/barrier counts.

Current `check-all --diag` baseline:

| Metric | Current |
| --- | ---: |
| Scenes with manifest diagnostics | 169 |
| Graph manifest scenes | 56 |
| Top-level manifest items | 130 |
| Top-level GPU-read resources | 65 |
| Top-level upload-handle requirements | 65 |
| Top-level requirement overflow scenes | 0 |
| Blitter2D-like preview requirements | 676 |
| Blitter2D-like preview GPU-write targets | 236 |
| Blitter2D-like preview barrier requirements | 238 |
| Nema-like preview requirements | 630 |
| Nema-like preview GPU-write targets | 237 |
| Nema-like preview barrier requirements | 223 |

`soft` remains the software-oracle baseline. `trace` may report diagnostic
classification requirements, but it is diagnostics-only and never a hardware
submit candidate. Blitter2D-like and Nema-like remain non-submit command-encoder
scaffolds until a concrete hardware target is selected.

Island Resource Contract v1 consumes this chain-level manifest and groups only
requirements that belong to hardware islands. See
[FGFX_ISLAND_RESOURCE_CONTRACT.md](FGFX_ISLAND_RESOURCE_CONTRACT.md) for the
island-level submit-precondition scaffold. Abstract Command-List Manifest v1
then combines island contracts with dry-run encode rows to produce
backend-neutral target/resource/barrier/fallback/command packet markers.
Fallback Placement Policy Preview v1 consumes the same resource-derived
contracts and abstract lists to explain fallback bridge/cache/blocker policy
without changing resource ownership or allocation.
