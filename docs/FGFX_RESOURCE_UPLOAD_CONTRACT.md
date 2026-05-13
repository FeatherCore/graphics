# FGFX Resource Upload Contract

Resource Upload Contract v1 defines the metadata boundary between a
CPU-visible FGFX resource and a future backend-owned upload handle. It is an
additive scaffold only: it does not upload bytes, bind hardware SDKs, submit
queues, change planner behavior, or alter rendering output.

中文：Resource Upload Contract 定义 CPU 可见 FGFX resource 与未来 backend-owned
upload handle 之间的元数据边界。它只是增量 scaffold：不会上传字节、绑定硬件 SDK、
提交队列、改变 planner 行为或改变渲染输出。

## Contract

FGFX resources remain identified by `resource_id` and `generation`. A backend
upload handle is separate opaque state scoped by a non-zero backend id:

```text
CPU-visible resource identity
  resource_id + generation + kind + format/shape metadata

future backend upload identity
  backend_id + opaque handle + prepared GPU access
```

The current public helpers create upload descriptors from either a surface or
a registry entry. Surface descriptors prepare the surface through the existing
barrier model before the descriptor is returned. For example, a CPU-written
surface prepared for `GPU_READ` emits `FlushCpu + OwnershipTransfer`, clears
the CPU dirty bit, and records that the descriptor is prepared for GPU read.
If barrier storage overflows, the descriptor records that overflow so a later
backend can choose a conservative platform sync.

## Validity Rules

- Backend id `0` is invalid.
- Opaque handle `0` is invalid.
- Anonymous resources are invalid: `resource_id` and `generation` must both be
  non-zero.
- Upload descriptors require GPU access: `GPU_READ`, `GPU_WRITE`, or both.
- Cache lookup requires exact backend id, resource id, generation, and
  prepared GPU access.
- Storing a handle for the same backend/resource replaces the previous entry,
  including generation and handle.
- Invalidating a resource clears all cached upload handles for that resource.

## Current Scope

The C API exposes caller-owned `fgfx_resource_upload_cache_t` storage and
helpers for descriptor creation, store, lookup, clear, and invalidation. Rust
exposes the same model through `ResourceUploadBackend`, `ResourceUploadDesc`,
`ResourceUploadEntry`, and `ResourceUploadCache` in `fgfx-core`.

No current backend consumes these handles. The soft backend remains the pixel
correctness oracle, Trace remains diagnostics-only, and the Blitter2D-like and
Nema-like scaffolds continue to emit only their existing command/diagnostic
records.
