#!/usr/bin/env python3
"""Unit checks for FGFX planner source-layout ownership gates."""

from __future__ import annotations

import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_planner_source_layout_check  # noqa: E402


def write_file(root: Path, relative: str, text: str) -> None:
    path = root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def write_repo(root: Path, *, extra_c: bool = False, extra_rust: bool = False) -> None:
    write_file(
        root,
        "docs/FGFX_ARCHITECTURE.md",
        """# Test Architecture

| Stage | C source | Rust source | C max lines | Rust max lines | Boundary |
| --- | --- | --- | --- | --- | --- |
| sample stage | `clang/src/core/planner/fgfx_planner_sample.c` | `rust/crates/fgfx-core/src/display_plan/sample.rs` | `20` | `20` | `neutral-planner` |
""",
    )
    write_file(
        root,
        "CMakeLists.txt",
        "add_library(fgfx clang/src/core/planner/fgfx_planner_sample.c)\n",
    )
    write_file(root, "clang/src/core/planner/fgfx_planner_sample.c", "void f(void) {}\n")
    write_file(root, "rust/crates/fgfx-core/src/display_plan.rs", "mod sample;\n")
    write_file(root, "rust/crates/fgfx-core/src/display_plan/sample.rs", "pub fn f() {}\n")
    if extra_c:
        write_file(
            root,
            "clang/src/core/planner/fgfx_planner_extra.c",
            "void extra(void) {}\n",
        )
    if extra_rust:
        write_file(
            root,
            "rust/crates/fgfx-core/src/display_plan/extra.rs",
            "pub fn extra() {}\n",
        )


def run_layout_check(root: Path) -> list[str]:
    return fgfx_planner_source_layout_check.run_check(
        root, root / "docs/FGFX_ARCHITECTURE.md"
    )


def test_checker_accepts_registered_sources() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        write_repo(root)
        assert run_layout_check(root) == []


def test_checker_rejects_unregistered_c_source() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        write_repo(root, extra_c=True)
        errors = run_layout_check(root)
        assert (
            "planner source ownership table missing C planner source(s): "
            "clang/src/core/planner/fgfx_planner_extra.c"
        ) in errors


def test_checker_rejects_unregistered_rust_source() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        write_repo(root, extra_rust=True)
        errors = run_layout_check(root)
        assert (
            "planner source ownership table missing Rust display_plan source(s): "
            "rust/crates/fgfx-core/src/display_plan/extra.rs"
        ) in errors


def main() -> None:
    test_checker_accepts_registered_sources()
    test_checker_rejects_unregistered_c_source()
    test_checker_rejects_unregistered_rust_source()


if __name__ == "__main__":
    main()
