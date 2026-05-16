# FGFX Tools

This directory contains host-side generators, corpus checkers, diagnostics
helpers, and drift gates shared by the C and Rust implementations.

Keep new generic parsing helpers in `fgfx_tool_common.py`. Do not copy Markdown
policy parsing or JSON loading into new drift checkers.

## Corpus Tools

- `fgfx_vector_codegen.py` generates C/Rust vector scene code.
- `fgfx_vector_codegen_audit.py` checks generated scenes continue to use public
  construction helpers.
- `fgfx_golden.py` updates/checks golden images and normalized diagnostics.
- `fgfx_profile_check.py` checks corpus profiles and generates/checks
  `docs/FGFX_CONFORMANCE_MATRIX.md`.
- `fgfx_vector_catalog.py` generates/checks `docs/FGFX_VECTOR_CATALOG.md`.
- `fgfx_obj_to_vector.py` converts a small Wavefront OBJ mesh into an FGFX 3D
  vector scene.

Common corpus commands:

```sh
python3 tools/fgfx_golden.py check-all --diag \
  --c-dump build/clang/fgfx_vector_dump \
  --rust-dump rust/tools/fgfx-vector-dump/target/debug/fgfx-vector-dump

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
```

## Boundary Gates

These tools keep the current pre-hardware boundary explicit:

- `fgfx_backend_matrix_check.py`
- `fgfx_coverage_convergence_check.py`
- `fgfx_hardware_target_gate_check.py`
- `fgfx_planner_source_layout_check.py`
- `fgfx_backend_scorecard_check.py`
- `fgfx_backend_candidate_selection_check.py`
- `fgfx_selected_execution_drift_check.py`

The selected-execution checker is the final handoff freeze gate. It validates
the current `selected_execution_manifest` baseline, selected workspace summary,
soft/Trace exclusion, zero real-submit/error/overflow, and consistency with
backend candidate selection.

The planner source-layout checker reads `docs/FGFX_ARCHITECTURE.md` as the
ownership manifest for C/Rust planner entry and stage files. It enforces line
ceilings, CMake source registration, Rust `mod` registration, reverse
registration for every `clang/src/core/planner/*.c` and
`rust/crates/fgfx-core/src/display_plan/*.rs` file, and the rule that neutral
planner sources do not grow text-included stages, collapse capability
support back into blocker attribution, merge 2D and 3D/material/vertex support
rules into one growth point, merge 3D render-state/basic/material/vertex-array
rules back together, merge blocker attribution back into capability support or
into one monolithic blocker file, merge pass classification/cost/record
assembly back into the pass build loop, merge fallback placement bridge lookup,
blocker/summary records, plan construction, and workspace budget accounting
back into one policy file, merge resource requirement record
creation, command input collection, plan construction, and island resource
contracts back into one resource file, merge cost-policy decisions and dry-run
encode reports back into one policy file,
merge command-island bridge decisions, chain resource pressure, and readiness
diagnostics back into one chain/island file, merge abstract command-list packet
records, blocker mapping, and manifest construction back into one abstract
command-list file, merge encode callback walking, command identity, cache-key
helpers, virtual fallback construction, and tile helpers back into one Rust
encode file, or bind directly to hardware
SDK/IP names or Trace/diagnostics APIs.

```sh
python3 tools/fgfx_selected_execution_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_SELECTED_EXECUTION_MANIFEST.md \
  --check
```

## Diagnostics Drift Gates

These gates read `build/golden-check/diagnostics.summary.json` and
hand-authored policy docs. They do not generate diagnostics or edit docs.

- `fgfx_capability_rule_drift_check.py`
- `fgfx_cost_policy_drift_check.py`
- `fgfx_dry_run_encode_drift_check.py`
- `fgfx_island_resource_contract_drift_check.py`
- `fgfx_abstract_command_list_drift_check.py`
- `fgfx_command_list_split_drift_check.py`
- `fgfx_encode_adapter_drift_check.py`
- `fgfx_fallback_placement_drift_check.py`
- `fgfx_fallback_workspace_budget_drift_check.py`

Typical full drift pass after `check-all --diag`:

```sh
python3 tools/fgfx_backend_scorecard_check.py --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_BACKEND_CANDIDATE_SCORECARD.md --check
python3 tools/fgfx_backend_candidate_selection_check.py --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_BACKEND_CANDIDATE_SELECTION.md --check
python3 tools/fgfx_selected_execution_drift_check.py --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_SELECTED_EXECUTION_MANIFEST.md --check
```

CTest runs the host fixture tests for these tools. The current verified C gate
count is 35/35.

## Host Tests

The `test_*.py` files are fixture tests for host tooling and diagnostics schema
behavior. They are intentionally kept in this directory because CTest invokes
them directly.

Common direct checks:

```sh
python3 tools/test_golden_diagnostics.py
python3 tools/test_backend_scorecard.py
python3 tools/test_backend_candidate_selection.py
python3 tools/test_selected_execution_drift.py
```
