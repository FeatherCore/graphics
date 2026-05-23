# FeatherCore Graphics

FGFX is the Feather graphics protocol stack workspace. It contains the C and
Rust core implementations, the software oracle renderer, shared vector corpus,
host diagnostics, and pre-hardware planning scaffolds.

Current state:

- The software oracle corpus is converged for the current scope: 169 scenes.
- `soft` is the pixel-rendering correctness oracle.
- `trace` is diagnostics-only, not a drawable backend.
- Blitter2D-like remains a non-submit command-encoder scaffold.
- NEMAP is a private command-stream validation scaffold by default. Its C
  register/platform contract stays out of `fgfx.h`, STM32 glue is opt-in via
  `-DFGFX_WITH_NEMAP_STM32=ON`, and real submit stays frozen until a concrete
  board owns lifecycle and synchronization.
- The future hardware handoff boundary is the existing
  `selected_execution_manifest`; no new horizontal diagnostics scaffold should
  be added before a concrete hardware target is selected.

Primary docs:

- [docs/README.md](docs/README.md) - documentation index.
- [docs/FGFX_ARCHITECTURE.md](docs/FGFX_ARCHITECTURE.md) - architecture and
  current baseline.
- [docs/FGFX_SELECTED_EXECUTION_MANIFEST.md](docs/FGFX_SELECTED_EXECUTION_MANIFEST.md)
  - canonical advisory future-submit handoff payload and freeze policy.
- [docs/FGFX_HARDWARE_TARGET_SELECTION.md](docs/FGFX_HARDWARE_TARGET_SELECTION.md)
  - target-unselected gate and evidence required to unfreeze hardware work.
- [docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md](docs/FGFX_BACKEND_COMPATIBILITY_MATRIX.md)
  - current backend-role compatibility matrix.

## Build

Clang/C:

```sh
cmake -S . -B build/clang
cmake --build build/clang
ctest --test-dir build/clang --output-on-failure
```

Rust:

```sh
cd rust
cargo test --workspace
```

Golden and diagnostics:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump
```

Current verified baseline:

- C gates: 35/35
- Rust workspace: 334 tests
- Vector corpus: 169 scenes
- Normalized diagnostics: 169 artifacts
- Selected execution: 168 selected scenes, 1 blocked scene, 0 no-candidate
  scenes
- Selected roles: `blitter2d=20`, `nemap=148`
- Ready selected execution units: 212
- Real submit / preview errors / preview overflows: 0

## Tools

Host-side tooling is documented in [tools/README.md](tools/README.md).

Common commands:

```sh
python3 tools/fgfx_profile_check.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --summary-json build/profile-check/summary.json \
  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md \
  --check

python3 tools/fgfx_vector_catalog.py \
  --repo-root . \
  --input tests/vectors \
  --manifest tests/golden/manifest.json \
  --output docs/FGFX_VECTOR_CATALOG.md \
  --check

python3 tools/fgfx_selected_execution_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_SELECTED_EXECUTION_MANIFEST.md \
  --check
```

## Layout

```text
clang/             Clang/C ABI, core, diagnostics, and backend encoders
rust/              Rust workspace for core, backends, diagnostics, FFI, tools
tests/vectors/     Shared vector schema and golden-test inputs
tests/golden/      Golden manifest and committed pixel artifacts
tools/             Host-side generation, checking, and drift-gate tools
docs/              Architecture, contracts, generated corpus docs, policies
```
