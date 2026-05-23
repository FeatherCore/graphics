#!/usr/bin/env python3
"""Unit checks for fgfx_golden diagnostics artifact helpers."""

from __future__ import annotations

import copy
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402


# 中文：sample_diag 是 diagnostics schema 的最小综合 fixture，不是真实 vector baseline。
# EN: sample_diag is a compact diagnostics-schema fixture, not a real vector
#     baseline.
def sample_flags_decoded(flags: int, *, resource_kind: int = 0,
                         resource_kind_name: str = "none",
                         resource_anonymous: bool = False,
                         desired_access: int = 0,
                         completed_access: int = 0) -> dict:
    return {
        "raw": flags,
        "plan_dirty_overflow": False,
        "plan_tile_overflow": False,
        "plan_barrier_overflow": False,
        "plan_pass_overflow": False,
        "plan_fallback_surface_overflow": False,
        "plan_synthetic_composite_overflow": False,
        "pass_native": flags & 1 != 0,
        "pass_software": flags & 2 != 0,
        "pass_unsupported": flags & 4 != 0,
        "pass_ordered_direct_software": flags & 8 != 0,
        "pass_independent_prerender": flags & 16 != 0,
        "pass_layer_fallback": flags & 32 != 0,
        "fallback_cache_hint": flags & 0xff,
        "fallback_cache_key_stable": flags & 0x100 != 0,
        "resource_kind": resource_kind,
        "resource_kind_name": resource_kind_name,
        "resource_anonymous": resource_anonymous,
        "desired_access": desired_access,
        "completed_access": completed_access,
    }


def sample_diag(implementation: str = "clang") -> dict:
    # 中文：这里集中覆盖 schedule/chain/island/selection 等字段，避免每个 test 重造 JSON。
    # EN: This central fixture covers schedule/chain/island/selection fields so
    #     individual tests do not rebuild large JSON objects.
    backend_previews = sample_backend_previews()
    return {
        "version": 1,
        "scene": "diagnostic-smoke",
        "profile": "2d",
        "target": {"width": 8, "height": 8, "format": "rgba8888"},
        "implementation": implementation,
        "plan": {
            "pass_count": 1,
            "backend_kind": 1,
            "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
            "stats": {"native": 1, "software": 0},
            "graph_stats": {"barriers": 0, "hazards": 0},
        },
        "schedule": None,
        "chains": sample_chains(),
        "islands": sample_islands(),
        "chain_readiness": sample_chain_readiness(),
        "resource_requirements": sample_resource_requirements(),
        "island_resource_contracts": sample_island_resource_contracts(),
        "capability_rules": sample_capability_rules(),
        "cost_policy": sample_cost_policy(),
        "dry_run_encode": sample_dry_run_encode(),
        "abstract_command_lists": sample_abstract_command_lists(),
        "command_list_splits": sample_command_list_splits(),
        "encode_adapter": sample_encode_adapter(),
        "fallback_placement": sample_fallback_placement(),
        "fallback_workspace_budget": sample_fallback_workspace_budget(),
        "selected_execution_manifest":
            fgfx_golden.build_selected_execution_manifest(backend_previews),
        "backend_previews": backend_previews,
        "events": [
            {
                "kind": 1,
                "kind_name": "frame_end",
                "pass_index": 0,
                "op_index": 0,
                "count": 1,
                "command_kind": 4,
                "bounds": {"x": 0, "y": 0, "w": 8, "h": 8},
                "pass_kind": 1,
                "pass_kind_name": "software",
                "outcome": 1,
                "outcome_name": "decomposed_hardware",
                "fallback": 0,
                "fallback_name": "none",
                "barrier": 0,
                "barrier_name": "wait_gpu",
                "backend_kind": 1,
                "backend_kind_name": "native",
                "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
                "flags": 0,
                "flags_decoded": sample_flags_decoded(0),
            },
            {
                "kind": 4,
                "kind_name": "pass_begin",
                "pass_index": 0,
                "op_index": 1,
                "count": 1,
                "command_kind": 5,
                "bounds": {"x": 1, "y": 1, "w": 6, "h": 6},
                "pass_kind": 1,
                "pass_kind_name": "software",
                "outcome": 1,
                "outcome_name": "decomposed_hardware",
                "fallback": 0,
                "fallback_name": "none",
                "barrier": 0,
                "barrier_name": "wait_gpu",
                "backend_kind": 1,
                "backend_kind_name": "native",
                "cost": {"cpu_cycles": 3, "gpu_cycles": 0},
                "flags": 8,
                "flags_decoded": sample_flags_decoded(8),
            },
        ],
    }


def sample_backend_previews(graph: bool = False) -> list[dict]:
    previews = []
    roles = [
        (
            "soft",
            "soft reference",
            False,
            "software_oracle",
            True,
            False,
            False,
            False,
        ),
        (
            "trace",
            "Trace diagnostics",
            True,
            "diagnostics_recorder",
            False,
            False,
            True,
            False,
        ),
        (
            "blitter2d",
            "Blitter2D-like",
            True,
            "command_encoder_scaffold",
            False,
            True,
            False,
            True,
        ),
        (
            "nemap",
            "nemap",
            True,
            "command_encoder_scaffold",
            False,
            True,
            False,
            True,
        ),
    ]
    for (
        role,
        name,
        native,
        role_class,
        draws_pixels,
        encodes_commands,
        records_diagnostics,
        candidate_for_hardware_island,
    ) in roles:
        chains = sample_chains(graph=graph)
        islands = sample_islands(graph=graph)
        readiness = sample_chain_readiness(graph=graph)
        requirements = sample_resource_requirements(graph=graph)
        island_contracts = sample_island_resource_contracts(graph=graph)
        capability_rules = sample_capability_rules(graph=graph, native=native)
        cost_policy = sample_cost_policy(
            graph=graph,
            accepted=native and candidate_for_hardware_island,
            role_excluded=not candidate_for_hardware_island,
            native=native,
            barrier=not (native and candidate_for_hardware_island),
        )
        dry_run = sample_dry_run_encode(
            graph=graph,
            encoded=native and candidate_for_hardware_island,
            skipped=not candidate_for_hardware_island or not native,
            role_excluded=not candidate_for_hardware_island,
            native=native,
            barrier=not (native and candidate_for_hardware_island),
        )
        abstract_lists = sample_abstract_command_lists(
            graph=graph,
            ready=native and candidate_for_hardware_island,
            skipped=not candidate_for_hardware_island or not native,
            role_excluded=not candidate_for_hardware_island,
            native=native,
            barrier=not (native and candidate_for_hardware_island),
        )
        command_list_splits = sample_command_list_splits(
            graph=graph,
            ready=native and candidate_for_hardware_island,
            skipped=not candidate_for_hardware_island or not native,
            native=native,
        )
        encode_adapter = sample_encode_adapter(
            graph=graph,
            ready=native and candidate_for_hardware_island,
            skipped=not candidate_for_hardware_island or not native,
            native=native,
        )
        fallback_placement = sample_fallback_placement(
            graph=graph,
            placement=native and candidate_for_hardware_island,
            bridged=native and candidate_for_hardware_island,
        )
        fallback_workspace_budget = sample_fallback_workspace_budget(
            graph=graph,
            item=native and candidate_for_hardware_island,
            fit=native and candidate_for_hardware_island,
            bridged=native and candidate_for_hardware_island,
        )
        backend_kind = 0 if role == "soft" else 1
        if native:
            chains["native_hardware_count"] = 1
            chains["software_op_count"] = 0
            chains["items"][0]["kind"] = 0
            chains["items"][0]["kind_name"] = "native_hardware"
            readiness["needs_gpu_write_target_count"] = 1
            readiness["submit_candidate_count"] = 1 if candidate_for_hardware_island else 0
            readiness["items"][0]["kind"] = 0
            readiness["items"][0]["kind_name"] = "native_hardware"
            readiness["items"][0]["needs_gpu_write_target"] = True
            readiness["items"][0]["submit_candidate"] = candidate_for_hardware_island
            requirements["gpu_write_target_count"] = 1
            requirements["anonymous_count"] = 1
            requirements["items"][0]["kind"] = 1
            requirements["items"][0]["kind_name"] = "gpu_write_target"
            requirements["items"][0]["anonymous"] = True
            requirements["items"][0]["desired_access"] = 8
            island_contracts = sample_island_resource_contracts(
                graph=graph, contract=True
            )
            if candidate_for_hardware_island:
                cost_policy["decisions"][0]["original_submit_candidate"] = True
                cost_policy["decisions"][0]["primary_reason"] = 0
                cost_policy["decisions"][0]["primary_reason_name"] = "none"
                cost_policy["decisions"][0]["reason_mask"] = 0
                cost_policy["decisions"][0]["needs_barrier"] = False
            islands = sample_bridged_islands(graph=graph)
            islands["bridged_fallback_count"] = 0
            islands["fallback_surface_count"] = 0
            islands["synthetic_composite_count"] = 0
            islands["items"][0]["bridged_fallback_count"] = 0
            islands["items"][0]["fallback_surface_count"] = 0
            islands["items"][0]["synthetic_composite_count"] = 0
        previews.append(
            {
                "role": role,
                "name": name,
                "role_class": role_class,
                "draws_pixels": draws_pixels,
                "encodes_commands": encodes_commands,
                "records_diagnostics": records_diagnostics,
                "candidate_for_hardware_island": candidate_for_hardware_island,
                "graph": graph,
                "ok": True,
                "status": 0,
                "status_name": "ok",
                "real_submit": False,
                "backend_kind": backend_kind,
                "backend_kind_name": "soft" if role == "soft" else "native",
                "plan": {
                    "pass_count": 1,
                    "backend_kind": backend_kind,
                    "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
                    "stats": {"native": 1 if native else 0, "software": 0 if native else 1},
                    "graph_stats": {"pass_count": 2, "hazard_count": 0} if graph else None,
                },
                "chains": chains,
                "islands": islands,
                "chain_readiness": readiness,
                "resource_requirements": requirements,
                "island_resource_contracts": island_contracts,
                "capability_rules": capability_rules,
                "cost_policy": cost_policy,
                "dry_run_encode": dry_run,
                "abstract_command_lists": abstract_lists,
                "command_list_splits": command_list_splits,
                "encode_adapter": encode_adapter,
                "fallback_placement": fallback_placement,
                "fallback_workspace_budget": fallback_workspace_budget,
            }
        )
    return previews


def sample_chains(graph: bool = False) -> dict:
    return {
        "graph": graph,
        "chain_count": 1,
        "native_hardware_count": 0,
        "software_fallback_count": 0,
        "software_op_count": 1,
        "unsupported_count": 0,
        "fallback_surface_count": 0,
        "synthetic_composite_count": 0,
        "estimated_submit_count": 1,
        "estimated_context_restart_count": 0,
        "chain_overflow": False,
        "source_pass_overflow": False,
        "items": [
            {
                "graph_pass_index": 0,
                "first_pass": 0,
                "pass_count": 1,
                "first_op": 0,
                "op_count": 1,
                "kind": 2,
                "kind_name": "software_op",
                "break_reason": 0,
                "break_reason_name": "none",
                "fallback": 0,
                "fallback_name": "none",
                "barrier_count": 1,
                "fallback_surface_count": 0,
                "synthetic_composite_count": 0,
                "estimated_submit_count": 1,
                "estimated_context_restart_count": 0,
                "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
            }
        ],
    }


