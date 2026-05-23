# FGFX Selected Candidate Execution Manifest

Version: `v1`
Status: canonical advisory future-submit handoff payload

Selected Candidate Execution Manifest v1 is a generated diagnostics view that
summarizes the advisory future handoff for each scene after Backend Candidate
Selection v1. It is not runtime backend selection, does not submit work, and
does not create real command buffers.

Future Submit Handoff Contract v1 treats this same manifest as the canonical
advisory handoff payload while keeping the hardware-shaped scaffolds frozen
until a real target is selected. The freeze boundary is intentionally recorded
in this document so the selected-execution policy and handoff policy stay in
one place.

中文：Selected Candidate Execution Manifest 是每个 scene 的生成诊断视图，用来汇总
Backend Candidate Selection 之后的 advisory future handoff。它不是运行时 backend
选择，不会提交硬件，也不会创建真实 command buffer。当前 Future Submit Handoff
Contract 将同一个 manifest 作为唯一 canonical handoff payload；在选择真实硬件目标前，
hardware-shaped scaffold 必须保持冻结。

## Scope

Each generated `*.diag.json` artifact contains a top-level
`selected_execution_manifest`. The manifest is derived from existing
`backend_previews` data and uses the same raw-metric selection policy as
Backend Candidate Selection v1:

- `soft` and `trace` are excluded baselines.
- `blitter2d` and `nemap` are the only selectable non-submit scaffolds.
- selection remains advisory and `real_submit` must stay `false`.

## Manifest Shape

The manifest records:

- status: `selected`, `blocked`, or `no_candidate`
- selected role and selected preview index, when a candidate is selectable
- candidate-role reasons and metrics
- excluded baseline roles
- compact resource and fallback summaries from the selected preview
- compact fallback-workspace-budget summary from the selected preview
- selected execution units copied from the selected role's encode-adapter rows
- selected fallback-placement rows copied by reference/index

Detailed packets, resource requirements, island contracts, split segments, and
fallback placement/workspace item data remain in the selected backend preview.
The manifest is a compact cross-reference so reviews can see the future
execution handoff without manually joining all diagnostics layers.

## Drift Policy

The following tables are consumed by
`tools/fgfx_selected_execution_drift_check.py`. Scene/status/role counts and
real-submit/error/overflow counts are exact. Positive selected execution unit
counts are floors. Blocked units, source blockers, fallback rows, and packet
pressure are ceilings. Selected workspace-budget rows, zero-fit/bridge/cache
signals, over-budget counts, and overflow counts are exact; selected
workspace blocked/skipped/placement pressure and byte/composite pressure are
ceilings.
The same checker also reads the Future Submit Handoff Contract freeze table
below, so the selected-execution drift gate locks both this manifest baseline
and the pre-hardware handoff boundary.

| Metric | Count |
| --- | ---: |
| Scenes | 169 |
| Selected scenes | 168 |
| Blocked scenes | 1 |
| No-candidate scenes | 0 |
| Execution units | 231 |
| Accepted execution units | 212 |
| Blocked execution units | 19 |
| Skipped execution units | 0 |
| Ready for future submit units | 212 |
| Estimated packet count | 528 |
| Estimated packet bytes | 8448 |
| Fallback placement rows | 289 |
| Source-blocked unit blockers | 19 |
| Selected real-submit entries | 0 |
| Selected preview errors | 0 |
| Selected preview overflows | 0 |

Selected-role baseline:

| Role | Selected scenes |
| --- | ---: |
| `soft` | 0 |
| `trace` | 0 |
| `blitter2d` | 20 |
| `nemap` | 148 |

Primary-reason baseline:

| Reason | Count |
| --- | ---: |
| `ready_abstract_list` | 168 |
| `no_ready_abstract_list` | 1 |

Selected fallback-workspace-budget summary baseline:

| Metric | Count |
| --- | ---: |
| Workspace budget rows | 289 |
| Fit rows | 0 |
| Blocked rows | 35 |
| Skipped rows | 254 |
| Over-budget rows | 0 |
| Bridgeable rows | 0 |
| Pre-renderable rows | 0 |
| Cacheable rows | 0 |
| Preserves-island rows | 0 |
| Temporary bytes | 0 |
| Synthetic composites | 0 |
| Placement-blocked rows | 35 |
| Temporary bytes over budget | 0 |
| Synthetic composites over budget | 0 |
| Selected workspace overflows | 0 |

These counts describe readiness of the current non-submit scaffolds only. They
are not hardware support claims.

Future submit handoff freeze baseline:

| Metric | Count |
| --- | ---: |
| Scenes | 169 |
| Baseline role selected scenes | 0 |
| Candidate role selected scenes | 168 |
| Selected real-submit entries | 0 |
| Selected preview errors | 0 |
| Selected preview overflows | 0 |
| Selected workspace overflows | 0 |

Until a concrete hardware target evidence bundle is selected, FGFX must not add
chip-specific caps, SDK/register bindings, submit/fence/cache hooks, runtime
backend selection, vector expansion outside the convergence policy, or new
horizontal diagnostics scaffold layers. Future pre-target work is limited to
bug fixes, intentional drift-policy updates, and documentation that clarifies
the existing contract.

## Verification

`tools/fgfx_golden.py check-all --diag` validates the manifest schema, checks
that it matches `backend_previews`, and aggregates selected-execution totals in
`diagnostics.summary.json`. Selected workspace-budget fields are reported under
`selected_execution_workspace_budget_stat_totals` and
`selected_execution_workspace_budget_overflow_scenes`.

Legal changes to the baseline require an intentional change to candidate
selection policy, backend role semantics/caps, abstract command-list readiness,
encode-adapter output, fallback placement, or a documented hardware target
selection.

Run the drift gate after generating diagnostics:

```sh
python3 tools/fgfx_selected_execution_drift_check.py \
  --repo-root . \
  --summary-json build/golden-check/diagnostics.summary.json \
  --policy-md docs/FGFX_SELECTED_EXECUTION_MANIFEST.md \
  --check
```

The checker also accepts `--handoff-md` for unusual test layouts; normal repo
usage keeps the freeze table in this document.
