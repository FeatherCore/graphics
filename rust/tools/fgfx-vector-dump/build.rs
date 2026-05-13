//! FGFX source note / FGFX 源码说明:
//! Host-side Rust tooling/build glue; generated OUT_DIR files are not hand-edited.
//! 主机侧 Rust 工具/构建胶水；OUT_DIR 生成文件不手工编辑。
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
    // Keep Rust vector dumps generated from the same JSON corpus as C. This
    // preserves strict diagnostics comparison between both implementations.
    //
    // Rust vector dump 与 C 使用同一 JSON corpus 生成，保证两端 diagnostics 可严格
    // 比较。
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let root = manifest_dir.join("../../..");
    let script = root.join("tools/fgfx_vector_codegen.py");
    let input = root.join("tests/vectors");
    let output = PathBuf::from(env::var("OUT_DIR").unwrap()).join("fgfx_vector_scenes.rs");

    println!("cargo:rerun-if-changed={}", script.display());
    rerun_for_json(&input);

    let status = Command::new("python3")
        .arg(&script)
        .arg("--lang")
        .arg("rust-scenes")
        .arg("--input")
        .arg(&input)
        .arg("--output")
        .arg(&output)
        .status()
        .expect("failed to run fgfx vector scene codegen");

    assert!(status.success(), "fgfx vector scene codegen failed");
}
