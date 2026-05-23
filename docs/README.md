# FGFX Documentation Index

This directory keeps the current FGFX design, generated corpus docs, and
hand-authored drift policies. The docs are grouped by purpose so new work can
update the right policy without adding another parallel note.

中文：本目录保存当前 FGFX 设计、生成的语料文档以及手写 drift policy。文档按用途分组，
后续修改应更新对应 policy，而不是继续新增平行说明文档。

Core:

- [FGFX_ARCHITECTURE.md](FGFX_ARCHITECTURE.md) - end-to-end architecture,
  current baseline, hardware boundary, and verified gates.
- [FGFX_SELECTED_EXECUTION_MANIFEST.md](FGFX_SELECTED_EXECUTION_MANIFEST.md) -
  selected execution manifest, future-submit handoff contract, and freeze
  policy before a real hardware target is selected.
- [FGFX_HARDWARE_TARGET_SELECTION.md](FGFX_HARDWARE_TARGET_SELECTION.md) -
  target-unselected gate and evidence required to unfreeze hardware work.
- [FGFX_NEMAP_BACKEND_TARGET_LAYOUT.md](FGFX_NEMAP_BACKEND_TARGET_LAYOUT.md) -
  implemented NEMAP backend source layout, support status, unsupported/fallback
  boundary, and STM32 integration boundary.

Corpus and compatibility:

- [FGFX_CONFORMANCE_PROFILES.md](FGFX_CONFORMANCE_PROFILES.md),
  [FGFX_CONFORMANCE_MATRIX.md](FGFX_CONFORMANCE_MATRIX.md), and
  [FGFX_VECTOR_CATALOG.md](FGFX_VECTOR_CATALOG.md) describe the current
  software-oracle corpus.
- [FGFX_SOFTWARE_ORACLE_COVERAGE_CONVERGENCE.md](FGFX_SOFTWARE_ORACLE_COVERAGE_CONVERGENCE.md)
  defines the 169-scene convergence boundary.
- [FGFX_BACKEND_COMPATIBILITY_MATRIX.md](FGFX_BACKEND_COMPATIBILITY_MATRIX.md)
  documents current backend-role compatibility only.

Pre-hardware scaffold policies:

- Resource/upload:
  [FGFX_RESOURCE_UPLOAD_CONTRACT.md](FGFX_RESOURCE_UPLOAD_CONTRACT.md),
  [FGFX_RESOURCE_REQUIREMENT_MANIFEST.md](FGFX_RESOURCE_REQUIREMENT_MANIFEST.md),
  [FGFX_ISLAND_RESOURCE_CONTRACT.md](FGFX_ISLAND_RESOURCE_CONTRACT.md)
- Capability/cost/encode:
  [FGFX_BACKEND_CAPABILITY_RULES.md](FGFX_BACKEND_CAPABILITY_RULES.md),
  [FGFX_COST_POLICY_INTERFACE.md](FGFX_COST_POLICY_INTERFACE.md),
  [FGFX_DRY_RUN_ENCODE_CONTRACT.md](FGFX_DRY_RUN_ENCODE_CONTRACT.md),
  [FGFX_ABSTRACT_COMMAND_LIST_MANIFEST.md](FGFX_ABSTRACT_COMMAND_LIST_MANIFEST.md),
  [FGFX_COMMAND_LIST_CAPACITY_SPLIT.md](FGFX_COMMAND_LIST_CAPACITY_SPLIT.md),
  [FGFX_ENCODE_ADAPTER_CONTRACT.md](FGFX_ENCODE_ADAPTER_CONTRACT.md)
- Fallback and candidate selection:
  [FGFX_FALLBACK_PLACEMENT_POLICY.md](FGFX_FALLBACK_PLACEMENT_POLICY.md),
  [FGFX_FALLBACK_WORKSPACE_BUDGET.md](FGFX_FALLBACK_WORKSPACE_BUDGET.md),
  [FGFX_BACKEND_CANDIDATE_SCORECARD.md](FGFX_BACKEND_CANDIDATE_SCORECARD.md),
  [FGFX_BACKEND_CANDIDATE_SELECTION.md](FGFX_BACKEND_CANDIDATE_SELECTION.md)

Do not add new horizontal scaffold docs before a concrete hardware target is
selected. Prefer updating one of the policy docs above, or
`FGFX_ARCHITECTURE.md` for broad status changes.
