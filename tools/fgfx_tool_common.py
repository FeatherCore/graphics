#!/usr/bin/env python3
"""Shared host-tool helpers for hand-authored FGFX policy documents."""

from __future__ import annotations

import json
import re
from pathlib import Path
from typing import Any


def read_json(path: Path) -> dict[str, Any]:
    # 中文：所有 drift gate 都从已生成的 summary/policy 文件读取数据；这里保留
    # 一个统一入口，避免每个脚本各自处理编码和 JSON load 行为。
    # EN: Drift gates all read generated summaries or policy files; keep one
    # entry point so encoding and JSON loading stay consistent across tools.
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def split_markdown_row(line: str) -> list[str]:
    # 中文：策略文档里的表格是手写 Markdown；checker 只关心单行 pipe table，
    # 不尝试支持复杂 Markdown，因为 drift policy 应保持可审计。
    # EN: Policy tables are hand-authored Markdown. Checkers intentionally parse
    # simple pipe tables only, keeping drift policies easy to audit.
    line = line.strip()
    if line.startswith("|"):
        line = line[1:]
    if line.endswith("|"):
        line = line[:-1]
    return [cell.strip() for cell in line.split("|")]


def parse_markdown_tables(path: Path) -> list[tuple[list[str], list[dict[str, str]]]]:
    # 中文：返回所有 Markdown 表，由各 checker 再按必需列选择目标表。
    # 这样同一文档可以同时包含说明表和 drift policy 表。
    # EN: Return every Markdown table; each checker selects the table with its
    # required columns. This lets a policy doc contain explanatory tables too.
    lines = path.read_text(encoding="utf-8").splitlines()
    tables: list[tuple[list[str], list[dict[str, str]]]] = []
    i = 0
    while i + 1 < len(lines):
        if not lines[i].lstrip().startswith("|"):
            i += 1
            continue
        header = split_markdown_row(lines[i])
        separator = split_markdown_row(lines[i + 1])
        if not separator or not all(
            set(cell.replace(":", "").strip()) <= {"-"} for cell in separator
        ):
            i += 1
            continue
        rows: list[dict[str, str]] = []
        i += 2
        while i < len(lines) and lines[i].lstrip().startswith("|"):
            cells = split_markdown_row(lines[i])
            if len(cells) == len(header):
                rows.append(dict(zip(header, cells)))
            i += 1
        tables.append((header, rows))
    return tables


def parse_int_cell(value: str, *, label: str) -> int:
    # 中文：策略表允许写 “floor 212” 或 “<= 24” 这类说明性单元格；
    # gate 只抽取第一个整数，语义由调用方的 exact/floor/ceiling 决定。
    # EN: Policy cells may include prose like "floor 212" or "<= 24"; gates
    # extract the first integer and let callers apply exact/floor/ceiling rules.
    match = re.search(r"-?\d+", value)
    if not match:
        raise ValueError(f"{label} must contain an integer")
    return int(match.group(0))


def count_column(header: list[str]) -> str | None:
    # 中文：历史策略表有的列名叫 Count，有的叫 Current；统一兼容。
    # EN: Older policy tables use either Count or Current; normalize both.
    for name in ("Count", "Current"):
        if name in header:
            return name
    return None
