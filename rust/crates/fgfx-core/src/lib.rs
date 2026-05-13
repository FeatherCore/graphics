#![forbid(unsafe_code)]
//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

mod backend;
mod display_plan;
mod error;
mod geometry;
mod resources;
mod types;

#[cfg(test)]
mod tests;

pub use backend::*;
pub use display_plan::*;
pub use error::*;
pub use geometry::*;
pub use resources::*;
pub use types::*;