def sample_islands(graph: bool = False) -> dict:
    return {
        "graph": graph,
        "island_count": 0,
        "native_island_count": 0,
        "bridged_island_count": 0,
        "bridged_fallback_count": 0,
        "fallback_surface_count": 0,
        "synthetic_composite_count": 0,
        "barrier_count": 0,
        "estimated_submit_count": 0,
        "estimated_context_restart_count": 0,
        "island_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "fallback_surface_overflow": False,
        "synthetic_composite_overflow": False,
        "items": [],
    }


def sample_chain_readiness(graph: bool = False) -> dict:
    return {
        "graph": graph,
        "item_count": 1,
        "submit_candidate_count": 0,
        "fallback_bridgeable_count": 0,
        "needs_gpu_read_resource_count": 0,
        "needs_gpu_write_target_count": 0,
        "needs_upload_handle_count": 0,
        "needs_barrier_count": 1,
        "readback_risk_count": 0,
        "unsupported_break_count": 0,
        "command_capacity_pressure_count": 0,
        "readiness_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "items": [
            {
                "chain_index": 0,
                "graph_pass_index": 0,
                "first_pass": 0,
                "pass_count": 1,
                "first_op": 0,
                "op_count": 1,
                "kind": 2,
                "kind_name": "software_op",
                "break_reason": 0,
                "break_reason_name": "none",
                "break_detail": 5,
                "break_detail_name": "barrier_required",
                "needs_gpu_read_resource": False,
                "needs_gpu_write_target": False,
                "needs_upload_handle": False,
                "needs_barrier": True,
                "has_readback_risk": False,
                "fallback_bridgeable": False,
                "submit_candidate": False,
                "cost_pressure": {
                    "submit": 1,
                    "context_restart": 0,
                    "target_switch": 0,
                    "resource_bind": 0,
                    "state_change": 0,
                    "barrier_cache_ownership": 1,
                    "fallback_allocation": 0,
                    "fallback_composite": 0,
                    "command_capacity": 0,
                },
            }
        ],
    }


def sample_resource_requirements(graph: bool = False) -> dict:
    return {
        "graph": graph,
        "item_count": 1,
        "gpu_read_resource_count": 0,
        "gpu_write_target_count": 0,
        "upload_handle_count": 0,
        "barrier_count": 1,
        "fallback_surface_count": 0,
        "synthetic_composite_count": 0,
        "readback_risk_count": 0,
        "anonymous_count": 1,
        "requirement_overflow": False,
        "readiness_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "fallback_surface_overflow": False,
        "synthetic_composite_overflow": False,
        "items": [
            {
                "chain_index": 0,
                "island_index": 4294967295,
                "graph_pass_index": 0,
                "pass_index": 0,
                "op_index": 0,
                "command_kind": 4294967295,
                "kind": 3,
                "kind_name": "barrier",
                "resource_id": 0,
                "generation": 0,
                "anonymous": True,
                "desired_access": 12,
                "completed_access": 0,
                "barrier_count": 1,
                "fallback_surface_count": 0,
                "synthetic_composite_count": 0,
            }
        ],
    }


def sample_island_resource_contracts(
    graph: bool = False,
    *,
    contract: bool = False,
) -> dict:
    contracts: list[dict] = []
    requirements: list[dict] = []
    if contract:
        contracts.append(
            {
                "island_index": 0,
                "graph_pass_index": 0,
                "first_chain": 0,
                "chain_count": 1,
                "first_pass": 0,
                "pass_count": 1,
                "first_op": 0,
                "op_count": 1,
                "first_requirement": 0,
                "requirement_count": 1,
                "gpu_read_resource_count": 0,
                "gpu_write_target_count": 1,
                "upload_handle_count": 0,
                "barrier_count": 0,
                "fallback_surface_count": 0,
                "synthetic_composite_count": 0,
                "readback_risk_count": 0,
                "anonymous_count": 1,
                "blocker_mask": 0,
                "blockers": [],
                "bridge_satisfied": True,
                "submit_precondition_satisfied": True,
            }
        )
        requirements.append(
            {
                "source_requirement_index": 0,
                "island_index": 0,
                "chain_index": 0,
                "graph_pass_index": 0,
                "pass_index": 0,
                "op_index": 0,
                "command_kind": 4,
                "kind": 1,
                "kind_name": "gpu_write_target",
                "resource_id": 0,
                "generation": 0,
                "anonymous": True,
                "desired_access": 8,
                "completed_access": 0,
                "barrier_count": 0,
                "fallback_surface_count": 0,
                "synthetic_composite_count": 0,
            }
        )
    return {
        "graph": graph,
        "contract_count": len(contracts),
        "requirement_count": len(requirements),
        "gpu_read_resource_count": 0,
        "gpu_write_target_count": 1 if contract else 0,
        "upload_handle_count": 0,
        "barrier_count": 0,
        "fallback_surface_count": 0,
        "synthetic_composite_count": 0,
        "readback_risk_count": 0,
        "anonymous_count": 1 if contract else 0,
        "bridge_satisfied_count": 1 if contract else 0,
        "submit_precondition_satisfied_count": 1 if contract else 0,
        "unassigned_requirement_count": 0,
        "contract_overflow": False,
        "requirement_overflow": False,
        "source_requirement_overflow": False,
        "island_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "fallback_bridge_overflow": False,
        "contracts": contracts,
        "requirements": requirements,
    }


def sample_capability_rules(graph: bool = False, native: bool = True) -> dict:
    planned_outcome = 0 if native else 4
    return {
        "graph": graph,
        "rule_count": 1,
        "native_supported_count": 1,
        "soft_supported_count": 1,
        "state_command_count": 0,
        "planned_native_count": 1 if native else 0,
        "planned_software_count": 0 if native else 1,
        "planned_unsupported_count": 0,
        "no_blocker_count": 1,
        "profile_disabled_count": 0,
        "op_unsupported_count": 0,
        "source_format_unsupported_count": 0,
        "target_format_unsupported_count": 0,
        "blend_mode_unsupported_count": 0,
        "state_not_encodable_count": 0,
        "resource_not_encodable_count": 0,
        "three_d_state_unsupported_count": 0,
        "material_unsupported_count": 0,
        "vertex_layout_unsupported_count": 0,
        "validation_failed_count": 0,
        "texture_feedback_unsupported_count": 0,
        "command_list_unavailable_count": 0,
        "rule_overflow": False,
        "source_pass_overflow": False,
        "rules": [
            {
                "graph_pass_index": 0,
                "pass_index": 0,
                "op_index": 0,
                "command_kind": 4,
                "planned_outcome": planned_outcome,
                "planned_outcome_name": (
                    "native_hardware" if native else "software_op"
                ),
                "native_supported": True,
                "soft_supported": True,
                "state_command": False,
                "primary_blocker": 0,
                "primary_blocker_name": "none",
                "blocker_mask": 0,
            }
        ],
    }


def sample_cost_policy(
    graph: bool = False,
    *,
    accepted: bool = False,
    role_excluded: bool = True,
    native: bool = False,
    barrier: bool = True,
) -> dict:
    reason_mask = 0
    primary_reason = 0
    primary_name = "none"
    counts = {
        "role_excluded_count": 0,
        "not_native_count": 0,
        "not_submit_candidate_count": 0,
        "barrier_required_count": 0,
    }
    if role_excluded:
        reason_mask |= 1 << 1
        primary_reason = primary_reason or 1
        primary_name = "role_excluded"
        counts["role_excluded_count"] = 1
    if not native:
        reason_mask |= 1 << 2
        primary_reason = primary_reason or 2
        primary_name = "not_native" if primary_reason == 2 else primary_name
        counts["not_native_count"] = 1
    if not accepted:
        reason_mask |= 1 << 3
        primary_reason = primary_reason or 3
        primary_name = (
            "not_submit_candidate" if primary_reason == 3 else primary_name
        )
        counts["not_submit_candidate_count"] = 1
    if barrier:
        reason_mask |= 1 << 5
        primary_reason = primary_reason or 5
        primary_name = "barrier_required" if primary_reason == 5 else primary_name
        counts["barrier_required_count"] = 1
    return {
        "graph": graph,
        "decision_count": 1,
        "accepted_count": 1 if accepted else 0,
        "blocked_count": 0 if accepted else 1,
        "role_excluded_count": counts["role_excluded_count"],
        "not_native_count": counts["not_native_count"],
        "not_submit_candidate_count": counts["not_submit_candidate_count"],
        "missing_upload_handle_count": 0,
        "barrier_required_count": counts["barrier_required_count"],
        "readback_risk_count": 0,
        "fallback_bridge_required_count": 0,
        "cost_submit_count": 0,
        "cost_context_restart_count": 0,
        "cost_target_switch_count": 0,
        "cost_resource_bind_count": 0,
        "cost_state_change_count": 0,
        "cost_barrier_cache_ownership_count": counts["barrier_required_count"],
        "cost_fallback_allocation_count": 0,
        "cost_fallback_composite_count": 0,
        "cost_command_capacity_count": 0,
        "readiness_overflow_count": 0,
        "resource_requirement_overflow_count": 0,
        "chain_overflow_count": 0,
        "source_plan_overflow_count": 0,
        "decision_overflow": False,
        "readiness_overflow": False,
        "requirement_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "decisions": [
            {
                "chain_index": 0,
                "graph_pass_index": 0,
                "original_submit_candidate": accepted,
                "accepted": accepted,
                "primary_reason": primary_reason,
                "primary_reason_name": primary_name,
                "reason_mask": reason_mask,
                "needs_upload_handle": False,
                "needs_barrier": barrier,
                "has_readback_risk": False,
                "fallback_bridgeable": False,
                "resource_requirement_count": 1,
                "cost_pressure": {
                    "submit": 1,
                    "context_restart": 0,
                    "target_switch": 0,
                    "resource_bind": 0,
                    "state_change": 0,
                    "barrier_cache_ownership": counts[
                        "barrier_required_count"
                    ],
                    "fallback_allocation": 0,
                    "fallback_composite": 0,
                    "command_capacity": 0,
                },
            }
        ],
    }


def sample_dry_run_encode(
    graph: bool = False,
    *,
    encoded: bool = False,
    skipped: bool = True,
    role_excluded: bool = True,
    native: bool = False,
    barrier: bool = True,
) -> dict:
    primary_blocker = 0 if encoded else (1 if role_excluded else (2 if not native else 3))
    primary_name = {
        0: "none",
        1: "role_excluded",
        2: "not_native",
        3: "cost_policy_blocked",
    }[primary_blocker]
    blocker_mask = 0
    if role_excluded:
        blocker_mask |= 1 << 1
    if not native:
        blocker_mask |= 1 << 2
    if not encoded:
        blocker_mask |= 1 << 3
    if barrier:
        blocker_mask |= (1 << 5) | (1 << 9)
    return {
        "graph": graph,
        "item_count": 1,
        "encoded_count": 1 if encoded else 0,
        "blocked_count": 0 if encoded or skipped else 1,
        "skipped_count": 1 if skipped and not encoded else 0,
        "role_excluded_count": 1 if role_excluded else 0,
        "not_native_count": 0 if native else 1,
        "cost_policy_blocked_count": 0 if encoded else 1,
        "missing_upload_handle_count": 0,
        "barrier_required_count": 1 if barrier else 0,
        "readback_risk_count": 0,
        "fallback_bridge_required_count": 0,
        "capability_blocker_count": 0,
        "resource_requirement_blocker_count": 1 if barrier else 0,
        "command_list_unavailable_count": 0,
        "command_capacity_count": 0,
        "state_not_encodable_count": 0,
        "unsupported_op_count": 0,
        "validation_failed_count": 0,
        "source_overflow_count": 0,
        "report_overflow_count": 0,
        "estimated_command_count": 1,
        "estimated_command_bytes": 16,
        "item_overflow": False,
        "readiness_overflow": False,
        "requirement_overflow": False,
        "capability_rule_overflow": False,
        "cost_policy_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "items": [
            {
                "chain_index": 0,
                "graph_pass_index": 0,
                "first_pass": 0,
                "pass_count": 1,
                "first_op": 0,
                "op_count": 1,
                "status": 1 if encoded else (0 if skipped else 2),
                "status_name": "encoded" if encoded else ("skipped" if skipped else "blocked"),
                "primary_blocker": primary_blocker,
                "primary_blocker_name": primary_name,
                "blocker_mask": blocker_mask,
                "cost_policy_accepted": encoded,
                "cost_policy_reason_mask": 0 if encoded else 1 << 3,
                "capability_blocker_mask": 0,
                "resource_requirement_count": 1,
                "estimated_command_count": 1,
                "estimated_command_bytes": 16,
                "cost_pressure": {
                    "submit": 1,
                    "context_restart": 0,
                    "target_switch": 0,
                    "resource_bind": 0,
                    "state_change": 0,
                    "barrier_cache_ownership": 1 if barrier else 0,
                    "fallback_allocation": 0,
                    "fallback_composite": 0,
                    "command_capacity": 0,
                },
            }
        ],
    }


