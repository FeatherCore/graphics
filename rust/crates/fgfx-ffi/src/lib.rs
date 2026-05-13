//! FGFX source note / FGFX 源码说明:
//! FFI boundary placeholder; keep Rust/C contracts explicit here.
//! FFI 边界占位；这里必须明确 Rust/C 契约。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

//! Placeholder crate for the future Rust/Clang ABI boundary.
//!
//! v0 keeps the Clang/C implementation and Rust implementation independent while
//! sharing concepts and test vectors.  This crate reserves the integration
//! point without freezing an FFI ABI too early.

#![forbid(unsafe_code)]

pub use fgfx_backends as backends;
pub use fgfx_core as core;
pub use fgfx_diagnostics as diagnostics;
