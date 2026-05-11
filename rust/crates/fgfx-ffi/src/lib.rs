//! Placeholder crate for the future Rust/Clang ABI boundary.
//!
//! v0 keeps the Clang/C implementation and Rust implementation independent while
//! sharing concepts and test vectors.  This crate reserves the integration
//! point without freezing an FFI ABI too early.

#![forbid(unsafe_code)]

pub use fgfx_backends as backends;
pub use fgfx_core as core;
pub use fgfx_diagnostics as diagnostics;
