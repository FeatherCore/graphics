#!/usr/bin/env python3
"""Check the hand-authored FGFX backend compatibility matrix."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from fgfx_tool_common import parse_markdown_tables


# 中文：这个脚本锁住“当前已有 backend 角色”，不是硬件支持承诺。
# EN: This script locks the current backend roles; it is not a hardware support
#     promise.
EXPECTED_BACKEND_SUMMARY = {
    "soft reference": {
        "C entrypoint": "`fgfx_soft_backend()`",
        "Rust entrypoint": "`SoftBackend`",
        "Caps source": "built-in full soft caps",
        "Pixel rendering": "`software oracle`",
        "Command/trace output": "`not claimed`",
        "Real submit": "`no`",
    },
    "Trace diagnostics": {
        "C entrypoint": "`fgfx_trace_backend_init()`",
        "Rust entrypoint": "`TraceBackend::new()`",
        "Caps source": "caller-supplied caps",
        "Pixel rendering": "`trace only`",
        "Command/trace output": "trace events",
        "Real submit": "`no`",
    },
    "Blitter2D-like": {
        "C entrypoint": "`fgfx_blitter2d_backend_init()`",
        "Rust entrypoint": "`Blitter2dBackend::dma2d_like()`",
        "Caps source": "caller/default narrow 2D caps",
        "Pixel rendering": "`unsupported`",
        "Command/trace output": "command buffer",
        "Real submit": "`no`",
    },
    "Nema-like": {
        "C entrypoint": "`fgfx_nema_backend_init()`",
        "Rust entrypoint": "`NemaBackend::gfx_like()`",
        "Caps source": "caller/default 2D command-list caps",
        "Pixel rendering": "`unsupported`",
        "Command/trace output": "command list",
        "Real submit": "`no`",
    },
}


EXPECTED_OPERATION_MATRIX = {
    "2D clear/fill": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`native encode`",
        "Nema-like": "`native encode`",
    },
    "2D stroke/line": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`native encode`",
    },
    "2D state clip": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`native encode`",
        "Nema-like": "`native encode`",
    },
    "2D transforms/opacity/layers": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`software handoff`",
    },
    "Gradients and masks": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`native encode`",
    },
    "Paths and styled shapes": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`software handoff`",
    },
    "Basic blit": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`native encode`",
        "Nema-like": "`native encode`",
    },
    "Scaled or affine blit": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`native encode`",
    },
    "3D primitives/resources/materials": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`software handoff`",
    },
    "Render-target feedback": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`software handoff`",
        "Nema-like": "`software handoff`",
    },
    "Independent fallback surfaces": {
        "soft reference": "`software oracle`",
        "Trace diagnostics": "`trace only`",
        "Blitter2D-like": "`not claimed`",
        "Nema-like": "`fallback surface/composite`",
    },
    "Unsupported pass markers": {
        "soft reference": "`unsupported`",
        "Trace diagnostics": "`unsupported`",
        "Blitter2D-like": "`unsupported`",
        "Nema-like": "`unsupported`",
    },
}


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def parse_c_caps_fields(header: Path) -> list[str]:
    # 中文：C/Rust caps 字段名必须同步，否则 role preview 和 scorecard 会失真。
    # EN: C/Rust caps field names must stay in sync or role previews and
    #     scorecards become misleading.
    text = read_text(header)
    end_match = re.search(r"\}\s*fgfx_caps_t;", text)
    if not end_match:
        raise ValueError(f"could not find fgfx_caps_t in {header}")
    start = text.rfind("typedef struct", 0, end_match.start())
    if start < 0:
        raise ValueError(f"could not find fgfx_caps_t opening typedef in {header}")
    body_match = re.search(r"typedef struct\s*\{(?P<body>.*)$", text[start:end_match.start()], re.S)
    if not body_match:
        raise ValueError(f"could not parse fgfx_caps_t body in {header}")
    fields: list[str] = []
    for line in body_match.group("body").splitlines():
        field = re.match(r"\s*(?:bool|uint32_t)\s+([A-Za-z_][A-Za-z0-9_]*)\s*;", line)
        if field:
            fields.append(field.group(1))
    if not fields:
        raise ValueError(f"no fgfx_caps_t fields found in {header}")
    return fields


def parse_rust_caps_fields(path: Path) -> list[str]:
    text = read_text(path)
    match = re.search(r"pub struct Caps\s*\{(?P<body>.*?)\n\}", text, re.S)
    if not match:
        raise ValueError(f"could not find Rust Caps in {path}")
    fields: list[str] = []
    for line in match.group("body").splitlines():
        field = re.match(r"\s*pub\s+([A-Za-z_][A-Za-z0-9_]*)\s*:", line)
        if field:
            fields.append(field.group(1))
    if not fields:
        raise ValueError(f"no Rust Caps fields found in {path}")
    return fields


def find_table(
    tables: list[tuple[list[str], list[dict[str, str]]]],
    required_headers: tuple[str, ...],
) -> list[dict[str, str]]:
    required = set(required_headers)
    for header, rows in tables:
        if required.issubset(set(header)):
            return rows
    raise ValueError(f"missing Markdown table with headers: {', '.join(required_headers)}")


def strip_ticks(value: str) -> str:
    value = value.strip()
    if value.startswith("`") and value.endswith("`"):
        return value[1:-1]
    return value


def check_caps(repo_root: Path) -> list[str]:
    c_fields = parse_c_caps_fields(repo_root / "clang/include/fgfx/fgfx.h")
    rust_fields = parse_rust_caps_fields(repo_root / "rust/crates/fgfx-core/src/backend.rs")
    if c_fields == rust_fields:
        return []

    errors = ["C fgfx_caps_t fields and Rust Caps fields diverge"]
    c_only = [field for field in c_fields if field not in rust_fields]
    rust_only = [field for field in rust_fields if field not in c_fields]
    if c_only:
        errors.append("  C only: " + ", ".join(c_only))
    if rust_only:
        errors.append("  Rust only: " + ", ".join(rust_only))
    if not c_only and not rust_only:
        errors.append("  same field names but different order")
    return errors


def check_backend_summary(tables: list[tuple[list[str], list[dict[str, str]]]]) -> list[str]:
    # 中文：矩阵是手写文档；checker 只验证当前四个角色没有漂移。
    # EN: The matrix is hand-authored; the checker only verifies the four
    #     current roles have not drifted.
    rows = find_table(
        tables,
        (
            "Backend",
            "C entrypoint",
            "Rust entrypoint",
            "Caps source",
            "Pixel rendering",
            "Command/trace output",
            "Real submit",
        ),
    )
    by_backend = {strip_ticks(row["Backend"]): row for row in rows}
    errors: list[str] = []
    for backend, expected in EXPECTED_BACKEND_SUMMARY.items():
        row = by_backend.get(backend)
        if row is None:
            errors.append(f"missing backend summary row: {backend}")
            continue
        for column, value in expected.items():
            if row.get(column) != value:
                errors.append(
                    f"{backend} summary {column!r}: expected {value!r}, got {row.get(column)!r}"
                )
    return errors


def check_operation_matrix(tables: list[tuple[list[str], list[dict[str, str]]]]) -> list[str]:
    rows = find_table(
        tables,
        (
            "Operation family",
            "`soft reference`",
            "`Trace diagnostics`",
            "`Blitter2D-like`",
            "`Nema-like`",
        ),
    )
    by_family = {row["Operation family"]: row for row in rows}
    errors: list[str] = []
    for family, expected in EXPECTED_OPERATION_MATRIX.items():
        row = by_family.get(family)
        if row is None:
            errors.append(f"missing operation matrix row: {family}")
            continue
        for backend, value in expected.items():
            column = f"`{backend}`"
            if row.get(column) != value:
                errors.append(
                    f"{family} / {backend}: expected {value!r}, got {row.get(column)!r}"
                )
    return errors


def run_check(repo_root: Path, matrix_md: Path) -> list[str]:
    errors = check_caps(repo_root)
    tables = parse_markdown_tables(matrix_md)
    errors.extend(check_backend_summary(tables))
    errors.extend(check_operation_matrix(tables))
    return errors


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--matrix-md", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    matrix_md = args.matrix_md
    if not matrix_md.is_absolute():
        matrix_md = repo_root / matrix_md

    errors = run_check(repo_root, matrix_md)
    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        sys.exit(1)

    print("FGFX backend compatibility matrix check passed")


if __name__ == "__main__":
    main()