def sample_abstract_command_lists(
    graph: bool = False,
    *,
    ready: bool = False,
    skipped: bool = True,
    role_excluded: bool = True,
    native: bool = False,
    barrier: bool = True,
) -> dict:
    status = 0 if ready else (2 if skipped else 1)
    status_name = {0: "ready", 1: "blocked", 2: "skipped"}[status]
    primary_blocker = 0 if ready else (1 if role_excluded else (2 if not native else 4))
    primary_name = {
        0: "none",
        1: "role_excluded",
        2: "dry_run_not_encoded",
        4: "barrier_required",
    }[primary_blocker]
    blocker_mask = 0
    blockers = []
    if role_excluded:
        blocker_mask |= 1 << 1
        blockers.append("role_excluded")
    if not ready:
        blocker_mask |= 1 << 2
        blockers.append("dry_run_not_encoded")
    if barrier:
        blocker_mask |= (1 << 4) | (1 << 8)
        blockers.extend(["barrier_required", "resource_contract_blocker"])
    packet_count = 2 if native else 0
    return {
        "graph": graph,
        "list_count": 1 if native else 0,
        "packet_count": packet_count,
        "ready_count": 1 if ready else 0,
        "blocked_count": 0 if ready or skipped or not native else 1,
        "skipped_count": 1 if skipped and not ready and native else 0,
        "ready_for_future_submit_count": 1 if ready else 0,
        "bind_target_count": 1 if native else 0,
        "bind_resource_count": 0,
        "barrier_count": 0,
        "command_count": 1 if native else 0,
        "fallback_surface_count": 0,
        "fallback_composite_count": 0,
        "readback_blocker_count": 0,
        "estimated_packet_count": packet_count,
        "estimated_packet_bytes": packet_count * 16,
        "role_excluded_count": 1 if role_excluded and native else 0,
        "dry_run_not_encoded_count": 1 if not ready and native else 0,
        "missing_upload_handle_count": 0,
        "barrier_required_count": 1 if barrier and native else 0,
        "readback_risk_count": 0,
        "fallback_bridge_required_count": 0,
        "capability_blocker_count": 0,
        "resource_contract_blocker_count": 1 if barrier and native else 0,
        "command_list_unavailable_count": 0,
        "command_capacity_count": 0,
        "source_overflow_count": 0,
        "list_capacity_overflow_count": 0,
        "packet_capacity_overflow_count": 0,
        "list_overflow": False,
        "packet_overflow": False,
        "contract_overflow": False,
        "dry_run_overflow": False,
        "chain_overflow": False,
        "source_plan_overflow": False,
        "lists": [
            {
                "island_index": 0,
                "graph_pass_index": 0,
                "first_chain": 0,
                "chain_count": 1,
                "first_pass": 0,
                "pass_count": 1,
                "first_op": 0,
                "op_count": 1,
                "first_packet": 0,
                "packet_count": packet_count,
                "status": status,
                "status_name": status_name,
                "primary_blocker": primary_blocker,
                "primary_blocker_name": primary_name,
                "blocker_mask": blocker_mask,
                "blockers": blockers,
                "ready_for_future_submit": ready,
                "bind_target_count": 1,
                "bind_resource_count": 0,
                "barrier_count": 0,
                "command_count": 1,
                "fallback_surface_count": 0,
                "fallback_composite_count": 0,
                "readback_blocker_count": 0,
                "estimated_packet_count": packet_count,
                "estimated_packet_bytes": packet_count * 16,
            }
        ] if native else [],
        "packets": [
            {
                "list_index": 0,
                "island_index": 0,
                "chain_index": 0,
                "graph_pass_index": 0,
                "pass_index": 0,
                "op_index": 0,
                "command_kind": 0,
                "source_requirement_index": 0,
                "kind": 0,
                "kind_name": "bind_target",
                "resource_id": 0,
                "generation": 0,
                "anonymous": True,
                "desired_access": 8,
                "completed_access": 0,
            },
            {
                "list_index": 0,
                "island_index": 0,
                "chain_index": 0,
                "graph_pass_index": 0,
                "pass_index": 0,
                "op_index": 0,
                "command_kind": 1,
                "source_requirement_index": 4294967295,
                "kind": 3,
                "kind_name": "command",
                "resource_id": 0,
                "generation": 0,
                "anonymous": True,
                "desired_access": 0,
                "completed_access": 0,
            },
        ] if native else [],
    }


def sample_command_list_splits(
    graph: bool = False,
    *,
    ready: bool = False,
    skipped: bool = True,
    native: bool = False,
    split: bool = False,
) -> dict:
    status = 0 if ready else (2 if skipped else 1)
    status_name = {0: "ready", 1: "blocked", 2: "skipped"}[status]
    reason = 0 if ready and not split else (3 if split else (2 if skipped else 1))
    reason_name = {
        0: "none",
        1: "source_blocked",
        2: "source_skipped",
        3: "packet_capacity",
    }[reason]
    primary_blocker = 0 if ready else (2 if skipped else 1)
    primary_name = {
        0: "none",
        1: "source_blocked",
        2: "source_skipped",
    }[primary_blocker]
    blocker_mask = 0 if ready else (1 << primary_blocker)
    blockers = [] if ready else [primary_name]
    segment_count = 2 if split and native else (1 if native else 0)
    packet_count = 2 if native else 0
    segments = []
    if native:
        for index in range(segment_count):
            first_packet = index if split else 0
            segment_packets = 1 if split else packet_count
            continuation = index if split else 0
            segments.append(
                {
                    "source_list_index": 0,
                    "island_index": 0,
                    "graph_pass_index": 0,
                    "first_chain": 0,
                    "chain_count": 1,
                    "first_pass": 0,
                    "pass_count": 1,
                    "first_op": 0,
                    "op_count": 1,
                    "first_packet": first_packet,
                    "packet_count": segment_packets,
                    "status": status,
                    "status_name": status_name,
                    "split_reason": reason if index > 0 else (0 if ready else reason),
                    "split_reason_name": reason_name if index > 0 or not ready else "none",
                    "primary_blocker": primary_blocker,
                    "primary_blocker_name": primary_name,
                    "blocker_mask": blocker_mask,
                    "blockers": blockers,
                    "ready_for_future_submit": ready,
                    "continuation_index": continuation,
                    "rebind_target_needed": index > 0,
                    "rebind_resources_needed": False,
                    "bind_target_count": 1 if index == 0 else 0,
                    "bind_resource_count": 0,
                    "barrier_count": 0,
                    "command_count": segment_packets,
                    "fallback_surface_count": 0,
                    "fallback_composite_count": 0,
                    "readback_blocker_count": 0,
                    "estimated_packet_count": segment_packets,
                    "estimated_packet_bytes": segment_packets * 16,
                }
            )
    return {
        "graph": graph,
        "segment_count": segment_count,
        "ready_count": segment_count if ready else 0,
        "blocked_count": 0 if ready or skipped else segment_count,
        "skipped_count": segment_count if skipped and not ready else 0,
        "ready_for_future_submit_count": segment_count if ready else 0,
        "split_count": 1 if split and native else 0,
        "continuation_count": 1 if split and native else 0,
        "rebind_target_count": 1 if split and native else 0,
        "rebind_resources_count": 0,
        "bind_target_count": 1 if native else 0,
        "bind_resource_count": 0,
        "barrier_count": 0,
        "command_count": packet_count,
        "fallback_surface_count": 0,
        "fallback_composite_count": 0,
        "readback_blocker_count": 0,
        "estimated_packet_count": packet_count,
        "estimated_packet_bytes": packet_count * 16,
        "source_blocked_count": 0 if ready or skipped else segment_count,
        "source_skipped_count": segment_count if skipped and not ready else 0,
        "packet_capacity_split_count": 1 if split and native else 0,
        "command_capacity_split_count": 0,
        "barrier_capacity_split_count": 0,
        "bind_capacity_split_count": 0,
        "fallback_bridge_capacity_split_count": 0,
        "byte_capacity_split_count": 0,
        "invalid_policy_count": 0,
        "source_overflow_count": 0,
        "segment_capacity_overflow_count": 0,
        "segment_overflow": False,
        "source_list_overflow": False,
        "source_packet_overflow": False,
        "source_contract_overflow": False,
        "source_dry_run_overflow": False,
        "source_chain_overflow": False,
        "source_plan_overflow": False,
        "segments": segments,
    }


def sample_encode_adapter(
    graph: bool = False,
    *,
    ready: bool = False,
    skipped: bool = True,
    native: bool = False,
    split: bool = False,
) -> dict:
    status = 0 if ready else (2 if skipped else 1)
    status_name = {0: "accepted", 1: "blocked", 2: "skipped"}[status]
    primary_blocker = 0 if ready else (2 if skipped else 1)
    primary_name = {
        0: "none",
        1: "source_blocked",
        2: "source_skipped",
    }[primary_blocker]
    blocker_mask = 0 if ready else (1 << primary_blocker)
    blockers = [] if ready else [primary_name]
    item_count = 2 if split and native else (1 if native else 0)
    packet_count = 2 if native else 0
    items = []
    if native:
        for index in range(item_count):
            first_packet = index if split else 0
            item_packets = 1 if split else packet_count
            continuation = index if split else 0
            items.append(
                {
                    "source_list_index": 0,
                    "segment_index": index,
                    "island_index": 0,
                    "graph_pass_index": 0,
                    "first_chain": 0,
                    "chain_count": 1,
                    "first_pass": 0,
                    "pass_count": 1,
                    "first_op": 0,
                    "op_count": 1,
                    "first_packet": first_packet,
                    "packet_count": item_packets,
                    "status": status,
                    "status_name": status_name,
                    "primary_blocker": primary_blocker,
                    "primary_blocker_name": primary_name,
                    "blocker_mask": blocker_mask,
                    "blockers": blockers,
                    "ready_for_future_submit": ready,
                    "continuation_index": continuation,
                    "rebind_target_needed": index > 0,
                    "rebind_resources_needed": False,
                    "bind_target_count": 1 if index == 0 else 0,
                    "bind_resource_count": 0,
                    "barrier_count": 0,
                    "command_count": item_packets,
                    "fallback_surface_count": 0,
                    "fallback_composite_count": 0,
                    "readback_blocker_count": 0,
                    "estimated_packet_count": item_packets,
                    "estimated_packet_bytes": item_packets * 16,
                }
            )
    return {
        "graph": graph,
        "item_count": item_count,
        "accepted_count": item_count if ready else 0,
        "blocked_count": 0 if ready or skipped else item_count,
        "skipped_count": item_count if skipped and not ready else 0,
        "ready_for_future_submit_count": item_count if ready else 0,
        "continuation_count": 1 if split and native else 0,
        "rebind_target_count": 1 if split and native else 0,
        "rebind_resources_count": 0,
        "bind_target_count": 1 if native else 0,
        "bind_resource_count": 0,
        "barrier_count": 0,
        "command_count": packet_count,
        "fallback_surface_count": 0,
        "fallback_composite_count": 0,
        "readback_blocker_count": 0,
        "estimated_packet_count": packet_count,
        "estimated_packet_bytes": packet_count * 16,
        "source_blocked_count": 0 if ready or skipped else item_count,
        "source_skipped_count": item_count if skipped and not ready else 0,
        "missing_callback_count": 0,
        "adapter_rejected_count": 0,
        "unsupported_packet_count": 0,
        "command_list_unavailable_count": 0,
        "source_overflow_count": 0,
        "report_capacity_overflow_count": 0,
        "report_overflow": False,
        "source_list_overflow": False,
        "source_packet_overflow": False,
        "source_contract_overflow": False,
        "source_dry_run_overflow": False,
        "source_chain_overflow": False,
        "source_plan_overflow": False,
        "source_split_overflow": False,
        "items": items,
    }


