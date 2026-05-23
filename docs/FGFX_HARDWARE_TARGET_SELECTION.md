# FGFX Hardware Target Selection

This document records the current hardware target selection gate for FGFX. It is
a host-side project policy and drift-check target; it is not a runtime API,
hardware support matrix, SDK binding, register emulator, or submit path.

中文：本文记录 FGFX 当前硬件目标选择门禁。它是宿主侧项目策略和 drift-check
目标，不是运行时 API、硬件支持矩阵、SDK 绑定、寄存器模拟器或 submit 路径。
当前选定目标仍为 `none`，硬件相关能力必须保持冻结。

Run the drift check after changing this document, backend compatibility docs, or
hardware-shaped backend scope:

```sh
python3 tools/fgfx_hardware_target_gate_check.py \
  --repo-root . \
  --target-md docs/FGFX_HARDWARE_TARGET_SELECTION.md \
  --matrix-md docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md \
  --check
```

## Current Target State

| Field | Value |
| --- | --- |
| Selected target | `none` |
| Target evidence bundle | `none` |
| Hardware submit | `none` |
| Register emulator | `none` |
| Vendor SDK binding | `none` |
| Target-specific caps | `none` |

## Frozen Backend Roles

| Backend | Role | Real submit |
| --- | --- | --- |
| `soft reference` | correctness oracle and golden pixel source | `no` |
| `Trace diagnostics` | host-side diagnostics and plan/graph audit path | `no` |
| `Blitter2D-like` | narrow 2D command-buffer validation scaffold | `no` |
| `nemap` | richer 2D command-list validation scaffold | `no` |

The backend compatibility matrix remains the operation-family reference for
these rows. This gate only records that no current backend is selected as a real
hardware target and no current backend may submit work to hardware.

NEMAP's C register/platform contract is intentionally private to backend
sources, tests, and host diagnostics while this gate stays frozen. STM32 NEMAP
platform glue is excluded from the default CMake build and is available only
when `FGFX_WITH_NEMAP_STM32=ON` is requested for target bring-up validation.

## Pre-Selection Policy

| Policy | Status |
| --- | --- |
| Docs and host drift checks | `allowed` |
| Software oracle work | `allowed` |
| Planner and diagnostics analysis | `allowed` |
| Tests that do not expand hardware behavior | `allowed` |
| New chip-specific caps | `disallowed` |
| Vendor SDK bindings | `disallowed` |
| Real submit/wait/fence/cache hooks | `disallowed` |
| Register emulators | `disallowed` |
| Backend capability expansion | `disallowed` |
| Vector growth outside convergence policy | `disallowed` |

## Required Unfreeze Evidence

| Evidence | Required before unfreeze |
| --- | --- |
| Concrete vendor/IP/version | `required` |
| Public docs or SDK reference | `required` |
| Command model | `required` |
| Memory/cache/fence/submit model | `required` |
| Format matrix | `required` |
| Explicit C/Rust caps mapping | `required` |
| Fallback/unsupported policy | `required` |
| Software-oracle validation plan | `required` |

Future hardware work must update this document and the checker in the same
change that selects a target. Until then, Blitter2D-like and nemap backends
remain validation scaffolds only.
