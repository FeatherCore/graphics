#!/usr/bin/env python3
"""Audit generated vector scene code for public API construction paths."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


RUST_FORBIDDEN = (
    "commands.push(Command::",
    ".commands.push(Command::",
)

C_FORBIDDEN = (
    "fgfx_command_t",
)


def run_codegen(root: Path, lang: str, input_dir: Path, output: Path) -> None:
    # 中文：audit 先重新生成代码，避免只检查过期的 build 产物。
    # EN: The audit regenerates code first so it does not inspect stale build
    #     artifacts.
    subprocess.run(
        [
            sys.executable,
            str(root / "tools" / "fgfx_vector_codegen.py"),
            "--lang",
            lang,
            "--input",
            str(input_dir),
            "--output",
            str(output),
        ],
        check=True,
    )


def assert_absent(path: Path, tokens: tuple[str, ...]) -> None:
    # 中文：禁止生成代码直接构造内部 command 类型，必须走 public helper 路径。
    # EN: Generated code must not construct internal command types directly; it
    #     must use public helper paths.
    text = path.read_text(encoding="utf-8")
    for token in tokens:
        if token in text:
            raise SystemExit(f"{path}: generated code contains forbidden token {token!r}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--input", default="tests/vectors", type=Path)
    parser.add_argument("--work-dir", required=True, type=Path)
    args = parser.parse_args()

    root = args.root.resolve()
    input_dir = args.input if args.input.is_absolute() else root / args.input
    work_dir = args.work_dir.resolve()
    work_dir.mkdir(parents=True, exist_ok=True)

    clang_scenes = work_dir / "fgfx_vector_scenes.inc"
    rust_scenes = work_dir / "fgfx_vector_scenes.rs"
    run_codegen(root, "clang-scenes", input_dir, clang_scenes)
    run_codegen(root, "rust-scenes", input_dir, rust_scenes)

    assert_absent(clang_scenes, C_FORBIDDEN)
    assert_absent(rust_scenes, RUST_FORBIDDEN)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