def sample_fallback_placement(
    graph: bool = False,
    *,
    placement: bool = False,
    bridged: bool = False,
    blocked: bool = False,
) -> dict:
    kind = 3 if bridged else (5 if blocked else 0)
    kind_name = {
        0: "none",
        3: "bridged_prerender",
        5: "blocked",
    }[kind]
    primary_blocker = 0 if not blocked else 11
    primary_name = "none" if primary_blocker == 0 else "abstract_list_not_ready"
    blocker_mask = 0 if not blocked else (1 << 11)
    blockers = [] if not blocked else ["abstract_list_not_ready"]
    return {
        "graph": graph,
        "placement_count": 1 if placement else 0,
        "non_fallback_chain_count": 1,
        "ordered_direct_count": 0,
        "independent_prerender_count": 0,
        "bridged_prerender_count": 1 if bridged else 0,
        "cache_reuse_candidate_count": 0,
        "blocked_count": 1 if blocked else 0,
        "bridgeable_count": 1 if bridged else 0,
        "pre_renderable_count": 1 if bridged else 0,
        "cacheable_count": 0,
        "preserves_island_count": 1 if bridged else 0,
        "estimated_temporary_bytes": 256 if placement else 0,
        "synthetic_composite_count": 1 if bridged else 0,
        "role_excluded_count": 0,
        "not_software_fallback_count": 0,
        "ordered_dependency_count": 0,
        "readback_required_count": 0,
        "missing_fallback_surface_count": 0,
        "missing_synthetic_composite_count": 0,
        "bridge_target_mismatch_count": 0,
        "workspace_capacity_count": 0,
        "barrier_required_count": 0,
        "resource_contract_blocker_count": 0,
        "abstract_list_not_ready_count": 1 if blocked else 0,
        "source_plan_overflow_count": 0,
        "placement_capacity_overflow_count": 0,
        "placement_overflow": False,
        "source_plan_overflow": False,
        "chain_overflow": False,
        "island_overflow": False,
        "requirement_overflow": False,
        "contract_overflow": False,
        "abstract_list_overflow": False,
        "placements": [
            {
                "chain_index": 1,
                "island_index": 0,
                "graph_pass_index": 0,
                "first_pass": 1,
                "pass_count": 1,
                "first_op": 1,
                "op_count": 1,
                "fallback": 2,
                "fallback_name": "independent_prerender",
                "fallback_surface_index": 0,
                "synthetic_composite_index": 0,
                "cache_hint": 0,
                "cache_hint_name": "none",
                "cache_key_stable": False,
                "bridgeable": bridged,
                "pre_renderable": bridged,
                "cacheable": False,
                "preserves_island": bridged,
                "estimated_temporary_bytes": 256,
                "synthetic_composite_count": 1 if bridged else 0,
                "kind": kind,
                "kind_name": kind_name,
                "primary_blocker": primary_blocker,
                "primary_blocker_name": primary_name,
                "blocker_mask": blocker_mask,
                "blockers": blockers,
            }
        ] if placement else [],
    }


def sample_fallback_workspace_budget(
    graph: bool = False,
    *,
    item: bool = False,
    fit: bool = False,
    bridged: bool = False,
    blocked: bool = False,
) -> dict:
    status = 1 if fit else (2 if blocked else 0)
    status_name = {0: "skipped", 1: "fit", 2: "blocked"}[status]
    primary_blocker = 0 if fit else (3 if blocked else 1)
    primary_name = {
        0: "none",
        1: "ordered_direct",
        3: "placement_blocked",
    }[primary_blocker]
    blocker_mask = 0 if primary_blocker == 0 else (1 << primary_blocker)
    blockers = [] if primary_blocker == 0 else [primary_name]
    return {
        "graph": graph,
        "item_count": 1 if item else 0,
        "fit_count": 1 if fit else 0,
        "blocked_count": 1 if blocked else 0,
        "skipped_count": 1 if item and not fit and not blocked else 0,
        "over_budget_count": 0,
        "bridgeable_count": 1 if bridged else 0,
        "pre_renderable_count": 1 if bridged else 0,
        "cacheable_count": 0,
        "preserves_island_count": 1 if bridged else 0,
        "estimated_temporary_bytes": 256 if item else 0,
        "synthetic_composite_count": 1 if bridged else 0,
        "ordered_direct_count": 1 if item and not fit and not blocked else 0,
        "not_workspace_candidate_count": 0,
        "placement_blocked_count": 1 if blocked else 0,
        "temporary_bytes_over_budget_count": 0,
        "synthetic_composite_over_budget_count": 0,
        "source_placement_overflow_count": 0,
        "source_plan_overflow_count": 0,
        "chain_overflow_count": 0,
        "island_overflow_count": 0,
        "requirement_overflow_count": 0,
        "contract_overflow_count": 0,
        "abstract_list_overflow_count": 0,
        "report_capacity_overflow_count": 0,
        "report_overflow": False,
        "source_placement_overflow": False,
        "source_plan_overflow": False,
        "chain_overflow": False,
        "island_overflow": False,
        "requirement_overflow": False,
        "contract_overflow": False,
        "abstract_list_overflow": False,
        "items": [
            {
                "source_placement_index": 0,
                "chain_index": 1,
                "island_index": 0,
                "graph_pass_index": 0,
                "first_pass": 1,
                "pass_count": 1,
                "first_op": 1,
                "op_count": 1,
                "fallback": 2,
                "fallback_name": "independent_prerender",
                "placement_kind": 3 if bridged else 1,
                "placement_kind_name": (
                    "bridged_prerender" if bridged else "ordered_direct"
                ),
                "placement_primary_blocker": 0,
                "placement_primary_blocker_name": "none",
                "placement_blocker_mask": 0,
                "fallback_surface_index": 0,
                "synthetic_composite_index": 0,
                "cache_hint": 0,
                "cache_hint_name": "none",
                "cache_key_stable": False,
                "bridgeable": bridged,
                "pre_renderable": bridged,
                "cacheable": False,
                "preserves_island": bridged,
                "estimated_temporary_bytes": 256,
                "synthetic_composite_count": 1 if bridged else 0,
                "status": status,
                "status_name": status_name,
                "primary_blocker": primary_blocker,
                "primary_blocker_name": primary_name,
                "blocker_mask": blocker_mask,
                "blockers": blockers,
            }
        ] if item else [],
    }


def sample_bridged_islands(graph: bool = False) -> dict:
    islands = sample_islands(graph)
    islands.update(
        {
            "island_count": 1,
            "native_island_count": 1,
            "bridged_island_count": 1,
            "bridged_fallback_count": 1,
            "fallback_surface_count": 1,
            "synthetic_composite_count": 1,
            "barrier_count": 0,
            "estimated_submit_count": 1,
            "estimated_context_restart_count": 0,
            "items": [
                {
                    "graph_pass_index": 0,
                    "first_chain": 0,
                    "chain_count": 3,
                    "first_pass": 0,
                    "pass_count": 3,
                    "first_op": 0,
                    "op_count": 3,
                    "native_chain_count": 2,
                    "bridged_fallback_count": 1,
                    "fallback_surface_count": 1,
                    "synthetic_composite_count": 1,
                    "barrier_count": 0,
                    "estimated_submit_count": 1,
                    "estimated_context_restart_count": 0,
                    "break_reason": 0,
                    "break_reason_name": "none",
                    "cost": {"cpu_cycles": 12, "gpu_cycles": 3},
                }
            ],
        }
    )
    return islands


def sample_schedule() -> dict:
    return {
        "pass_count": 2,
        "dependency_count": 1,
        "step_count": 2,
        "dependency_overflow": False,
        "schedule_overflow": False,
        "scratch_overflow": False,
        "cycle_detected": False,
        "dependencies": [
            {
                "producer_pass_index": 0,
                "consumer_pass_index": 1,
                "access_index": 2,
                "command_kind": 6,
                "resource_id": 301,
                "generation": 7,
                "anonymous": False,
            }
        ],
        "steps": [
            {"pass_index": 0, "dependency_count": 0},
            {"pass_index": 1, "dependency_count": 1},
        ],
    }


