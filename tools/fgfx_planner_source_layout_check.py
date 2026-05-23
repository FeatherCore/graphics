#!/usr/bin/env python3
"""Check FGFX planner source ownership and growth limits."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from fgfx_tool_common import parse_int_cell, parse_markdown_tables


REQUIRED_HEADERS = (
    "Stage",
    "C source",
    "Rust source",
    "C max lines",
    "Rust max lines",
    "Boundary",
)

PLANNER_C_SOURCE_DIR = Path("clang/src/core/planner")
DISPLAY_PLAN_RUST_SOURCE_DIR = Path("rust/crates/fgfx-core/src/display_plan")

RUST_MODULE_RE = re.compile(r"(?m)^\s*mod\s+([A-Za-z_][A-Za-z0-9_]*)\s*;")

HARDWARE_BINDING_RE = re.compile(
    r"(?i)\b(nemap|dma2d|dave2d|vivante|mali|vendor\s+sdk)\b"
)
DIAGNOSTIC_BINDING_RE = re.compile(r"(?i)\b(trace|diagnostics?)\b")
BACKEND_INCLUDE_RE = re.compile(r'#\s*include\s+"[^"]*backends/')
PLANNER_TEXT_INCLUDE_RE = re.compile(r'#\s*include\s+"planner/')


def strip_ticks(value: str) -> str:
    value = value.strip()
    if value.startswith("`") and value.endswith("`"):
        return value[1:-1]
    return value


def path_cell(value: str) -> str | None:
    value = strip_ticks(value)
    if value in ("", "-"):
        return None
    return value


def find_layout_table(architecture_md: Path) -> list[dict[str, str]]:
    tables = parse_markdown_tables(architecture_md)
    required = set(REQUIRED_HEADERS)
    for header, rows in tables:
        if required.issubset(set(header)):
            return rows
    raise ValueError(
        "missing planner source ownership table with headers: "
        + ", ".join(REQUIRED_HEADERS)
    )


def line_count(path: Path) -> int:
    return len(path.read_text(encoding="utf-8").splitlines())


def discover_sources(repo_root: Path, source_dir: Path, suffix: str) -> set[str]:
    path = repo_root / source_dir
    if not path.exists():
        return set()
    return {
        source.relative_to(repo_root).as_posix()
        for source in path.glob(f"*{suffix}")
        if source.is_file()
    }


def check_source(
    repo_root: Path,
    source: str,
    max_lines_cell: str,
    language: str,
) -> list[str]:
    errors: list[str] = []
    path = repo_root / source
    if not path.exists():
        return [f"{language} planner source does not exist: {source}"]

    max_lines_cell = strip_ticks(max_lines_cell)
    if max_lines_cell != "-":
        max_lines = parse_int_cell(max_lines_cell, label=f"{source} max lines")
        count = line_count(path)
        if count > max_lines:
            errors.append(
                f"{source}: {count} lines exceeds planner layout limit {max_lines}"
            )

    text = path.read_text(encoding="utf-8")
    if BACKEND_INCLUDE_RE.search(text):
        errors.append(f"{source}: neutral planner source must not include backends/")
    if HARDWARE_BINDING_RE.search(text):
        errors.append(
            f"{source}: neutral planner source must not mention hardware SDK/IP names"
        )
    if DIAGNOSTIC_BINDING_RE.search(text):
        errors.append(
            f"{source}: neutral planner source must not bind Trace/diagnostics directly"
        )
    if path.suffix == ".inc":
        errors.append(f"{source}: planner stages must be normal .c/.rs modules, not .inc")
    if PLANNER_TEXT_INCLUDE_RE.search(text):
        errors.append(f"{source}: planner stages must not be text-included")
    return errors


def check_source_registration(
    repo_root: Path, c_sources: set[str], rust_sources: set[str]
) -> list[str]:
    errors: list[str] = []
    cmake_text = (repo_root / "CMakeLists.txt").read_text(encoding="utf-8")
    for source in sorted(c_sources):
        if source.endswith(".c") and source not in cmake_text:
            errors.append(f"CMakeLists.txt: missing planner source {source}")

    planner_dir = repo_root / "clang/src/core/planner"
    stale_inc = sorted(path.relative_to(repo_root).as_posix() for path in planner_dir.glob("*.inc"))
    if stale_inc:
        errors.append("planner .inc files are not allowed: " + ", ".join(stale_inc))

    actual_planner_c = discover_sources(repo_root, PLANNER_C_SOURCE_DIR, ".c")
    documented_planner_c = {
        source
        for source in c_sources
        if source.startswith(PLANNER_C_SOURCE_DIR.as_posix() + "/")
        and source.endswith(".c")
    }
    undocumented_planner_c = sorted(actual_planner_c - documented_planner_c)
    if undocumented_planner_c:
        errors.append(
            "planner source ownership table missing C planner source(s): "
            + ", ".join(undocumented_planner_c)
        )

    rust_root = (repo_root / "rust/crates/fgfx-core/src/display_plan.rs").read_text(
        encoding="utf-8"
    )
    if "include!(\"display_plan/" in rust_root:
        errors.append("display_plan.rs must use modules, not include!(\"display_plan/...\")")

    expected_rust = {
        Path(source).stem
        for source in rust_sources
        if source.startswith("rust/crates/fgfx-core/src/display_plan/")
    }
    actual_rust = set(RUST_MODULE_RE.findall(rust_root))
    missing_rust = sorted(expected_rust - actual_rust)
    unexpected_rust = sorted(actual_rust - expected_rust)
    if missing_rust:
        errors.append("display_plan.rs: missing modules: " + ", ".join(missing_rust))
    if unexpected_rust:
        errors.append("display_plan.rs: unexpected modules: " + ", ".join(unexpected_rust))

    actual_display_plan_rust = discover_sources(
        repo_root, DISPLAY_PLAN_RUST_SOURCE_DIR, ".rs"
    )
    documented_display_plan_rust = {
        source
        for source in rust_sources
        if source.startswith(DISPLAY_PLAN_RUST_SOURCE_DIR.as_posix() + "/")
        and source.endswith(".rs")
    }
    undocumented_display_plan_rust = sorted(
        actual_display_plan_rust - documented_display_plan_rust
    )
    if undocumented_display_plan_rust:
        errors.append(
            "planner source ownership table missing Rust display_plan source(s): "
            + ", ".join(undocumented_display_plan_rust)
        )
    return errors


def run_check(repo_root: Path, architecture_md: Path) -> list[str]:
    rows = find_layout_table(architecture_md)
    errors: list[str] = []
    c_sources: set[str] = set()
    rust_sources: set[str] = set()

    for row in rows:
        boundary = strip_ticks(row["Boundary"])
        if boundary != "neutral-planner":
            errors.append(
                f"{row['Stage']}: Boundary must stay `neutral-planner`, got {row['Boundary']}"
            )

        c_source = path_cell(row["C source"])
        if c_source is not None:
            c_sources.add(c_source)
            errors.extend(
                check_source(repo_root, c_source, row["C max lines"], "C")
            )

        rust_source = path_cell(row["Rust source"])
        if rust_source is not None:
            rust_sources.add(rust_source)
            errors.extend(
                check_source(repo_root, rust_source, row["Rust max lines"], "Rust")
            )

    errors.extend(check_source_registration(repo_root, c_sources, rust_sources))
    return errors


def resolve_path(repo_root: Path, path: Path) -> Path:
    return path if path.is_absolute() else repo_root / path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--architecture-md", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    architecture_md = resolve_path(repo_root, args.architecture_md)

    errors = run_check(repo_root, architecture_md)
    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0

    print("FGFX planner source layout check passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
