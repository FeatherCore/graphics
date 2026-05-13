# FGFX Software Oracle Coverage Convergence

This document records the current bounded software-oracle vector coverage
policy. It is a host-side review gate for `tests/vectors` and
`tests/golden/manifest.json`; it is not a runtime API, backend compatibility
promise, or native hardware support claim.

中文：本文记录当前有边界的软件 oracle vector 覆盖策略。它是
`tests/vectors` 和 `tests/golden/manifest.json` 的宿主侧 review gate，不是运行时
API、backend 兼容性承诺或原生硬件支持声明。

## Current Baseline

Matrix-Guided Software Oracle Coverage v1 through v7 establish the current
convergence point:

- Total scenes: 169.
- Top-level profiles: `fgfx-2d` 80 and `fgfx-3d` 89.
- Key capability floors: 2D state 50, 2D resources 50, 2D layers 44,
  3D resources/materials 64, and frame-graph feedback 56.
- Schedule diagnostics baseline: 56 graph scenes, 65 dependency edges,
  115 schedule steps, and zero overflow/cycle scenes.

The corpus is coverage-oriented, not exhaustive. Capability groups in
`docs/FGFX_CONFORMANCE_MATRIX.md` show current thickness and balance; they do
not imply that every possible draw/state combination has been enumerated.

## Future Vector Triggers

Do not add more vector scenes by default. Future vectors should have one of
these named triggers:

- A new public command, vector schema field, C API, or Rust API needs shared
  C/Rust oracle coverage.
- A renderer bug fix needs a focused regression scene.
- A selected hardware backend exposes a concrete capability boundary that
  needs software-oracle comparison.
- A refactor drops a matrix group below the convergence policy floor.

If a future stage intentionally grows past the current bounded band, update
this document and `tools/fgfx_coverage_convergence_check.py` in the same
change.

## Drift Check

Run the convergence checker directly:

```sh
python3 tools/fgfx_coverage_convergence_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --check
```

The checker validates the committed corpus against the current convergence
policy and reports concise gaps. It does not generate vectors, goldens, or
profile documentation.