def sample_graph_diag(implementation: str = "clang") -> dict:
    diag = sample_diag(implementation)
    diag["scene"] = "diagnostic-graph"
    diag["profile"] = "fgfx-2d"
    diag["plan"]["graph_stats"] = {"pass_count": 2, "hazard_count": 0}
    diag["schedule"] = sample_schedule()
    diag["chains"] = sample_chains(graph=True)
    diag["chains"]["chain_count"] = 2
    diag["chains"]["software_op_count"] = 2
    diag["chains"]["estimated_submit_count"] = 2
    diag["chains"]["estimated_context_restart_count"] = 1
    diag["chains"]["items"].append(copy.deepcopy(diag["chains"]["items"][0]))
    diag["chains"]["items"][1]["graph_pass_index"] = 1
    diag["chains"]["items"][1]["estimated_context_restart_count"] = 1
    diag["islands"] = sample_islands(graph=True)
    diag["chain_readiness"] = sample_chain_readiness(graph=True)
    diag["chain_readiness"]["item_count"] = 2
    diag["chain_readiness"]["needs_barrier_count"] = 2
    diag["chain_readiness"]["items"].append(
        copy.deepcopy(diag["chain_readiness"]["items"][0])
    )
    diag["chain_readiness"]["items"][1]["chain_index"] = 1
    diag["chain_readiness"]["items"][1]["graph_pass_index"] = 1
    diag["resource_requirements"] = sample_resource_requirements(graph=True)
    diag["resource_requirements"]["item_count"] = 2
    diag["resource_requirements"]["barrier_count"] = 2
    diag["resource_requirements"]["items"].append(
        copy.deepcopy(diag["resource_requirements"]["items"][0])
    )
    diag["resource_requirements"]["items"][1]["chain_index"] = 1
    diag["resource_requirements"]["items"][1]["graph_pass_index"] = 1
    diag["island_resource_contracts"] = sample_island_resource_contracts(
        graph=True
    )
    diag["capability_rules"] = sample_capability_rules(graph=True, native=False)
    diag["capability_rules"]["rule_count"] = 2
    diag["capability_rules"]["native_supported_count"] = 2
    diag["capability_rules"]["soft_supported_count"] = 2
    diag["capability_rules"]["planned_software_count"] = 2
    diag["capability_rules"]["no_blocker_count"] = 2
    diag["capability_rules"]["rules"].append(
        copy.deepcopy(diag["capability_rules"]["rules"][0])
    )
    diag["capability_rules"]["rules"][1]["graph_pass_index"] = 1
    diag["capability_rules"]["rules"][1]["pass_index"] = 1
    diag["capability_rules"]["rules"][1]["op_index"] = 1
    diag["cost_policy"] = sample_cost_policy(graph=True)
    diag["cost_policy"]["decision_count"] = 2
    diag["cost_policy"]["blocked_count"] = 2
    diag["cost_policy"]["role_excluded_count"] = 2
    diag["cost_policy"]["not_native_count"] = 2
    diag["cost_policy"]["not_submit_candidate_count"] = 2
    diag["cost_policy"]["barrier_required_count"] = 2
    diag["cost_policy"]["cost_barrier_cache_ownership_count"] = 2
    diag["cost_policy"]["decisions"].append(
        copy.deepcopy(diag["cost_policy"]["decisions"][0])
    )
    diag["cost_policy"]["decisions"][1]["chain_index"] = 1
    diag["cost_policy"]["decisions"][1]["graph_pass_index"] = 1
    diag["dry_run_encode"] = sample_dry_run_encode(graph=True)
    diag["dry_run_encode"]["item_count"] = 2
    diag["dry_run_encode"]["skipped_count"] = 2
    diag["dry_run_encode"]["role_excluded_count"] = 2
    diag["dry_run_encode"]["not_native_count"] = 2
    diag["dry_run_encode"]["cost_policy_blocked_count"] = 2
    diag["dry_run_encode"]["barrier_required_count"] = 2
    diag["dry_run_encode"]["resource_requirement_blocker_count"] = 2
    diag["dry_run_encode"]["estimated_command_count"] = 2
    diag["dry_run_encode"]["estimated_command_bytes"] = 32
    diag["dry_run_encode"]["items"].append(
        copy.deepcopy(diag["dry_run_encode"]["items"][0])
    )
    diag["dry_run_encode"]["items"][1]["chain_index"] = 1
    diag["dry_run_encode"]["items"][1]["graph_pass_index"] = 1
    diag["command_list_splits"] = sample_command_list_splits(graph=True)
    diag["encode_adapter"] = sample_encode_adapter(graph=True)
    diag["fallback_placement"] = sample_fallback_placement(graph=True)
    diag["fallback_workspace_budget"] = sample_fallback_workspace_budget(
        graph=True
    )
    diag["backend_previews"] = sample_backend_previews(graph=True)
    diag["selected_execution_manifest"] = (
        fgfx_golden.build_selected_execution_manifest(diag["backend_previews"])
    )
    return diag


def assert_raises_value_error(fn) -> None:
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("expected ValueError")


def test_normalize_ignores_implementation_only() -> None:
    clang = sample_diag("clang")
    rust = sample_diag("rust")
    assert fgfx_golden.normalize_diagnostics(clang) == (
        fgfx_golden.normalize_diagnostics(rust)
    )

    rust["plan"]["cost"]["cpu_cycles"] = 13
    assert fgfx_golden.normalize_diagnostics(clang) != (
        fgfx_golden.normalize_diagnostics(rust)
    )


def test_validate_diagnostics_schema() -> None:
    diag = sample_diag()
    fgfx_golden.validate_diagnostics(diag, "sample")

    missing_top = copy.deepcopy(diag)
    del missing_top["target"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_top, "missing-top")
    )

    missing_plan = copy.deepcopy(diag)
    del missing_plan["plan"]["stats"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_plan, "missing-plan")
    )

    missing_schedule = copy.deepcopy(diag)
    del missing_schedule["schedule"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_schedule, "missing-schedule"
        )
    )

    missing_chains = copy.deepcopy(diag)
    del missing_chains["chains"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_chains, "missing-chains")
    )

    missing_islands = copy.deepcopy(diag)
    del missing_islands["islands"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_islands, "missing-islands"
        )
    )

    missing_readiness = copy.deepcopy(diag)
    del missing_readiness["chain_readiness"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_readiness, "missing-readiness"
        )
    )

    missing_requirements = copy.deepcopy(diag)
    del missing_requirements["resource_requirements"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_requirements, "missing-requirements"
        )
    )

    missing_island_contracts = copy.deepcopy(diag)
    del missing_island_contracts["island_resource_contracts"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_island_contracts, "missing-island-contracts"
        )
    )

    missing_capability_rules = copy.deepcopy(diag)
    del missing_capability_rules["capability_rules"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_capability_rules, "missing-capability-rules"
        )
    )

    missing_cost_policy = copy.deepcopy(diag)
    del missing_cost_policy["cost_policy"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_cost_policy, "missing-cost-policy"
        )
    )

    missing_dry_run = copy.deepcopy(diag)
    del missing_dry_run["dry_run_encode"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_dry_run, "missing-dry-run"
        )
    )

    missing_abstract_lists = copy.deepcopy(diag)
    del missing_abstract_lists["abstract_command_lists"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_abstract_lists, "missing-abstract-lists"
        )
    )

    missing_command_list_splits = copy.deepcopy(diag)
    del missing_command_list_splits["command_list_splits"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_command_list_splits, "missing-command-list-splits"
        )
    )

    missing_fallback_placement = copy.deepcopy(diag)
    del missing_fallback_placement["fallback_placement"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_fallback_placement, "missing-fallback-placement"
        )
    )

    missing_fallback_workspace_budget = copy.deepcopy(diag)
    del missing_fallback_workspace_budget["fallback_workspace_budget"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_fallback_workspace_budget,
            "missing-fallback-workspace-budget",
        )
    )

    missing_previews = copy.deepcopy(diag)
    del missing_previews["backend_previews"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_previews, "missing-previews"
        )
    )

    missing_selected_execution = copy.deepcopy(diag)
    del missing_selected_execution["selected_execution_manifest"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_selected_execution, "missing-selected-execution"
        )
    )

    bad_chain = copy.deepcopy(diag)
    del bad_chain["chains"]["items"][0]["kind_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(bad_chain, "bad-chain")
    )

    bad_island = copy.deepcopy(diag)
    bad_island["islands"] = sample_bridged_islands()
    del bad_island["islands"]["items"][0]["break_reason_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(bad_island, "bad-island")
    )

    bad_readiness = copy.deepcopy(diag)
    del bad_readiness["chain_readiness"]["items"][0]["break_detail_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_readiness, "bad-readiness"
        )
    )

    bad_requirements = copy.deepcopy(diag)
    del bad_requirements["resource_requirements"]["items"][0]["kind_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_requirements, "bad-requirements"
        )
    )

    bad_island_contracts = copy.deepcopy(diag)
    bad_island_contracts["island_resource_contracts"] = (
        sample_island_resource_contracts(contract=True)
    )
    del bad_island_contracts["island_resource_contracts"]["contracts"][0][
        "blockers"
    ]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_island_contracts, "bad-island-contracts"
        )
    )

    bad_preview_island_contracts = copy.deepcopy(diag)
    del bad_preview_island_contracts["backend_previews"][2][
        "island_resource_contracts"
    ]["requirements"][0]["source_requirement_index"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_island_contracts, "bad-preview-island-contracts"
        )
    )

    bad_schedule = sample_graph_diag()
    del bad_schedule["schedule"]["steps"][0]["dependency_count"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(bad_schedule, "bad-schedule")
    )

    bad_preview = copy.deepcopy(diag)
    del bad_preview["backend_previews"][1]["chains"]["items"][0]["kind_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview, "bad-preview-chain"
        )
    )

    bad_preview_readiness = copy.deepcopy(diag)
    del bad_preview_readiness["backend_previews"][2]["chain_readiness"]["items"][0][
        "cost_pressure"
    ]["resource_bind"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_readiness, "bad-preview-readiness"
        )
    )

    bad_preview_requirements = copy.deepcopy(diag)
    del bad_preview_requirements["backend_previews"][2][
        "resource_requirements"
    ]["items"][0]["desired_access"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_requirements, "bad-preview-requirements"
        )
    )

    bad_capability_rules = copy.deepcopy(diag)
    del bad_capability_rules["capability_rules"]["rules"][0][
        "primary_blocker_name"
    ]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_capability_rules, "bad-capability-rules"
        )
    )

    bad_preview_capability_rules = copy.deepcopy(diag)
    del bad_preview_capability_rules["backend_previews"][2][
        "capability_rules"
    ]["rules"][0]["blocker_mask"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_capability_rules, "bad-preview-capability-rules"
        )
    )

    bad_cost_policy = copy.deepcopy(diag)
    del bad_cost_policy["cost_policy"]["decisions"][0]["primary_reason_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_cost_policy, "bad-cost-policy"
        )
    )

    bad_preview_cost_policy = copy.deepcopy(diag)
    del bad_preview_cost_policy["backend_previews"][2]["cost_policy"][
        "decisions"
    ][0]["reason_mask"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_cost_policy, "bad-preview-cost-policy"
        )
    )

    bad_dry_run = copy.deepcopy(diag)
    del bad_dry_run["dry_run_encode"]["items"][0]["primary_blocker_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_dry_run, "bad-dry-run"
        )
    )

    bad_preview_dry_run = copy.deepcopy(diag)
    del bad_preview_dry_run["backend_previews"][2]["dry_run_encode"][
        "items"
    ][0]["blocker_mask"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_dry_run, "bad-preview-dry-run"
        )
    )

    bad_abstract_lists = copy.deepcopy(diag)
    bad_abstract_lists["abstract_command_lists"] = sample_abstract_command_lists(
        native=True, ready=True, skipped=False, role_excluded=False, barrier=False
    )
    del bad_abstract_lists["abstract_command_lists"]["lists"][0]["status_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_abstract_lists, "bad-abstract-lists"
        )
    )

    bad_preview_abstract_lists = copy.deepcopy(diag)
    del bad_preview_abstract_lists["backend_previews"][2][
        "abstract_command_lists"
    ]["packets"][0]["kind_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_abstract_lists, "bad-preview-abstract-lists"
        )
    )

    bad_command_list_splits = copy.deepcopy(diag)
    bad_command_list_splits["command_list_splits"] = sample_command_list_splits(
        native=True, ready=True, skipped=False
    )
    del bad_command_list_splits["command_list_splits"]["segments"][0][
        "status_name"
    ]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_command_list_splits, "bad-command-list-splits"
        )
    )

    bad_preview_command_list_splits = copy.deepcopy(diag)
    del bad_preview_command_list_splits["backend_previews"][2][
        "command_list_splits"
    ]["segments"][0]["split_reason_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_command_list_splits,
            "bad-preview-command-list-splits",
        )
    )

    missing_encode_adapter = copy.deepcopy(diag)
    del missing_encode_adapter["encode_adapter"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_encode_adapter, "missing-encode-adapter"
        )
    )

    bad_encode_adapter = copy.deepcopy(diag)
    bad_encode_adapter["encode_adapter"] = sample_encode_adapter(
        native=True, ready=True, skipped=False
    )
    del bad_encode_adapter["encode_adapter"]["items"][0]["status_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_encode_adapter, "bad-encode-adapter"
        )
    )

    bad_preview_encode_adapter = copy.deepcopy(diag)
    del bad_preview_encode_adapter["backend_previews"][2]["encode_adapter"][
        "items"
    ][0]["primary_blocker_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_encode_adapter,
            "bad-preview-encode-adapter",
        )
    )

    bad_fallback_placement = copy.deepcopy(diag)
    bad_fallback_placement["fallback_placement"] = sample_fallback_placement(
        placement=True, bridged=True
    )
    del bad_fallback_placement["fallback_placement"]["placements"][0][
        "kind_name"
    ]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_fallback_placement, "bad-fallback-placement"
        )
    )

    bad_fallback_workspace_budget = copy.deepcopy(diag)
    bad_fallback_workspace_budget[
        "fallback_workspace_budget"
    ] = sample_fallback_workspace_budget(item=True, fit=True, bridged=True)
    del bad_fallback_workspace_budget["fallback_workspace_budget"]["items"][0][
        "status_name"
    ]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_fallback_workspace_budget,
            "bad-fallback-workspace-budget",
        )
    )

    bad_preview_fallback_placement = copy.deepcopy(diag)
    del bad_preview_fallback_placement["backend_previews"][2][
        "fallback_placement"
    ]["placements"][0]["blockers"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_fallback_placement,
            "bad-preview-fallback-placement",
        )
    )

    bad_preview_fallback_workspace_budget = copy.deepcopy(diag)
    del bad_preview_fallback_workspace_budget["backend_previews"][2][
        "fallback_workspace_budget"
    ]["items"][0]["status_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_fallback_workspace_budget,
            "bad-preview-fallback-workspace-budget",
        )
    )

    bad_selected_execution = copy.deepcopy(diag)
    del bad_selected_execution["selected_execution_manifest"][
        "execution_units"
    ][0]["status_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_selected_execution, "bad-selected-execution"
        )
    )

    bad_selected_workspace = copy.deepcopy(diag)
    del bad_selected_workspace["selected_execution_manifest"][
        "workspace_budget_summary"
    ]["fit_count"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_selected_workspace, "bad-selected-workspace"
        )
    )

    stale_selected_execution = copy.deepcopy(diag)
    stale_selected_execution["selected_execution_manifest"][
        "selected_role"
    ] = "blitter2d"
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            stale_selected_execution, "stale-selected-execution"
        )
    )

    bad_trace_abstract_ready = copy.deepcopy(diag)
    bad_trace_abstract_ready["backend_previews"][1]["abstract_command_lists"][
        "ready_for_future_submit_count"
    ] = 1
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_abstract_ready, "bad-trace-abstract-ready"
        )
    )

    bad_trace_split_ready = copy.deepcopy(diag)
    bad_trace_split_ready["backend_previews"][1]["command_list_splits"][
        "ready_for_future_submit_count"
    ] = 1
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_split_ready, "bad-trace-split-ready"
        )
    )

    bad_trace_dry_run = copy.deepcopy(diag)
    bad_trace_dry_run["backend_previews"][1]["dry_run_encode"][
        "encoded_count"
    ] = 1
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_dry_run, "bad-trace-dry-run"
        )
    )

    bad_trace_encode_adapter = copy.deepcopy(diag)
    bad_trace_encode_adapter["backend_previews"][1]["encode_adapter"][
        "accepted_count"
    ] = 1
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_encode_adapter, "bad-trace-encode-adapter"
        )
    )

    bad_trace_submit = copy.deepcopy(diag)
    bad_trace_submit["backend_previews"][1]["chain_readiness"][
        "submit_candidate_count"
    ] = 1
    bad_trace_submit["backend_previews"][1]["chain_readiness"]["items"][0][
        "submit_candidate"
    ] = True
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_submit, "bad-trace-submit"
        )
    )

    bad_preview_submit = copy.deepcopy(diag)
    bad_preview_submit["backend_previews"][0]["real_submit"] = True
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_preview_submit, "bad-preview-submit"
        )
    )

    missing_preview_semantics = copy.deepcopy(diag)
    del missing_preview_semantics["backend_previews"][1]["role_class"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_preview_semantics, "missing-preview-semantics"
        )
    )

    bad_trace_candidate = copy.deepcopy(diag)
    bad_trace_candidate["backend_previews"][1][
        "candidate_for_hardware_island"
    ] = True
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_candidate, "bad-trace-candidate"
        )
    )

    bad_trace_recorder = copy.deepcopy(diag)
    bad_trace_recorder["backend_previews"][1]["records_diagnostics"] = False
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_trace_recorder, "bad-trace-recorder"
        )
    )

    bad_soft_pixels = copy.deepcopy(diag)
    bad_soft_pixels["backend_previews"][0]["draws_pixels"] = False
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            bad_soft_pixels, "bad-soft-pixels"
        )
    )

    missing_event = copy.deepcopy(diag)
    del missing_event["events"][0]["flags"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_event, "missing-event")
    )

    missing_decoded = copy.deepcopy(diag)
    del missing_decoded["events"][0]["flags_decoded"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_decoded, "missing-decoded")
    )


