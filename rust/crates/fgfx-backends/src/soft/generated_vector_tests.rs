//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;
use fgfx_core::*;

// The generated module is included from OUT_DIR so vector corpus changes do not
// require editing this source file directly.
//
// 生成模块从 OUT_DIR include，vector corpus 变化不需要直接修改这个源文件。
include!(concat!(env!("OUT_DIR"), "/fgfx_vector_tests.rs"));
