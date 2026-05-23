# FGFX Backend Compatibility Matrix

This matrix describes the backend compatibility contract for the backends that
exist in the tree today. It is not a hardware support claim, SDK binding,
register emulator, or real submit path.
Target selection policy lives in
`docs/FGFX_HARDWARE_TARGET_SELECTION.md`; the current target state is
unselected.

中文：本矩阵只描述当前代码树中已经存在的 backend role 兼容性。它不是硬件支持声明、
SDK 绑定、寄存器模拟器或真实 submit 路径。硬件目标选择策略见
`docs/FGFX_HARDWARE_TARGET_SELECTION.md`，当前状态仍是未选择目标。

Run the drift check after changing backend caps, backend docs, or this matrix:

```sh
python3 tools/fgfx_backend_matrix_check.py \
  --repo-root . \
  --matrix-md docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md \
  --check
```

## Status Vocabulary

| Status | Meaning |
| --- | --- |
| `software oracle` | Renders pixels through the reference CPU renderer and defines correctness. |
| `trace only` | Records plan, pass, barrier, fallback, and hazard events; does not render pixels. |
| `native encode` | Encodes the operation family into an in-memory backend command scaffold. |
| `software handoff` | Emits an explicit software handoff marker for non-native planned work. |
| `fallback surface/composite` | Emits virtual fallback-surface and synthetic-composite metadata. |
| `unsupported` | Reports or records explicit unsupported work instead of silent success. |
| `not claimed` | Capability is intentionally disabled or not promised by the backend. |

`DecomposedHardware` and `ConvertThenHardware` remain reserved planner outcomes
in the C and Rust contracts. Current backends do not produce those outcomes.

## Backend Summary

| Backend | C entrypoint | Rust entrypoint | Caps source | Pixel rendering | Command/trace output | Real submit |
| --- | --- | --- | --- | --- | --- | --- |
| `soft reference` | `fgfx_soft_backend()` | `SoftBackend` | built-in full soft caps | `software oracle` | `not claimed` | `no` |
| `Trace diagnostics` | `fgfx_trace_backend_init()` | `TraceBackend::new()` | caller-supplied caps | `trace only` | trace events | `no` |
| `Blitter2D-like` | `fgfx_blitter2d_backend_init()` | `Blitter2dBackend::dma2d_like()` | caller/default narrow 2D caps | `unsupported` | command buffer | `no` |
| `nemap` | `fgfx_nemap_backend_init()` | `NemapBackend::gfx_like()` | caller/default 2D command-list caps | `unsupported` | command list | `no` |

## Operation Family Compatibility

| Operation family | `soft reference` | `Trace diagnostics` | `Blitter2D-like` | `nemap` |
| --- | --- | --- | --- | --- |
| 2D clear/fill | `software oracle` | `trace only` | `native encode` | `native encode` |
| 2D stroke/line | `software oracle` | `trace only` | `software handoff` | `native encode` |
| 2D state clip | `software oracle` | `trace only` | `native encode` | `native encode` |
| 2D transforms/opacity/layers | `software oracle` | `trace only` | `software handoff` | `opacity subset; transform/layer handoff` |
| Gradients and masks | `software oracle` | `trace only` | `software handoff` | `native encode` |
| Paths and styled shapes | `software oracle` | `trace only` | `software handoff` | `software handoff` |
| Basic blit | `software oracle` | `trace only` | `native encode` | `native encode` |
| Scaled or affine blit | `software oracle` | `trace only` | `software handoff` | `native encode` |
| 3D primitives/resources/materials | `software oracle` | `trace only` | `software handoff` | `software handoff` |
| Render-target feedback | `software oracle` | `trace only` | `software handoff` | `software handoff` |
| Independent fallback surfaces | `software oracle` | `trace only` | `not claimed` | `fallback surface/composite` |
| Unsupported pass markers | `unsupported` | `unsupported` | `unsupported` | `unsupported` |

## Notes

- `soft reference` is the only backend in this matrix that renders pixels.
- Trace, Blitter2D-like, and nemap backends are validation scaffolds. They
  are useful for planner, encoder, and diagnostics contracts, but no concrete
  hardware target is selected yet. NEMAP has an explicit platform-ops submit
  scaffold, but its C register/platform symbols are private to backend sources
  and host tools, with STM32 glue excluded from the default build unless
  `FGFX_WITH_NEMAP_STM32=ON`. The backend matrix keeps real submit frozen at
  `no` until the hardware-target gate is intentionally updated.
- The C Blitter2D-like and nemap initializers accept caller-provided caps.
  The matrix records the current backend family behavior and Rust defaults, not
  a chip-specific capability table.
- Hardware-shaped backends must not advertise a capability until their encoder
  can preserve FGFX correctness for that operation family.