def test_diagnostics_summary_is_stable() -> None:
    scene = {"name": "diagnostic-smoke", "profile": "2d"}
    normalized = fgfx_golden.normalize_diagnostics(sample_diag())
    digest = fgfx_golden.diagnostics_sha256(normalized)
    summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)

    assert summary["name"] == "diagnostic-smoke"
    assert summary["target"]["width"] == 8
    assert summary["normalized_sha256"] == digest
    assert summary["plan"]["pass_count"] == 1
    assert summary["plan"]["stats"]["native"] == 1
    assert summary["plan"]["graph_stats"]["barriers"] == 0
    assert summary["schedule"] is None
    assert summary["chains"]["chain_count"] == 1
    assert summary["chains"]["software_op_count"] == 1
    assert not summary["chains"]["graph"]
    assert summary["islands"]["island_count"] == 0
    assert not summary["islands"]["graph"]
    assert summary["chain_readiness"]["item_count"] == 1
    assert summary["chain_readiness"]["needs_barrier_count"] == 1
    assert summary["chain_readiness"]["submit_candidate_count"] == 0
    assert summary["resource_requirements"]["item_count"] == 1
    assert summary["resource_requirements"]["barrier_count"] == 1
    assert summary["resource_requirements"]["anonymous_count"] == 1
    assert summary["island_resource_contracts"]["contract_count"] == 0
    assert summary["island_resource_contracts"]["requirement_count"] == 0
    assert (
        summary["island_resource_contracts"][
            "submit_precondition_satisfied_count"
        ]
        == 0
    )
    assert summary["capability_rules"]["rule_count"] == 1
    assert summary["capability_rules"]["native_supported_count"] == 1
    assert summary["capability_rules"]["no_blocker_count"] == 1
    assert summary["cost_policy"]["decision_count"] == 1
    assert summary["cost_policy"]["blocked_count"] == 1
    assert summary["cost_policy"]["role_excluded_count"] == 1
    assert summary["dry_run_encode"]["item_count"] == 1
    assert summary["dry_run_encode"]["encoded_count"] == 0
    assert summary["dry_run_encode"]["skipped_count"] == 1
    assert summary["dry_run_encode"]["role_excluded_count"] == 1
    assert summary["abstract_command_lists"]["list_count"] == 0
    assert summary["abstract_command_lists"]["packet_count"] == 0
    assert summary["abstract_command_lists"]["ready_count"] == 0
    assert summary["command_list_splits"]["segment_count"] == 0
    assert summary["command_list_splits"]["ready_count"] == 0
    assert summary["command_list_splits"]["split_count"] == 0
    assert summary["encode_adapter"]["item_count"] == 0
    assert summary["encode_adapter"]["accepted_count"] == 0
    assert summary["fallback_placement"]["placement_count"] == 0
    assert summary["fallback_placement"]["blocked_count"] == 0
    assert summary["fallback_workspace_budget"]["item_count"] == 0
    assert summary["fallback_workspace_budget"]["fit_count"] == 0
    assert summary["selected_execution_manifest"]["status"] == "selected"
    assert summary["selected_execution_manifest"]["selected_role"] == "nemap"
    assert summary["selected_execution_manifest"]["execution_unit_count"] == 1
    assert summary["selected_execution_manifest"]["accepted_count"] == 1
    assert (
        summary["selected_execution_manifest"][
            "ready_for_future_submit_count"
        ]
        == 1
    )
    assert summary["selected_execution_manifest"]["fallback_placement_count"] == 1
    workspace_summary = summary["selected_execution_manifest"][
        "workspace_budget_summary"
    ]
    assert workspace_summary["item_count"] == 1
    assert workspace_summary["fit_count"] == 1
    assert workspace_summary["blocked_count"] == 0
    assert workspace_summary["bridgeable_count"] == 1
    assert workspace_summary["estimated_temporary_bytes"] == 256
    assert workspace_summary["report_overflow"] is False
    assert len(summary["backend_previews"]) == 4
    assert summary["backend_previews"][0]["role"] == "soft"
    assert summary["backend_previews"][0]["role_class"] == "software_oracle"
    assert summary["backend_previews"][0]["draws_pixels"] is True
    assert summary["backend_previews"][0]["real_submit"] is False
    assert summary["backend_previews"][0]["dry_run_encoded_count"] == 0
    assert summary["backend_previews"][1]["native_hardware_count"] == 1
    assert (
        summary["backend_previews"][1]["role_class"]
        == "diagnostics_recorder"
    )
    assert summary["backend_previews"][1]["records_diagnostics"] is True
    assert (
        summary["backend_previews"][1]["candidate_for_hardware_island"]
        is False
    )
    assert summary["backend_previews"][1]["candidate_native_hardware_count"] == 0
    assert summary["backend_previews"][1]["diagnostic_native_hardware_count"] == 1
    assert summary["backend_previews"][1]["diagnostic_submit_count"] == 0
    assert summary["backend_previews"][2]["encodes_commands"] is True
    assert (
        summary["backend_previews"][2]["candidate_for_hardware_island"]
        is True
    )
    assert summary["backend_previews"][2]["candidate_native_hardware_count"] == 1
    assert summary["backend_previews"][2]["candidate_submit_count"] == 1
    assert summary["backend_previews"][2]["resource_requirement_count"] == 1
    assert summary["backend_previews"][2]["gpu_write_target_count"] == 1
    assert summary["backend_previews"][2]["island_resource_contract_count"] == 1
    assert summary["backend_previews"][2]["island_resource_requirement_count"] == 1
    assert (
        summary["backend_previews"][2][
            "island_contract_submit_precondition_satisfied_count"
        ]
        == 1
    )
    assert summary["backend_previews"][2]["capability_rule_count"] == 1
    assert (
        summary["backend_previews"][2]["capability_native_supported_count"]
        == 1
    )
    assert summary["backend_previews"][2]["cost_policy_accepted_count"] == 1
    assert summary["backend_previews"][2]["cost_policy_blocked_count"] == 0
    assert summary["backend_previews"][2]["dry_run_encoded_count"] == 1
    assert summary["backend_previews"][2]["dry_run_item_count"] == 1
    assert summary["backend_previews"][2]["abstract_list_count"] == 1
    assert summary["backend_previews"][2]["abstract_ready_count"] == 1
    assert (
        summary["backend_previews"][2][
            "abstract_ready_for_future_submit_count"
        ]
        == 1
    )
    assert summary["backend_previews"][2]["abstract_packet_count"] == 2
    assert summary["backend_previews"][2]["command_list_split_segment_count"] == 1
    assert summary["backend_previews"][2]["command_list_split_ready_count"] == 1
    assert (
        summary["backend_previews"][2][
            "command_list_split_ready_for_future_submit_count"
        ]
        == 1
    )
    assert summary["backend_previews"][2]["encode_adapter_item_count"] == 1
    assert summary["backend_previews"][2]["encode_adapter_accepted_count"] == 1
    assert (
        summary["backend_previews"][2][
            "encode_adapter_ready_for_future_submit_count"
        ]
        == 1
    )
    assert summary["backend_previews"][2]["fallback_placement_count"] == 1
    assert (
        summary["backend_previews"][2][
            "fallback_placement_bridged_prerender_count"
        ]
        == 1
    )
    assert summary["event_count"] == 2
    assert summary["event_kind_counts"] == {"frame_end": 1, "pass_begin": 1}
    assert summary["flag_counts"] == {"pass_ordered_direct_software": 1}

    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    assert aggregate["profiles"] == {"2d": 1}
    assert aggregate["event_kind_totals"] == {"frame_end": 1, "pass_begin": 1}
    assert aggregate["flag_totals"] == {"pass_ordered_direct_software": 1}
    assert aggregate["chain_scene_count"] == 1
    assert aggregate["chain_stat_totals"]["chain_count"] == 1
    assert aggregate["chain_stat_totals"]["software_op_count"] == 1
    assert aggregate["graph_chain_scenes"] == []
    assert aggregate["island_scene_count"] == 1
    assert aggregate["island_stat_totals"]["island_count"] == 0
    assert aggregate["bridged_island_scenes"] == []
    assert aggregate["readiness_scene_count"] == 1
    assert aggregate["readiness_stat_totals"]["item_count"] == 1
    assert aggregate["readiness_stat_totals"]["needs_barrier_count"] == 1
    assert aggregate["resource_requirement_scene_count"] == 1
    assert aggregate["resource_requirement_stat_totals"]["item_count"] == 1
    assert aggregate["resource_requirement_stat_totals"]["barrier_count"] == 1
    assert aggregate["island_resource_contract_scene_count"] == 1
    assert aggregate["island_resource_contract_stat_totals"]["contract_count"] == 0
    assert (
        aggregate["island_resource_contract_stat_totals"][
            "submit_precondition_satisfied_count"
        ]
        == 0
    )
    assert aggregate["capability_rule_scene_count"] == 1
    assert aggregate["capability_rule_stat_totals"]["rule_count"] == 1
    assert (
        aggregate["capability_rule_stat_totals"]["native_supported_count"]
        == 1
    )
    assert aggregate["cost_policy_scene_count"] == 1
    assert aggregate["cost_policy_stat_totals"]["decision_count"] == 1
    assert aggregate["cost_policy_stat_totals"]["blocked_count"] == 1
    assert aggregate["dry_run_encode_scene_count"] == 1
    assert aggregate["dry_run_encode_stat_totals"]["item_count"] == 1
    assert aggregate["dry_run_encode_stat_totals"]["skipped_count"] == 1
    assert aggregate["abstract_command_list_scene_count"] == 1
    assert aggregate["abstract_command_list_stat_totals"]["list_count"] == 0
    assert aggregate["abstract_command_list_stat_totals"]["packet_count"] == 0
    assert aggregate["command_list_split_scene_count"] == 1
    assert aggregate["command_list_split_stat_totals"]["segment_count"] == 0
    assert aggregate["command_list_split_stat_totals"]["ready_count"] == 0
    assert aggregate["encode_adapter_scene_count"] == 1
    assert aggregate["encode_adapter_stat_totals"]["item_count"] == 0
    assert aggregate["encode_adapter_stat_totals"]["accepted_count"] == 0
    assert aggregate["fallback_placement_scene_count"] == 1
    assert aggregate["fallback_placement_stat_totals"]["placement_count"] == 0
    assert aggregate["fallback_workspace_budget_scene_count"] == 1
    assert (
        aggregate["fallback_workspace_budget_stat_totals"]["item_count"] == 0
    )
    assert aggregate["selected_execution_scene_count"] == 1
    assert aggregate["selected_execution_status_counts"]["selected"] == 1
    assert aggregate["selected_execution_selected_role_counts"]["nemap"] == 1
    assert (
        aggregate["selected_execution_primary_reason_counts"][
            "ready_abstract_list"
        ]
        == 1
    )
    assert (
        aggregate["selected_execution_stat_totals"]["execution_unit_count"]
        == 1
    )
    assert aggregate["selected_execution_stat_totals"]["accepted_count"] == 1
    assert (
        aggregate["selected_execution_stat_totals"][
            "ready_for_future_submit_count"
        ]
        == 1
    )
    assert aggregate["selected_execution_workspace_budget_scene_count"] == 1
    assert (
        aggregate["selected_execution_workspace_budget_stat_totals"][
            "item_count"
        ]
        == 1
    )
    assert (
        aggregate["selected_execution_workspace_budget_stat_totals"][
            "fit_count"
        ]
        == 1
    )
    assert (
        aggregate["selected_execution_workspace_budget_stat_totals"][
            "estimated_temporary_bytes"
        ]
        == 256
    )
    assert aggregate["selected_execution_workspace_budget_overflow_scenes"] == []
    assert aggregate["selected_execution_real_submit_scenes"] == []
    assert aggregate["selected_execution_preview_error_scenes"] == []
    assert aggregate["selected_execution_preview_overflow_scenes"] == []
    assert aggregate["backend_preview_role_totals"]["soft"]["preview_count"] == 1
    assert aggregate["backend_preview_role_totals"]["nemap"]["native_island_count"] == 1
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "resource_requirement_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "island_resource_contract_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "island_contract_submit_precondition_satisfied_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "encode_adapter_accepted_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["trace"][
            "candidate_native_hardware_count"
        ]
        == 0
    )
    assert (
        aggregate["backend_preview_role_totals"]["trace"][
            "diagnostic_native_hardware_count"
        ]
        == 1
    )
    assert aggregate["backend_preview_role_totals"]["trace"]["diagnostic_submit_count"] == 0
    assert aggregate["backend_preview_role_totals"]["nemap"]["candidate_submit_count"] == 1
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "capability_native_supported_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "cost_policy_accepted_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "dry_run_encoded_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "abstract_ready_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "abstract_ready_for_future_submit_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "command_list_split_ready_for_future_submit_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "fallback_placement_bridged_prerender_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_totals"]["nemap"][
            "candidate_native_island_count"
        ]
        == 1
    )
    assert (
        aggregate["backend_preview_role_semantics"]["trace"][
            "candidate_for_hardware_island"
        ]
        is False
    )
    scorecard = aggregate["backend_candidate_scorecard"]
    assert scorecard["policy"] == "raw_gates"
    assert scorecard["weighted"] is False
    assert scorecard["candidate_roles"] == ["blitter2d", "nemap"]
    assert scorecard["baseline_roles"] == ["soft", "trace"]
    assert scorecard["hard_gates"]["passed"] is True
    scorecard_rows = {row["role"]: row for row in scorecard["rows"]}
    assert (
        scorecard_rows["trace"]["inclusion_class"]
        == "diagnostics_recorder_baseline"
    )
    assert scorecard_rows["trace"]["included_in_hardware_candidate_score"] is False
    assert scorecard_rows["trace"]["submit_candidate_count"] == 0
    assert scorecard_rows["nemap"]["included_in_hardware_candidate_score"] is True
    assert scorecard_rows["nemap"]["candidate_native_island_count"] == 1
    assert scorecard_rows["nemap"]["candidate_submit_count"] == 1
    assert scorecard_rows["nemap"]["resource_requirement_count"] == 1
    assert scorecard_rows["nemap"]["island_resource_contract_count"] == 1
    assert (
        scorecard_rows["nemap"][
            "island_contract_submit_precondition_satisfied_count"
        ]
        == 1
    )
    assert scorecard_rows["nemap"]["capability_rule_count"] == 1
    assert scorecard_rows["nemap"]["cost_policy_accepted_count"] == 1
    assert scorecard_rows["nemap"]["dry_run_encoded_count"] == 1
    assert scorecard_rows["nemap"]["abstract_ready_count"] == 1
    assert scorecard_rows["nemap"]["abstract_ready_for_future_submit_count"] == 1
    assert scorecard_rows["nemap"]["abstract_packet_count"] == 2
    assert scorecard_rows["nemap"]["command_list_split_ready_count"] == 1
    assert (
        scorecard_rows["nemap"][
            "command_list_split_ready_for_future_submit_count"
        ]
        == 1
    )
    assert scorecard_rows["nemap"]["fallback_placement_count"] == 1
    assert scorecard_rows["nemap"]["fallback_placement_bridged_prerender_count"] == 1
    assert (
        scorecard_rows["nemap"]["ratios"][
            "native_supported_per_1000_capability_rules"
        ]
        == 1000
    )
    assert (
        scorecard_rows["nemap"]["ratios"]["dry_run_encoded_per_1000_items"]
        == 1000
    )
    assert scorecard_rows["nemap"]["blockers"][0]["kind"] == "needs_barrier"
    selection = aggregate["backend_candidate_selection"]
    assert selection["policy"] == "raw_metric_selection"
    assert selection["weighted"] is False
    assert selection["candidate_roles"] == ["blitter2d", "nemap"]
    assert selection["baseline_roles"] == ["soft", "trace"]
    assert selection["tie_break_order"] == ["nemap", "blitter2d"]
    assert selection["selected_scene_count"] == 1
    assert selection["blocked_scene_count"] == 0
    assert selection["no_candidate_scene_count"] == 0
    assert selection["selected_role_counts"]["nemap"] == 1
    assert selection["selected_role_counts"]["blitter2d"] == 0
    assert (
        selection["selected_role_metric_totals"]["nemap"][
            "abstract_ready_for_future_submit_count"
        ]
        == 1
    )
    assert selection["primary_reason_counts"]["ready_abstract_list"] == 1
    assert selection["selected_real_submit_count"] == 0
    assert selection["selected_preview_error_count"] == 0
    assert selection["selected_preview_overflow_count"] == 0
    assert selection["selected_metric_totals"]["dry_run_encoded_count"] == 1
    assert (
        selection["selected_metric_totals"][
            "fallback_placement_bridged_prerender_count"
        ]
        == 1
    )
    assert (
        selection["selected_metric_totals"][
            "abstract_ready_for_future_submit_count"
        ]
        == 1
    )
    assert selection["scene_rows"][0]["scene"] == "diagnostic-smoke"
    assert selection["scene_rows"][0]["status"] == "selected"
    assert selection["scene_rows"][0]["selected_role"] == "nemap"
    assert selection["scene_rows"][0]["has_ready_abstract_lists"] is True
    assert selection["scene_rows"][0]["excluded_roles"] == ["soft", "trace"]
    assert len(selection["scene_rows"][0]["candidate_roles"]) == 2
    assert aggregate["backend_preview_real_submit_scenes"] == []
    assert aggregate["max_event_count"] == 2
    assert aggregate["max_event_scene"] == "diagnostic-smoke"


