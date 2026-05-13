#!/usr/bin/env python3
"""Check the current FGFX hardware target selection gate."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from fgfx_tool_common import parse_markdown_tables


EXPECTED_TARGET_STATE = {
    "Selected target": "`none`",
    "Target evidence bundle": "`none`",
    "Hardware submit": "`none`",
    "Register emulator": "`none`",
    "Vendor SDK binding": "`none`",
    "Target-specific caps": "`none`",
}

EXPECTED_BACKENDS = (
    "soft reference",
    "Trace diagnostics",
    "Blitter2D-like",
    "Nema-like",
)

REQUIRED_UNFREEZE_EVIDENCE = (
    "Concrete vendor/IP/version",
    "Public docs or SDK reference",
    "Command model",
    "Memory/cache/fence/submit model",
    "Format matrix",
    "Explicit C/Rust caps mapping",
    "Fallback/unsupported policy",
    "Software-oracle validation plan",
)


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


def check_target_state(tables: list[tuple[list[str], list[dict[str, str]]]]) -> list[str]:
    # 中文：真实硬件未选择前，目标状态必须全部保持 none。
    # EN: Until a real hardware target is selected, every target-state field
    #     must remain none.
    rows = find_table(tables, ("Field", "Value"))
    by_field = {row["Field"]: row for row in rows}
    errors: list[str] = []
    for field, expected in EXPECTED_TARGET_STATE.items():
        row = by_field.get(field)
        if row is None:
            errors.append(f"missing target state row: {field}")
            continue
        value = row.get("Value")
        if value != expected:
            errors.append(
                f"target state {field!r}: expected {expected!r}, got {value!r}; "
                "update checker policy when selecting a concrete hardware target"
            )
    return errors


def check_target_backend_roles(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> list[str]:
    # 中文：当前 hardware-shaped backend 只能是 scaffold，不能打开 real submit。
    # EN: Current hardware-shaped backends are scaffolds only and must not enable
    #     real submit.
    rows = find_table(tables, ("Backend", "Role", "Real submit"))
    by_backend = {strip_ticks(row["Backend"]): row for row in rows}
    errors: list[str] = []
    for backend in EXPECTED_BACKENDS:
        row = by_backend.get(backend)
        if row is None:
            errors.append(f"missing frozen backend role row: {backend}")
            continue
        if row.get("Real submit") != "`no`":
            errors.append(f"{backend} target gate Real submit must remain `no`")
    return errors


def check_unfreeze_evidence(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> list[str]:
    # 中文：解冻硬件工作必须同时提交证据包，避免凭空扩 caps/submit。
    # EN: Hardware work can be unfrozen only with an evidence bundle, preventing
    #     ad hoc caps or submit expansion.
    rows = find_table(tables, ("Evidence", "Required before unfreeze"))
    by_evidence = {row["Evidence"]: row for row in rows}
    errors: list[str] = []
    for evidence in REQUIRED_UNFREEZE_EVIDENCE:
        row = by_evidence.get(evidence)
        if row is None:
            errors.append(f"missing required unfreeze evidence row: {evidence}")
            continue
        if row.get("Required before unfreeze") != "`required`":
            errors.append(f"{evidence} must be marked `required` before unfreeze")
    return errors


def check_backend_matrix_real_submit(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> list[str]:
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
    for backend in EXPECTED_BACKENDS:
        row = by_backend.get(backend)
        if row is None:
            errors.append(f"missing backend compatibility matrix row: {backend}")
            continue
        if row.get("Real submit") != "`no`":
            errors.append(f"{backend} backend matrix Real submit must remain `no`")
    return errors


def run_check(target_md: Path, matrix_md: Path) -> list[str]:
    errors: list[str] = []
    target_tables = parse_markdown_tables(target_md)
    matrix_tables = parse_markdown_tables(matrix_md)
    errors.extend(check_target_state(target_tables))
    errors.extend(check_target_backend_roles(target_tables))
    errors.extend(check_unfreeze_evidence(target_tables))
    errors.extend(check_backend_matrix_real_submit(matrix_tables))
    return errors


def resolve_path(repo_root: Path, path: Path) -> Path:
    return path if path.is_absolute() else repo_root / path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--target-md", type=Path, required=True)
    parser.add_argument("--matrix-md", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    target_md = resolve_path(repo_root, args.target_md)
    matrix_md = resolve_path(repo_root, args.matrix_md)

    errors = run_check(target_md, matrix_md)
    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0

    print("FGFX hardware target gate check passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
