//! FGFX source note / FGFX 源码说明:
//! Host-side Rust build glue; generated OUT_DIR files are not hand-edited.
//! 主机侧 Rust 构建胶水；OUT_DIR 生成文件不手工编辑。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

fn rerun_for_json(dir: &Path) {
    println!("cargo:rerun-if-changed={}", dir.display());
    if let Ok(entries) = fs::read_dir(dir) {
        for entry in entries.flatten() {
            let path = entry.path();
            if path.is_dir() {
                rerun_for_json(&path);
            } else if path.extension().and_then(|s| s.to_str()) == Some("json") {
                println!("cargo:rerun-if-changed={}", path.display());
            }
        }
    }
}

fn main() {
    // Build scripts are allowed to generate test modules under OUT_DIR only;
    // the checked-in wrapper remains the stable hand-written boundary.
    //
    // build script 只能在 OUT_DIR 下生成测试模块；仓库中的 wrapper 才是稳定的
    // 手写边界。
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let root = manifest_dir.join("../../..");
    let script = root.join("tools/fgfx_vector_codegen.py");
    let input = root.join("tests/vectors");
    let output = PathBuf::from(env::var("OUT_DIR").unwrap()).join("fgfx_vector_tests.rs");

    println!("cargo:rerun-if-changed={}", script.display());
    rerun_for_json(&input);

    let status = Command::new("python3")
        .arg(&script)
        .arg("--lang")
        .arg("rust")
        .arg("--input")
        .arg(&input)
        .arg("--output")
        .arg(&output)
        .status()
        .expect("failed to run fgfx vector codegen");

    assert!(status.success(), "fgfx vector codegen failed");
}