def test_schedule_summary_is_stable() -> None:
    scene = {"name": "diagnostic-graph", "profile": "fgfx-2d"}
    normalized = fgfx_golden.normalize_diagnostics(sample_graph_diag())
    digest = fgfx_golden.diagnostics_sha256(normalized)
    summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)

    assert summary["schedule"]["pass_count"] == 2
    assert summary["schedule"]["dependency_count"] == 1
    assert summary["schedule"]["step_count"] == 2
    assert not summary["schedule"]["cycle_detected"]
    assert summary["chains"]["graph"]
    assert summary["chains"]["chain_count"] == 2
    assert summary["chain_readiness"]["graph"]
    assert summary["chain_readiness"]["item_count"] == 2
    assert summary["capability_rules"]["graph"]
    assert summary["capability_rules"]["rule_count"] == 2
    assert summary["cost_policy"]["graph"]
    assert summary["cost_policy"]["decision_count"] == 2
    assert summary["dry_run_encode"]["graph"]
    assert summary["dry_run_encode"]["item_count"] == 2
    assert summary["command_list_splits"]["graph"]
    assert summary["encode_adapter"]["graph"]
    assert summary["fallback_placement"]["graph"]
    assert summary["fallback_workspace_budget"]["graph"]
    assert summary["backend_previews"][0]["graph"]

    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    assert aggregate["scheduled_graph_scene_count"] == 1
    assert aggregate["schedule_dependency_total"] == 1
    assert aggregate["schedule_step_total"] == 2
    assert aggregate["schedule_scenes"] == ["diagnostic-graph"]
    assert aggregate["schedule_overflow_scenes"] == []
    assert aggregate["schedule_cycle_scenes"] == []
    assert aggregate["chain_scene_count"] == 1
    assert aggregate["chain_stat_totals"]["chain_count"] == 2
    assert aggregate["graph_chain_scenes"] == ["diagnostic-graph"]
    assert aggregate["island_scene_count"] == 1
    assert aggregate["graph_island_scenes"] == ["diagnostic-graph"]
    assert aggregate["readiness_scene_count"] == 1
    assert aggregate["graph_readiness_scenes"] == ["diagnostic-graph"]
    assert aggregate["graph_island_resource_contract_scenes"] == [
        "diagnostic-graph"
    ]
    assert aggregate["capability_rule_scene_count"] == 1
    assert aggregate["graph_capability_rule_scenes"] == ["diagnostic-graph"]
    assert aggregate["cost_policy_scene_count"] == 1
    assert aggregate["graph_cost_policy_scenes"] == ["diagnostic-graph"]
    assert aggregate["dry_run_encode_scene_count"] == 1
    assert aggregate["graph_dry_run_encode_scenes"] == ["diagnostic-graph"]
    assert aggregate["command_list_split_scene_count"] == 1
    assert aggregate["graph_command_list_split_scenes"] == ["diagnostic-graph"]
    assert aggregate["fallback_placement_scene_count"] == 1
    assert aggregate["graph_fallback_placement_scenes"] == ["diagnostic-graph"]
    assert aggregate["fallback_workspace_budget_scene_count"] == 1
    assert aggregate["graph_fallback_workspace_budget_scenes"] == [
        "diagnostic-graph"
    ]
    assert aggregate["graph_encode_adapter_scenes"] == ["diagnostic-graph"]
    assert aggregate["backend_preview_role_totals"]["trace"]["graph_count"] == 1


def test_island_summary_is_stable() -> None:
    scene = {"name": "diagnostic-bridged", "profile": "fgfx-2d"}
    diag = sample_diag()
    diag["scene"] = "diagnostic-bridged"
    diag["islands"] = sample_bridged_islands()
    normalized = fgfx_golden.normalize_diagnostics(diag)
    digest = fgfx_golden.diagnostics_sha256(normalized)
    summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)

    assert summary["islands"]["island_count"] == 1
    assert summary["islands"]["bridged_island_count"] == 1
    assert summary["islands"]["bridged_fallback_count"] == 1

    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    assert aggregate["island_scene_count"] == 1
    assert aggregate["island_stat_totals"]["island_count"] == 1
    assert aggregate["island_stat_totals"]["bridged_island_count"] == 1
    assert aggregate["bridged_island_scenes"] == ["diagnostic-bridged"]


def test_diagnostic_diff_reports_paths() -> None:
    clang = fgfx_golden.normalize_diagnostics(sample_graph_diag())
    rust = copy.deepcopy(clang)
    rust["plan"]["cost"]["cpu_cycles"] = 99
    rust["schedule"]["steps"][1]["dependency_count"] = 2
    rust["chains"]["items"][0]["kind"] = 1
    rust["islands"] = sample_bridged_islands(graph=True)
    clang["islands"] = sample_bridged_islands(graph=True)
    rust["islands"]["items"][0]["break_reason"] = 5
    rust["chain_readiness"]["items"][0]["break_detail"] = 8
    rust["backend_previews"][1]["candidate_for_hardware_island"] = True
    rust["backend_previews"][2]["chains"]["chain_count"] = 7
    rust["backend_previews"][3]["islands"]["items"][0]["native_chain_count"] = 3
    rust["backend_previews"][3]["chain_readiness"]["items"][0][
        "needs_upload_handle"
    ] = True
    rust["resource_requirements"]["items"][0]["kind"] = 2
    rust["backend_previews"][2]["resource_requirements"][
        "upload_handle_count"
    ] = 4
    clang["island_resource_contracts"] = sample_island_resource_contracts(
        graph=True, contract=True
    )
    rust["island_resource_contracts"] = sample_island_resource_contracts(
        graph=True, contract=True
    )
    rust["island_resource_contracts"]["contracts"][0]["blocker_mask"] = 2
    rust["backend_previews"][2]["island_resource_contracts"][
        "upload_handle_count"
    ] = 3
    rust["capability_rules"]["rules"][0]["primary_blocker"] = 2
    rust["backend_previews"][2]["capability_rules"][
        "op_unsupported_count"
    ] = 1
    rust["cost_policy"]["decisions"][0]["primary_reason"] = 5
    rust["backend_previews"][2]["cost_policy"]["accepted_count"] = 0
    rust["dry_run_encode"]["items"][0]["primary_blocker"] = 5
    rust["backend_previews"][2]["dry_run_encode"]["encoded_count"] = 0
    clang["abstract_command_lists"] = sample_abstract_command_lists(
        graph=True, native=True, ready=True, skipped=False, role_excluded=False,
        barrier=False
    )
    rust["abstract_command_lists"] = sample_abstract_command_lists(
        graph=True, native=True, ready=True, skipped=False, role_excluded=False,
        barrier=False
    )
    rust["abstract_command_lists"]["lists"][0]["status"] = 1
    rust["abstract_command_lists"]["packets"][1]["kind"] = 2
    rust["backend_previews"][2]["abstract_command_lists"]["ready_count"] = 0
    clang["command_list_splits"] = sample_command_list_splits(
        graph=True, native=True, ready=True, skipped=False
    )
    rust["command_list_splits"] = sample_command_list_splits(
        graph=True, native=True, ready=True, skipped=False
    )
    rust["command_list_splits"]["segments"][0]["status"] = 1
    rust["backend_previews"][2]["command_list_splits"]["ready_count"] = 0
    clang["encode_adapter"] = sample_encode_adapter(
        graph=True, native=True, ready=True, skipped=False
    )
    rust["encode_adapter"] = sample_encode_adapter(
        graph=True, native=True, ready=True, skipped=False
    )
    rust["encode_adapter"]["items"][0]["status"] = 1
    rust["backend_previews"][2]["encode_adapter"]["accepted_count"] = 0
    clang["fallback_placement"] = sample_fallback_placement(
        graph=True, placement=True, bridged=True
    )
    rust["fallback_placement"] = sample_fallback_placement(
        graph=True, placement=True, bridged=True
    )
    rust["fallback_placement"]["placements"][0]["kind"] = 5
    rust["backend_previews"][2]["fallback_placement"][
        "bridged_prerender_count"
    ] = 0
    clang["fallback_workspace_budget"] = sample_fallback_workspace_budget(
        graph=True, item=True, fit=True, bridged=True
    )
    rust["fallback_workspace_budget"] = sample_fallback_workspace_budget(
        graph=True, item=True, fit=True, bridged=True
    )
    rust["fallback_workspace_budget"]["items"][0]["status"] = 2
    rust["backend_previews"][2]["fallback_workspace_budget"]["fit_count"] = 0
    rust["selected_execution_manifest"]["execution_units"][0]["status"] = 1
    rust["selected_execution_manifest"]["workspace_budget_summary"][
        "fit_count"
    ] = 0
    rust["events"][1]["flags"] = 16
    rust["events"].append(copy.deepcopy(rust["events"][0]))

    diffs = fgfx_golden.diff_diagnostics(clang, rust)
    paths = [diff["path"] for diff in diffs]
    assert "$.events[1].flags" in paths
    assert "$.events[2]" in paths
    assert "$.chains.items[0].kind" in paths
    assert "$.islands.items[0].break_reason" in paths
    assert "$.chain_readiness.items[0].break_detail" in paths
    assert "$.backend_previews[1].candidate_for_hardware_island" in paths
    assert "$.backend_previews[2].chains.chain_count" in paths
    assert "$.backend_previews[3].islands.items[0].native_chain_count" in paths
    assert (
        "$.backend_previews[3].chain_readiness.items[0].needs_upload_handle"
        in paths
    )
    assert "$.resource_requirements.items[0].kind" in paths
    assert (
        "$.backend_previews[2].resource_requirements.upload_handle_count"
        in paths
    )
    assert "$.island_resource_contracts.contracts[0].blocker_mask" in paths
    assert (
        "$.backend_previews[2].island_resource_contracts.upload_handle_count"
        in paths
    )
    assert "$.capability_rules.rules[0].primary_blocker" in paths
    assert (
        "$.backend_previews[2].capability_rules.op_unsupported_count"
        in paths
    )
    assert "$.cost_policy.decisions[0].primary_reason" in paths
    assert "$.backend_previews[2].cost_policy.accepted_count" in paths
    assert "$.dry_run_encode.items[0].primary_blocker" in paths
    assert "$.backend_previews[2].dry_run_encode.encoded_count" in paths
    assert "$.abstract_command_lists.lists[0].status" in paths
    assert "$.abstract_command_lists.packets[1].kind" in paths
    assert (
        "$.backend_previews[2].abstract_command_lists.ready_count" in paths
    )
    assert "$.command_list_splits.segments[0].status" in paths
    assert (
        "$.backend_previews[2].command_list_splits.ready_count" in paths
    )
    assert "$.encode_adapter.items[0].status" in paths
    assert (
        "$.backend_previews[2].encode_adapter.accepted_count" in paths
    )
    assert "$.fallback_placement.placements[0].kind" in paths
    assert (
        "$.backend_previews[2].fallback_placement.bridged_prerender_count"
        in paths
    )
    assert "$.fallback_workspace_budget.items[0].status" in paths
    assert (
        "$.backend_previews[2].fallback_workspace_budget.fit_count" in paths
    )
    assert "$.selected_execution_manifest.execution_units[0].status" in paths
    assert (
        "$.selected_execution_manifest.workspace_budget_summary.fit_count"
        in paths
    )
    assert "$.plan.cost.cpu_cycles" in paths
    assert "$.schedule.steps[1].dependency_count" in paths
    event_flag_diff = next(
        diff for diff in diffs if diff["path"] == "$.events[1].flags"
    )
    assert event_flag_diff["mismatch"] == "value_mismatch"
    assert event_flag_diff["context"]["event_index"] == 1
    assert event_flag_diff["context"]["event_kind_name"] == "pass_begin"


def main() -> None:
    test_normalize_ignores_implementation_only()
    test_validate_diagnostics_schema()
    test_diagnostics_summary_is_stable()
    test_schedule_summary_is_stable()
    test_island_summary_is_stable()
    test_diagnostic_diff_reports_paths()


if __name__ == "__main__":
    main()
