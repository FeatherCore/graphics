#!/usr/bin/env python3
"""Update and verify FGFX committed golden images."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
VECTOR_DIR = ROOT / "tests" / "vectors"
GOLDEN_DIR = ROOT / "tests" / "golden"
MANIFEST = GOLDEN_DIR / "manifest.json"
DEFAULT_CHECK_DIR = ROOT / "build" / "golden-check"
MAX_DIAGNOSTIC_DIFFS = 64
DIAGNOSTIC_REQUIRED_TOP_LEVEL = {
    "version": int,
    "scene": str,
    "profile": str,
    "target": dict,
    "implementation": str,
    "plan": dict,
    "schedule": (dict, type(None)),
    "chains": dict,
    "islands": dict,
    "chain_readiness": dict,
    "resource_requirements": dict,
    "island_resource_contracts": dict,
    "capability_rules": dict,
    "cost_policy": dict,
    "dry_run_encode": dict,
    "abstract_command_lists": dict,
    "command_list_splits": dict,
    "encode_adapter": dict,
    "fallback_placement": dict,
    "fallback_workspace_budget": dict,
    "selected_execution_manifest": dict,
    "backend_previews": list,
    "events": list,
}
DIAGNOSTIC_REQUIRED_PLAN = {
    "pass_count": int,
    "backend_kind": int,
    "cost": dict,
    "stats": dict,
    "graph_stats": (dict, type(None)),
}
DIAGNOSTIC_REQUIRED_SCHEDULE = {
    "pass_count": int,
    "dependency_count": int,
    "step_count": int,
    "dependency_overflow": bool,
    "schedule_overflow": bool,
    "scratch_overflow": bool,
    "cycle_detected": bool,
    "dependencies": list,
    "steps": list,
}
DIAGNOSTIC_REQUIRED_SCHEDULE_DEPENDENCY = {
    "producer_pass_index": int,
    "consumer_pass_index": int,
    "access_index": int,
    "command_kind": int,
    "resource_id": int,
    "generation": int,
    "anonymous": bool,
}
DIAGNOSTIC_REQUIRED_SCHEDULE_STEP = {
    "pass_index": int,
    "dependency_count": int,
}
DIAGNOSTIC_REQUIRED_CHAINS = {
    "graph": bool,
    "chain_count": int,
    "native_hardware_count": int,
    "software_fallback_count": int,
    "software_op_count": int,
    "unsupported_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "estimated_submit_count": int,
    "estimated_context_restart_count": int,
    "chain_overflow": bool,
    "source_pass_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_CHAIN_ITEM = {
    "graph_pass_index": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "kind": int,
    "kind_name": str,
    "break_reason": int,
    "break_reason_name": str,
    "fallback": int,
    "fallback_name": str,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "estimated_submit_count": int,
    "estimated_context_restart_count": int,
    "cost": dict,
}
DIAGNOSTIC_REQUIRED_ISLANDS = {
    "graph": bool,
    "island_count": int,
    "native_island_count": int,
    "bridged_island_count": int,
    "bridged_fallback_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "barrier_count": int,
    "estimated_submit_count": int,
    "estimated_context_restart_count": int,
    "island_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "fallback_surface_overflow": bool,
    "synthetic_composite_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_ISLAND_ITEM = {
    "graph_pass_index": int,
    "first_chain": int,
    "chain_count": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "native_chain_count": int,
    "bridged_fallback_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "barrier_count": int,
    "estimated_submit_count": int,
    "estimated_context_restart_count": int,
    "break_reason": int,
    "break_reason_name": str,
    "cost": dict,
}
DIAGNOSTIC_REQUIRED_CHAIN_READINESS = {
    "graph": bool,
    "item_count": int,
    "submit_candidate_count": int,
    "fallback_bridgeable_count": int,
    "needs_gpu_read_resource_count": int,
    "needs_gpu_write_target_count": int,
    "needs_upload_handle_count": int,
    "needs_barrier_count": int,
    "readback_risk_count": int,
    "unsupported_break_count": int,
    "command_capacity_pressure_count": int,
    "readiness_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_CHAIN_READINESS_ITEM = {
    "chain_index": int,
    "graph_pass_index": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "kind": int,
    "kind_name": str,
    "break_reason": int,
    "break_reason_name": str,
    "break_detail": int,
    "break_detail_name": str,
    "needs_gpu_read_resource": bool,
    "needs_gpu_write_target": bool,
    "needs_upload_handle": bool,
    "needs_barrier": bool,
    "has_readback_risk": bool,
    "fallback_bridgeable": bool,
    "submit_candidate": bool,
    "cost_pressure": dict,
}
DIAGNOSTIC_REQUIRED_CHAIN_COST_PRESSURE = {
    "submit": int,
    "context_restart": int,
    "target_switch": int,
    "resource_bind": int,
    "state_change": int,
    "barrier_cache_ownership": int,
    "fallback_allocation": int,
    "fallback_composite": int,
    "command_capacity": int,
}
DIAGNOSTIC_REQUIRED_RESOURCE_REQUIREMENTS = {
    "graph": bool,
    "item_count": int,
    "gpu_read_resource_count": int,
    "gpu_write_target_count": int,
    "upload_handle_count": int,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "readback_risk_count": int,
    "anonymous_count": int,
    "requirement_overflow": bool,
    "readiness_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "fallback_surface_overflow": bool,
    "synthetic_composite_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_RESOURCE_REQUIREMENT_ITEM = {
    "chain_index": int,
    "island_index": int,
    "graph_pass_index": int,
    "pass_index": int,
    "op_index": int,
    "command_kind": int,
    "kind": int,
    "kind_name": str,
    "resource_id": int,
    "generation": int,
    "anonymous": bool,
    "desired_access": int,
    "completed_access": int,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
}
DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_CONTRACTS = {
    "graph": bool,
    "contract_count": int,
    "requirement_count": int,
    "gpu_read_resource_count": int,
    "gpu_write_target_count": int,
    "upload_handle_count": int,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "readback_risk_count": int,
    "anonymous_count": int,
    "bridge_satisfied_count": int,
    "submit_precondition_satisfied_count": int,
    "unassigned_requirement_count": int,
    "contract_overflow": bool,
    "requirement_overflow": bool,
    "source_requirement_overflow": bool,
    "island_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "fallback_bridge_overflow": bool,
    "contracts": list,
    "requirements": list,
}
DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_CONTRACT = {
    "island_index": int,
    "graph_pass_index": int,
    "first_chain": int,
    "chain_count": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "first_requirement": int,
    "requirement_count": int,
    "gpu_read_resource_count": int,
    "gpu_write_target_count": int,
    "upload_handle_count": int,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
    "readback_risk_count": int,
    "anonymous_count": int,
    "blocker_mask": int,
    "blockers": list,
    "bridge_satisfied": bool,
    "submit_precondition_satisfied": bool,
}
DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_REQUIREMENT = {
    "source_requirement_index": int,
    "island_index": int,
    "chain_index": int,
    "graph_pass_index": int,
    "pass_index": int,
    "op_index": int,
    "command_kind": int,
    "kind": int,
    "kind_name": str,
    "resource_id": int,
    "generation": int,
    "anonymous": bool,
    "desired_access": int,
    "completed_access": int,
    "barrier_count": int,
    "fallback_surface_count": int,
    "synthetic_composite_count": int,
}
DIAGNOSTIC_REQUIRED_CAPABILITY_RULES = {
    "graph": bool,
    "rule_count": int,
    "native_supported_count": int,
    "soft_supported_count": int,
    "state_command_count": int,
    "planned_native_count": int,
    "planned_software_count": int,
    "planned_unsupported_count": int,
    "no_blocker_count": int,
    "profile_disabled_count": int,
    "op_unsupported_count": int,
    "source_format_unsupported_count": int,
    "target_format_unsupported_count": int,
    "blend_mode_unsupported_count": int,
    "state_not_encodable_count": int,
    "resource_not_encodable_count": int,
    "three_d_state_unsupported_count": int,
    "material_unsupported_count": int,
    "vertex_layout_unsupported_count": int,
    "validation_failed_count": int,
    "texture_feedback_unsupported_count": int,
    "command_list_unavailable_count": int,
    "rule_overflow": bool,
    "source_pass_overflow": bool,
    "rules": list,
}
DIAGNOSTIC_REQUIRED_CAPABILITY_RULE_ITEM = {
    "graph_pass_index": int,
    "pass_index": int,
    "op_index": int,
    "command_kind": int,
    "planned_outcome": int,
    "planned_outcome_name": str,
    "native_supported": bool,
    "soft_supported": bool,
    "state_command": bool,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
}
DIAGNOSTIC_REQUIRED_COST_POLICY = {
    "graph": bool,
    "decision_count": int,
    "accepted_count": int,
    "blocked_count": int,
    "role_excluded_count": int,
    "not_native_count": int,
    "not_submit_candidate_count": int,
    "missing_upload_handle_count": int,
    "barrier_required_count": int,
    "readback_risk_count": int,
    "fallback_bridge_required_count": int,
    "cost_submit_count": int,
    "cost_context_restart_count": int,
    "cost_target_switch_count": int,
    "cost_resource_bind_count": int,
    "cost_state_change_count": int,
    "cost_barrier_cache_ownership_count": int,
    "cost_fallback_allocation_count": int,
    "cost_fallback_composite_count": int,
    "cost_command_capacity_count": int,
    "readiness_overflow_count": int,
    "resource_requirement_overflow_count": int,
    "chain_overflow_count": int,
    "source_plan_overflow_count": int,
    "decision_overflow": bool,
    "readiness_overflow": bool,
    "requirement_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "decisions": list,
}
DIAGNOSTIC_REQUIRED_COST_POLICY_DECISION = {
    "chain_index": int,
    "graph_pass_index": int,
    "original_submit_candidate": bool,
    "accepted": bool,
    "primary_reason": int,
    "primary_reason_name": str,
    "reason_mask": int,
    "needs_upload_handle": bool,
    "needs_barrier": bool,
    "has_readback_risk": bool,
    "fallback_bridgeable": bool,
    "resource_requirement_count": int,
    "cost_pressure": dict,
}
DIAGNOSTIC_REQUIRED_DRY_RUN_ENCODE = {
    "graph": bool,
    "item_count": int,
    "encoded_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "role_excluded_count": int,
    "not_native_count": int,
    "cost_policy_blocked_count": int,
    "missing_upload_handle_count": int,
    "barrier_required_count": int,
    "readback_risk_count": int,
    "fallback_bridge_required_count": int,
    "capability_blocker_count": int,
    "resource_requirement_blocker_count": int,
    "command_list_unavailable_count": int,
    "command_capacity_count": int,
    "state_not_encodable_count": int,
    "unsupported_op_count": int,
    "validation_failed_count": int,
    "source_overflow_count": int,
    "report_overflow_count": int,
    "estimated_command_count": int,
    "estimated_command_bytes": int,
    "item_overflow": bool,
    "readiness_overflow": bool,
    "requirement_overflow": bool,
    "capability_rule_overflow": bool,
    "cost_policy_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_DRY_RUN_ENCODE_ITEM = {
    "chain_index": int,
    "graph_pass_index": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "status": int,
    "status_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "cost_policy_accepted": bool,
    "cost_policy_reason_mask": int,
    "capability_blocker_mask": int,
    "resource_requirement_count": int,
    "estimated_command_count": int,
    "estimated_command_bytes": int,
    "cost_pressure": dict,
}
DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_LISTS = {
    "graph": bool,
    "list_count": int,
    "packet_count": int,
    "ready_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "ready_for_future_submit_count": int,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
    "role_excluded_count": int,
    "dry_run_not_encoded_count": int,
    "missing_upload_handle_count": int,
    "barrier_required_count": int,
    "readback_risk_count": int,
    "fallback_bridge_required_count": int,
    "capability_blocker_count": int,
    "resource_contract_blocker_count": int,
    "command_list_unavailable_count": int,
    "command_capacity_count": int,
    "source_overflow_count": int,
    "list_capacity_overflow_count": int,
    "packet_capacity_overflow_count": int,
    "list_overflow": bool,
    "packet_overflow": bool,
    "contract_overflow": bool,
    "dry_run_overflow": bool,
    "chain_overflow": bool,
    "source_plan_overflow": bool,
    "lists": list,
    "packets": list,
}
DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_LIST = {
    "island_index": int,
    "graph_pass_index": int,
    "first_chain": int,
    "chain_count": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "first_packet": int,
    "packet_count": int,
    "status": int,
    "status_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "blockers": list,
    "ready_for_future_submit": bool,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
}
DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_PACKET = {
    "list_index": int,
    "island_index": int,
    "chain_index": int,
    "graph_pass_index": int,
    "pass_index": int,
    "op_index": int,
    "command_kind": int,
    "source_requirement_index": int,
    "kind": int,
    "kind_name": str,
    "resource_id": int,
    "generation": int,
    "anonymous": bool,
    "desired_access": int,
    "completed_access": int,
}
DIAGNOSTIC_REQUIRED_COMMAND_LIST_SPLITS = {
    "graph": bool,
    "segment_count": int,
    "ready_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "ready_for_future_submit_count": int,
    "split_count": int,
    "continuation_count": int,
    "rebind_target_count": int,
    "rebind_resources_count": int,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
    "source_blocked_count": int,
    "source_skipped_count": int,
    "packet_capacity_split_count": int,
    "command_capacity_split_count": int,
    "barrier_capacity_split_count": int,
    "bind_capacity_split_count": int,
    "fallback_bridge_capacity_split_count": int,
    "byte_capacity_split_count": int,
    "invalid_policy_count": int,
    "source_overflow_count": int,
    "segment_capacity_overflow_count": int,
    "segment_overflow": bool,
    "source_list_overflow": bool,
    "source_packet_overflow": bool,
    "source_contract_overflow": bool,
    "source_dry_run_overflow": bool,
    "source_chain_overflow": bool,
    "source_plan_overflow": bool,
    "segments": list,
}
DIAGNOSTIC_REQUIRED_COMMAND_LIST_SPLIT_SEGMENT = {
    "source_list_index": int,
    "island_index": int,
    "graph_pass_index": int,
    "first_chain": int,
    "chain_count": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "first_packet": int,
    "packet_count": int,
    "status": int,
    "status_name": str,
    "split_reason": int,
    "split_reason_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "blockers": list,
    "ready_for_future_submit": bool,
    "continuation_index": int,
    "rebind_target_needed": bool,
    "rebind_resources_needed": bool,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
}
DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER = {
    "graph": bool,
    "item_count": int,
    "accepted_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "ready_for_future_submit_count": int,
    "continuation_count": int,
    "rebind_target_count": int,
    "rebind_resources_count": int,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
    "source_blocked_count": int,
    "source_skipped_count": int,
    "missing_callback_count": int,
    "adapter_rejected_count": int,
    "unsupported_packet_count": int,
    "command_list_unavailable_count": int,
    "source_overflow_count": int,
    "report_capacity_overflow_count": int,
    "report_overflow": bool,
    "source_list_overflow": bool,
    "source_packet_overflow": bool,
    "source_contract_overflow": bool,
    "source_dry_run_overflow": bool,
    "source_chain_overflow": bool,
    "source_plan_overflow": bool,
    "source_split_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER_ITEM = {
    "source_list_index": int,
    "segment_index": int,
    "island_index": int,
    "graph_pass_index": int,
    "first_chain": int,
    "chain_count": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "first_packet": int,
    "packet_count": int,
    "status": int,
    "status_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "blockers": list,
    "ready_for_future_submit": bool,
    "continuation_index": int,
    "rebind_target_needed": bool,
    "rebind_resources_needed": bool,
    "bind_target_count": int,
    "bind_resource_count": int,
    "barrier_count": int,
    "command_count": int,
    "fallback_surface_count": int,
    "fallback_composite_count": int,
    "readback_blocker_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
}
DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT = {
    "graph": bool,
    "placement_count": int,
    "non_fallback_chain_count": int,
    "ordered_direct_count": int,
    "independent_prerender_count": int,
    "bridged_prerender_count": int,
    "cache_reuse_candidate_count": int,
    "blocked_count": int,
    "bridgeable_count": int,
    "pre_renderable_count": int,
    "cacheable_count": int,
    "preserves_island_count": int,
    "estimated_temporary_bytes": int,
    "synthetic_composite_count": int,
    "role_excluded_count": int,
    "not_software_fallback_count": int,
    "ordered_dependency_count": int,
    "readback_required_count": int,
    "missing_fallback_surface_count": int,
    "missing_synthetic_composite_count": int,
    "bridge_target_mismatch_count": int,
    "workspace_capacity_count": int,
    "barrier_required_count": int,
    "resource_contract_blocker_count": int,
    "abstract_list_not_ready_count": int,
    "source_plan_overflow_count": int,
    "placement_capacity_overflow_count": int,
    "placement_overflow": bool,
    "source_plan_overflow": bool,
    "chain_overflow": bool,
    "island_overflow": bool,
    "requirement_overflow": bool,
    "contract_overflow": bool,
    "abstract_list_overflow": bool,
    "placements": list,
}
DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT_ITEM = {
    "chain_index": int,
    "island_index": int,
    "graph_pass_index": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "fallback": int,
    "fallback_name": str,
    "fallback_surface_index": int,
    "synthetic_composite_index": int,
    "cache_hint": int,
    "cache_hint_name": str,
    "cache_key_stable": bool,
    "bridgeable": bool,
    "pre_renderable": bool,
    "cacheable": bool,
    "preserves_island": bool,
    "estimated_temporary_bytes": int,
    "synthetic_composite_count": int,
    "kind": int,
    "kind_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "blockers": list,
}
DIAGNOSTIC_REQUIRED_FALLBACK_WORKSPACE_BUDGET = {
    "graph": bool,
    "item_count": int,
    "fit_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "over_budget_count": int,
    "bridgeable_count": int,
    "pre_renderable_count": int,
    "cacheable_count": int,
    "preserves_island_count": int,
    "estimated_temporary_bytes": int,
    "synthetic_composite_count": int,
    "ordered_direct_count": int,
    "not_workspace_candidate_count": int,
    "placement_blocked_count": int,
    "temporary_bytes_over_budget_count": int,
    "synthetic_composite_over_budget_count": int,
    "source_placement_overflow_count": int,
    "source_plan_overflow_count": int,
    "chain_overflow_count": int,
    "island_overflow_count": int,
    "requirement_overflow_count": int,
    "contract_overflow_count": int,
    "abstract_list_overflow_count": int,
    "report_capacity_overflow_count": int,
    "report_overflow": bool,
    "source_placement_overflow": bool,
    "source_plan_overflow": bool,
    "chain_overflow": bool,
    "island_overflow": bool,
    "requirement_overflow": bool,
    "contract_overflow": bool,
    "abstract_list_overflow": bool,
    "items": list,
}
DIAGNOSTIC_REQUIRED_FALLBACK_WORKSPACE_BUDGET_ITEM = {
    "source_placement_index": int,
    "chain_index": int,
    "island_index": int,
    "graph_pass_index": int,
    "first_pass": int,
    "pass_count": int,
    "first_op": int,
    "op_count": int,
    "fallback": int,
    "fallback_name": str,
    "placement_kind": int,
    "placement_kind_name": str,
    "placement_primary_blocker": int,
    "placement_primary_blocker_name": str,
    "placement_blocker_mask": int,
    "fallback_surface_index": int,
    "synthetic_composite_index": int,
    "cache_hint": int,
    "cache_hint_name": str,
    "cache_key_stable": bool,
    "bridgeable": bool,
    "pre_renderable": bool,
    "cacheable": bool,
    "preserves_island": bool,
    "estimated_temporary_bytes": int,
    "synthetic_composite_count": int,
    "status": int,
    "status_name": str,
    "primary_blocker": int,
    "primary_blocker_name": str,
    "blocker_mask": int,
    "blockers": list,
}
DIAGNOSTIC_REQUIRED_BACKEND_PREVIEW = {
    "role": str,
    "name": str,
    "role_class": str,
    "draws_pixels": bool,
    "encodes_commands": bool,
    "records_diagnostics": bool,
    "candidate_for_hardware_island": bool,
    "graph": bool,
    "ok": bool,
    "status": int,
    "status_name": str,
    "real_submit": bool,
    "backend_kind": int,
    "backend_kind_name": str,
    "plan": dict,
    "chains": dict,
    "islands": dict,
    "chain_readiness": dict,
    "resource_requirements": dict,
    "island_resource_contracts": dict,
    "capability_rules": dict,
    "cost_policy": dict,
    "dry_run_encode": dict,
    "abstract_command_lists": dict,
    "command_list_splits": dict,
    "encode_adapter": dict,
    "fallback_placement": dict,
    "fallback_workspace_budget": dict,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_MANIFEST = {
    "version": int,
    "policy": str,
    "weighted": bool,
    "candidate_role_names": list,
    "baseline_role_names": list,
    "tie_break_order": list,
    "status": str,
    "selected_role": (str, type(None)),
    "selected_preview_index": int,
    "primary_reason": str,
    "has_ready_abstract_lists": bool,
    "selected_real_submit": bool,
    "selected_preview_error": bool,
    "selected_preview_overflow": bool,
    "selected_metrics": (dict, type(None)),
    "candidate_roles": list,
    "excluded_roles": list,
    "resource_summary": dict,
    "fallback_summary": dict,
    "workspace_budget_summary": dict,
    "execution_unit_count": int,
    "accepted_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "ready_for_future_submit_count": int,
    "estimated_packet_count": int,
    "estimated_packet_bytes": int,
    "execution_units": list,
    "fallback_placement_count": int,
    "fallback_placements": list,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_CANDIDATE = {
    "role": str,
    "preview_index": int,
    "role_class": str,
    "inclusion_class": str,
    "selectable": bool,
    "reason": str,
    "metrics": dict,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_EXCLUDED_ROLE = {
    "role": str,
    "preview_index": int,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_WORKSPACE_BUDGET_SUMMARY = {
    "item_count": int,
    "fit_count": int,
    "blocked_count": int,
    "skipped_count": int,
    "over_budget_count": int,
    "bridgeable_count": int,
    "pre_renderable_count": int,
    "cacheable_count": int,
    "preserves_island_count": int,
    "estimated_temporary_bytes": int,
    "synthetic_composite_count": int,
    "placement_blocked_count": int,
    "temporary_bytes_over_budget_count": int,
    "synthetic_composite_over_budget_count": int,
    "source_placement_overflow_count": int,
    "source_plan_overflow_count": int,
    "chain_overflow_count": int,
    "island_overflow_count": int,
    "requirement_overflow_count": int,
    "contract_overflow_count": int,
    "abstract_list_overflow_count": int,
    "report_capacity_overflow_count": int,
    "report_overflow": bool,
    "source_placement_overflow": bool,
    "source_plan_overflow": bool,
    "chain_overflow": bool,
    "island_overflow": bool,
    "requirement_overflow": bool,
    "contract_overflow": bool,
    "abstract_list_overflow": bool,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_UNIT = {
    "unit_index": int,
    "source_preview_index": int,
    "source_role": str,
    **DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER_ITEM,
}
DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_FALLBACK_PLACEMENT = {
    "placement_index": int,
    "source_preview_index": int,
    "source_role": str,
    **DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT_ITEM,
}
DIAGNOSTIC_BACKEND_PREVIEW_ROLE_SEMANTICS = {
    "soft": {
        "role_class": "software_oracle",
        "draws_pixels": True,
        "encodes_commands": False,
        "records_diagnostics": False,
        "candidate_for_hardware_island": False,
    },
    "trace": {
        "role_class": "diagnostics_recorder",
        "draws_pixels": False,
        "encodes_commands": False,
        "records_diagnostics": True,
        "candidate_for_hardware_island": False,
    },
    "blitter2d": {
        "role_class": "command_encoder_scaffold",
        "draws_pixels": False,
        "encodes_commands": True,
        "records_diagnostics": False,
        "candidate_for_hardware_island": True,
    },
    "nemap": {
        "role_class": "command_encoder_scaffold",
        "draws_pixels": False,
        "encodes_commands": True,
        "records_diagnostics": False,
        "candidate_for_hardware_island": True,
    },
}
DIAGNOSTIC_REQUIRED_EVENT = {
    "kind": int,
    "kind_name": str,
    "pass_index": int,
    "op_index": int,
    "count": int,
    "command_kind": int,
    "bounds": dict,
    "pass_kind": int,
    "pass_kind_name": str,
    "outcome": int,
    "outcome_name": str,
    "fallback": int,
    "fallback_name": str,
    "barrier": int,
    "barrier_name": str,
    "backend_kind": int,
    "backend_kind_name": str,
    "cost": dict,
    "flags": int,
    "flags_decoded": dict,
}


def scene_file_name(name: str) -> str:
    keep = []
    for ch in f"{name}.ppm":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def scene_diag_name(name: str) -> str:
    keep = []
    for ch in f"{name}.diag.json":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_scenes() -> list[dict]:
    scenes: list[dict] = []
    for path in sorted(VECTOR_DIR.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            vector = json.load(f)
        target = vector["target"]
        scenes.append(
            {
                "name": vector.get("name", path.stem),
                "profile": vector.get("profile", "unknown"),
                "width": int(target["width"]),
                "height": int(target["height"]),
                "ppm": scene_file_name(vector.get("name", path.stem)),
            }
        )
    return scenes


def load_manifest() -> dict:
    if not MANIFEST.exists():
        raise SystemExit(f"missing golden manifest: {MANIFEST}")
    with MANIFEST.open("r", encoding="utf-8") as f:
        return json.load(f)


def run_dump(dump_tool: Path, scene: str, ppm_path: Path, raw_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--dump",
        str(ppm_path),
        "--raw-rgba",
        str(raw_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def run_diag(dump_tool: Path, scene: str, diag_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--diag-json",
        str(diag_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def compare_bytes(label: str, a: Path, b: Path) -> None:
    if a.read_bytes() != b.read_bytes():
        raise SystemExit(f"{label} mismatch: {a} != {b}")


def update_golden(c_dump: Path, rust_dump: Path) -> None:
    scenes = load_scenes()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    manifest_scenes = []

    with tempfile.TemporaryDirectory(prefix="fgfx-golden-") as temp:
        tempdir = Path(temp)
        for scene in scenes:
            name = scene["name"]
            c_ppm = tempdir / "clang" / scene["ppm"]
            c_raw = tempdir / "clang" / f"{name}.rgba"
            r_ppm = tempdir / "rust" / scene["ppm"]
            r_raw = tempdir / "rust" / f"{name}.rgba"

            run_dump(c_dump, name, c_ppm, c_raw)
            run_dump(rust_dump, name, r_ppm, r_raw)
            compare_bytes(f"{name} PPM", c_ppm, r_ppm)
            compare_bytes(f"{name} RGBA8888", c_raw, r_raw)

            golden_ppm = GOLDEN_DIR / scene["ppm"]
            shutil.copyfile(c_ppm, golden_ppm)
            manifest_scenes.append(
                {
                    "name": name,
                    "profile": scene["profile"],
                    "width": scene["width"],
                    "height": scene["height"],
                    "ppm": scene["ppm"],
                    "ppm_sha256": sha256_file(golden_ppm),
                    "rgba8888_sha256": sha256_file(c_raw),
                }
            )

    manifest = {
        "version": 1,
        "format": "FGFX golden PPM/P6 plus raw RGBA8888 SHA256",
        "strict": True,
        "scenes": manifest_scenes,
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Updated {MANIFEST}")


def check_golden(dump_tool: Path, out_dir: Path) -> dict:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    vector_names = [scene["name"] for scene in load_scenes()]
    manifest_names = [scene["name"] for scene in scenes]

    if vector_names != manifest_names:
        raise SystemExit(
            "golden manifest scene list does not match tests/vectors; "
            "run tools/fgfx_golden.py update after intentional vector changes"
        )

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    actual_scenes = []
    for scene in scenes:
        name = scene["name"]
        ppm = out_dir / scene["ppm"]
        raw = out_dir / f"{name}.rgba"
        golden_ppm = GOLDEN_DIR / scene["ppm"]

        if not golden_ppm.exists():
            raise SystemExit(f"missing golden PPM: {golden_ppm}")

        run_dump(dump_tool, name, ppm, raw)
        if sha256_file(golden_ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"committed golden PPM hash mismatch: {golden_ppm}")
        if sha256_file(ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"{name} PPM does not match committed golden")
        if sha256_file(raw) != scene["rgba8888_sha256"]:
            raise SystemExit(f"{name} RGBA8888 does not match committed golden")

        actual_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "width": scene["width"],
                "height": scene["height"],
                "ppm": scene["ppm"],
                "ppm_sha256": sha256_file(ppm),
                "rgba8888_sha256": sha256_file(raw),
            }
        )

    actual_manifest = {
        "version": manifest.get("version", 1),
        "format": manifest.get("format"),
        "strict": True,
        "scenes": actual_scenes,
    }
    (out_dir / "manifest.actual.json").write_text(
        json.dumps(actual_manifest, indent=2) + "\n", encoding="utf-8"
    )

    if actual_manifest.get("scenes") != scenes:
        raise SystemExit("actual generated manifest does not match committed golden manifest")

    print(f"Golden check passed for {len(scenes)} scenes")
    print(f"Rendered check artifacts: {out_dir}")
    print(f"Actual manifest: {out_dir / 'manifest.actual.json'}")
    return actual_manifest


def write_compare_manifest(out_dir: Path, clang_actual: dict,
                           rust_actual: dict) -> None:
    manifest = load_manifest()
    committed_scenes = manifest.get("scenes", [])
    clang_scenes = clang_actual.get("scenes", [])
    rust_scenes = rust_actual.get("scenes", [])

    if clang_scenes != rust_scenes:
        raise SystemExit("Clang/C and Rust actual manifests do not match")

    if clang_scenes != committed_scenes:
        raise SystemExit("actual manifests do not match committed golden manifest")

    compare_scenes = []
    for committed, clang_scene, rust_scene in zip(
            committed_scenes, clang_scenes, rust_scenes):
        ppm_match = (
            committed["ppm_sha256"] ==
            clang_scene["ppm_sha256"] ==
            rust_scene["ppm_sha256"]
        )
        rgba_match = (
            committed["rgba8888_sha256"] ==
            clang_scene["rgba8888_sha256"] ==
            rust_scene["rgba8888_sha256"]
        )
        compare_scenes.append(
            {
                "name": committed["name"],
                "profile": committed["profile"],
                "width": committed["width"],
                "height": committed["height"],
                "ppm": committed["ppm"],
                "committed_ppm_sha256": committed["ppm_sha256"],
                "clang_ppm_sha256": clang_scene["ppm_sha256"],
                "rust_ppm_sha256": rust_scene["ppm_sha256"],
                "committed_rgba8888_sha256": committed["rgba8888_sha256"],
                "clang_rgba8888_sha256": clang_scene["rgba8888_sha256"],
                "rust_rgba8888_sha256": rust_scene["rgba8888_sha256"],
                "ppm_match": ppm_match,
                "rgba8888_match": rgba_match,
            }
        )

    compare = {
        "version": manifest.get("version", 1),
        "format": "FGFX golden C/Rust artifact comparison",
        "strict": True,
        "committed_manifest_sha256": sha256_file(MANIFEST),
        "scene_count": len(compare_scenes),
        "clang_matches_rust": clang_scenes == rust_scenes,
        "actual_matches_committed": clang_scenes == committed_scenes,
        "scenes": compare_scenes,
    }

    out_dir.mkdir(parents=True, exist_ok=True)
    compare_path = out_dir / "manifest.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Golden check-all passed for {len(compare_scenes)} scenes")
    print(f"Compare manifest: {compare_path}")


def normalize_diagnostics(diag: dict) -> dict:
    normalized = json.loads(json.dumps(diag, sort_keys=True))
    normalized.pop("implementation", None)
    return normalized


def diagnostics_sha256(diag: dict) -> str:
    return hashlib.sha256(
        json.dumps(diag, sort_keys=True).encode("utf-8")
    ).hexdigest()


def _diagnostic_type_name(expected_type) -> str:
    if isinstance(expected_type, tuple):
        return " or ".join(typ.__name__ for typ in expected_type)
    return expected_type.__name__


def _diagnostic_type_matches(value, expected_type) -> bool:
    return isinstance(value, expected_type)


def _validate_chain_readiness(readiness: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_READINESS.items():
        if key not in readiness:
            raise ValueError(f"{label}: missing diagnostics chain_readiness field {key}")
        if not _diagnostic_type_matches(readiness[key], expected_type):
            actual_type = type(readiness[key]).__name__
            raise ValueError(
                f"{label}: diagnostics chain_readiness field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if readiness["item_count"] != len(readiness["items"]):
        raise ValueError(
            f"{label}: diagnostics chain_readiness item_count must match items length"
        )
    for index, item in enumerate(readiness["items"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics chain_readiness item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_READINESS_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics chain_readiness item "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics chain_readiness item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        pressure = item["cost_pressure"]
        if not isinstance(pressure, dict):
            actual_type = type(pressure).__name__
            raise ValueError(
                f"{label}: diagnostics chain_readiness item {index} "
                f"cost_pressure must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_COST_PRESSURE.items():
            if key not in pressure:
                raise ValueError(
                    f"{label}: missing diagnostics chain_readiness item "
                    f"{index} cost_pressure field {key}"
                )
            if not _diagnostic_type_matches(pressure[key], expected_type):
                actual_type = type(pressure[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics chain_readiness item {index} "
                    f"cost_pressure field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_resource_requirements(requirements: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_RESOURCE_REQUIREMENTS.items():
        if key not in requirements:
            raise ValueError(
                f"{label}: missing diagnostics resource_requirements field {key}"
            )
        if not _diagnostic_type_matches(requirements[key], expected_type):
            actual_type = type(requirements[key]).__name__
            raise ValueError(
                f"{label}: diagnostics resource_requirements field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if requirements["item_count"] != len(requirements["items"]):
        raise ValueError(
            f"{label}: diagnostics resource_requirements item_count must match "
            "items length"
        )
    for index, item in enumerate(requirements["items"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics resource_requirements item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_RESOURCE_REQUIREMENT_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics resource_requirements item "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics resource_requirements item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_island_resource_contracts(contracts: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_CONTRACTS.items():
        if key not in contracts:
            raise ValueError(
                f"{label}: missing diagnostics island_resource_contracts field {key}"
            )
        if not _diagnostic_type_matches(contracts[key], expected_type):
            actual_type = type(contracts[key]).__name__
            raise ValueError(
                f"{label}: diagnostics island_resource_contracts field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if contracts["contract_count"] != len(contracts["contracts"]):
        raise ValueError(
            f"{label}: diagnostics island_resource_contracts contract_count "
            "must match contracts length"
        )
    if contracts["requirement_count"] != len(contracts["requirements"]):
        raise ValueError(
            f"{label}: diagnostics island_resource_contracts requirement_count "
            "must match requirements length"
        )
    for index, item in enumerate(contracts["contracts"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics island_resource_contracts contract "
                f"{index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_CONTRACT.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics island_resource_contracts "
                    f"contract {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics island_resource_contracts contract "
                    f"{index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        for blocker_index, blocker in enumerate(item["blockers"]):
            if not isinstance(blocker, str):
                actual_type = type(blocker).__name__
                raise ValueError(
                    f"{label}: diagnostics island_resource_contracts contract "
                    f"{index} blocker {blocker_index} must be str, got {actual_type}"
                )
    for index, item in enumerate(contracts["requirements"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics island_resource_contracts requirement "
                f"{index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ISLAND_RESOURCE_REQUIREMENT.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics island_resource_contracts "
                    f"requirement {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics island_resource_contracts requirement "
                    f"{index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_capability_rules(rules: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_CAPABILITY_RULES.items():
        if key not in rules:
            raise ValueError(
                f"{label}: missing diagnostics capability_rules field {key}"
            )
        if not _diagnostic_type_matches(rules[key], expected_type):
            actual_type = type(rules[key]).__name__
            raise ValueError(
                f"{label}: diagnostics capability_rules field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if rules["rule_count"] != len(rules["rules"]):
        raise ValueError(
            f"{label}: diagnostics capability_rules rule_count must match "
            "rules length"
        )
    for index, item in enumerate(rules["rules"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics capability_rules item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CAPABILITY_RULE_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics capability_rules item "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics capability_rules item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_cost_policy(policy: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_COST_POLICY.items():
        if key not in policy:
            raise ValueError(f"{label}: missing diagnostics cost_policy field {key}")
        if not _diagnostic_type_matches(policy[key], expected_type):
            actual_type = type(policy[key]).__name__
            raise ValueError(
                f"{label}: diagnostics cost_policy field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if policy["decision_count"] != len(policy["decisions"]):
        raise ValueError(
            f"{label}: diagnostics cost_policy decision_count must match "
            "decisions length"
        )
    for index, item in enumerate(policy["decisions"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics cost_policy decision {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_COST_POLICY_DECISION.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics cost_policy decision "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics cost_policy decision {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        pressure = item["cost_pressure"]
        if not isinstance(pressure, dict):
            actual_type = type(pressure).__name__
            raise ValueError(
                f"{label}: diagnostics cost_policy decision {index} "
                f"cost_pressure must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_COST_PRESSURE.items():
            if key not in pressure:
                raise ValueError(
                    f"{label}: missing diagnostics cost_policy decision "
                    f"{index} cost_pressure field {key}"
                )
            if not _diagnostic_type_matches(pressure[key], expected_type):
                actual_type = type(pressure[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics cost_policy decision {index} "
                    f"cost_pressure field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_dry_run_encode(dry_run: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_DRY_RUN_ENCODE.items():
        if key not in dry_run:
            raise ValueError(f"{label}: missing diagnostics dry_run_encode field {key}")
        if not _diagnostic_type_matches(dry_run[key], expected_type):
            actual_type = type(dry_run[key]).__name__
            raise ValueError(
                f"{label}: diagnostics dry_run_encode field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if dry_run["item_count"] != len(dry_run["items"]):
        raise ValueError(
            f"{label}: diagnostics dry_run_encode item_count must match "
            "items length"
        )
    for index, item in enumerate(dry_run["items"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics dry_run_encode item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_DRY_RUN_ENCODE_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics dry_run_encode item "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics dry_run_encode item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        pressure = item["cost_pressure"]
        if not isinstance(pressure, dict):
            actual_type = type(pressure).__name__
            raise ValueError(
                f"{label}: diagnostics dry_run_encode item {index} "
                f"cost_pressure must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_COST_PRESSURE.items():
            if key not in pressure:
                raise ValueError(
                    f"{label}: missing diagnostics dry_run_encode item "
                    f"{index} cost_pressure field {key}"
                )
            if not _diagnostic_type_matches(pressure[key], expected_type):
                actual_type = type(pressure[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics dry_run_encode item {index} "
                    f"cost_pressure field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_abstract_command_lists(abstract_lists: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_LISTS.items():
        if key not in abstract_lists:
            raise ValueError(
                f"{label}: missing diagnostics abstract_command_lists field {key}"
            )
        if not _diagnostic_type_matches(abstract_lists[key], expected_type):
            actual_type = type(abstract_lists[key]).__name__
            raise ValueError(
                f"{label}: diagnostics abstract_command_lists field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if abstract_lists["list_count"] != len(abstract_lists["lists"]):
        raise ValueError(
            f"{label}: diagnostics abstract_command_lists list_count must "
            "match lists length"
        )
    if abstract_lists["packet_count"] != len(abstract_lists["packets"]):
        raise ValueError(
            f"{label}: diagnostics abstract_command_lists packet_count must "
            "match packets length"
        )
    for index, item in enumerate(abstract_lists["lists"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics abstract_command_lists list {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_LIST.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics abstract_command_lists "
                    f"list {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics abstract_command_lists list {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
    for index, item in enumerate(abstract_lists["packets"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics abstract_command_lists packet {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ABSTRACT_COMMAND_PACKET.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics abstract_command_lists "
                    f"packet {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics abstract_command_lists packet "
                    f"{index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_command_list_splits(splits: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_COMMAND_LIST_SPLITS.items():
        if key not in splits:
            raise ValueError(
                f"{label}: missing diagnostics command_list_splits field {key}"
            )
        if not _diagnostic_type_matches(splits[key], expected_type):
            actual_type = type(splits[key]).__name__
            raise ValueError(
                f"{label}: diagnostics command_list_splits field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if splits["segment_count"] != len(splits["segments"]):
        raise ValueError(
            f"{label}: diagnostics command_list_splits segment_count must "
            "match segments length"
        )
    for index, item in enumerate(splits["segments"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics command_list_splits segment {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_COMMAND_LIST_SPLIT_SEGMENT.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics command_list_splits "
                    f"segment {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics command_list_splits segment "
                    f"{index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_encode_adapter(adapter: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER.items():
        if key not in adapter:
            raise ValueError(
                f"{label}: missing diagnostics encode_adapter field {key}"
            )
        if not _diagnostic_type_matches(adapter[key], expected_type):
            actual_type = type(adapter[key]).__name__
            raise ValueError(
                f"{label}: diagnostics encode_adapter field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if adapter["item_count"] != len(adapter["items"]):
        raise ValueError(
            f"{label}: diagnostics encode_adapter item_count must "
            "match items length"
        )
    for index, item in enumerate(adapter["items"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics encode_adapter item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics encode_adapter item "
                    f"{index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics encode_adapter item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_fallback_placement(placement: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT.items():
        if key not in placement:
            raise ValueError(
                f"{label}: missing diagnostics fallback_placement field {key}"
            )
        if not _diagnostic_type_matches(placement[key], expected_type):
            actual_type = type(placement[key]).__name__
            raise ValueError(
                f"{label}: diagnostics fallback_placement field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if placement["placement_count"] != len(placement["placements"]):
        raise ValueError(
            f"{label}: diagnostics fallback_placement placement_count must "
            "match placements length"
        )
    for index, item in enumerate(placement["placements"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics fallback_placement item {index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT_ITEM.items():
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics fallback_placement "
                    f"item {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics fallback_placement item {index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_fallback_workspace_budget(budget: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_FALLBACK_WORKSPACE_BUDGET.items():
        if key not in budget:
            raise ValueError(
                f"{label}: missing diagnostics fallback_workspace_budget "
                f"field {key}"
            )
        if not _diagnostic_type_matches(budget[key], expected_type):
            actual_type = type(budget[key]).__name__
            raise ValueError(
                f"{label}: diagnostics fallback_workspace_budget field {key} "
                f"must be {_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if budget["item_count"] != len(budget["items"]):
        raise ValueError(
            f"{label}: diagnostics fallback_workspace_budget item_count "
            "must match items length"
        )
    for index, item in enumerate(budget["items"]):
        if not isinstance(item, dict):
            actual_type = type(item).__name__
            raise ValueError(
                f"{label}: diagnostics fallback_workspace_budget item "
                f"{index} must be dict, got {actual_type}"
            )
        for key, expected_type in (
            DIAGNOSTIC_REQUIRED_FALLBACK_WORKSPACE_BUDGET_ITEM.items()
        ):
            if key not in item:
                raise ValueError(
                    f"{label}: missing diagnostics fallback_workspace_budget "
                    f"item {index} field {key}"
                )
            if not _diagnostic_type_matches(item[key], expected_type):
                actual_type = type(item[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics fallback_workspace_budget item "
                    f"{index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def _validate_selected_execution_manifest(manifest: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_MANIFEST.items():
        if key not in manifest:
            raise ValueError(
                f"{label}: missing diagnostics selected_execution_manifest "
                f"field {key}"
            )
        if not _diagnostic_type_matches(manifest[key], expected_type):
            actual_type = type(manifest[key]).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest field "
                f"{key} must be {_diagnostic_type_name(expected_type)}, "
                f"got {actual_type}"
            )
    if manifest["version"] != 1:
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest version must be 1"
        )
    if manifest["policy"] != "raw_metric_selection":
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest policy must be "
            "raw_metric_selection"
        )
    if manifest["weighted"]:
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest weighted must "
            "be false"
        )
    if manifest["candidate_role_names"] != list(BACKEND_SELECTION_CANDIDATE_ROLES):
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest candidate roles "
            "must be blitter2d, nemap"
        )
    if manifest["baseline_role_names"] != list(BACKEND_SELECTION_BASELINE_ROLES):
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest baseline roles "
            "must be soft, trace"
        )
    if manifest["tie_break_order"] != ["nemap", "blitter2d"]:
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest tie-break order "
            "must be nemap, blitter2d"
        )
    if manifest["status"] not in ("selected", "blocked", "no_candidate"):
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest status is invalid"
        )
    if manifest["execution_unit_count"] != len(manifest["execution_units"]):
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest "
            "execution_unit_count must match execution_units length"
        )
    if manifest["fallback_placement_count"] != len(
        manifest["fallback_placements"]
    ):
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest "
            "fallback_placement_count must match fallback_placements length"
        )

    for index, row in enumerate(manifest["candidate_roles"]):
        if not isinstance(row, dict):
            actual_type = type(row).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest candidate "
                f"{index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_CANDIDATE.items():
            if key not in row:
                raise ValueError(
                    f"{label}: missing diagnostics selected_execution_manifest "
                    f"candidate {index} field {key}"
                )
            if not _diagnostic_type_matches(row[key], expected_type):
                actual_type = type(row[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics selected_execution_manifest "
                    f"candidate {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        for key in (
            list(BACKEND_SELECTION_METRIC_FIELDS)
            + ["preview_overflow", "ok", "real_submit",
               "candidate_for_hardware_island"]
        ):
            if key not in row["metrics"]:
                raise ValueError(
                    f"{label}: missing diagnostics selected_execution_manifest "
                    f"candidate {index} metric {key}"
                )

    for index, row in enumerate(manifest["excluded_roles"]):
        if not isinstance(row, dict):
            actual_type = type(row).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest excluded "
                f"role {index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_EXCLUDED_ROLE.items():
            if key not in row:
                raise ValueError(
                    f"{label}: missing diagnostics selected_execution_manifest "
                    f"excluded role {index} field {key}"
                )
            if not _diagnostic_type_matches(row[key], expected_type):
                actual_type = type(row[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics selected_execution_manifest "
                    f"excluded role {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )

    for key, value in manifest["resource_summary"].items():
        if not isinstance(value, int):
            actual_type = type(value).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest "
                f"resource_summary field {key} must be int, got {actual_type}"
            )
    for key, value in manifest["fallback_summary"].items():
        if not isinstance(value, int):
            actual_type = type(value).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest "
                f"fallback_summary field {key} must be int, got {actual_type}"
            )
    for key, expected_type in (
        DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_WORKSPACE_BUDGET_SUMMARY.items()
    ):
        if key not in manifest["workspace_budget_summary"]:
            raise ValueError(
                f"{label}: missing diagnostics selected_execution_manifest "
                f"workspace_budget_summary field {key}"
            )
        value = manifest["workspace_budget_summary"][key]
        if not _diagnostic_type_matches(value, expected_type):
            actual_type = type(value).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest "
                f"workspace_budget_summary field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )

    for index, unit in enumerate(manifest["execution_units"]):
        if not isinstance(unit, dict):
            actual_type = type(unit).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest "
                f"execution unit {index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_UNIT.items():
            if key not in unit:
                raise ValueError(
                    f"{label}: missing diagnostics selected_execution_manifest "
                    f"execution unit {index} field {key}"
                )
            if not _diagnostic_type_matches(unit[key], expected_type):
                actual_type = type(unit[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics selected_execution_manifest "
                    f"execution unit {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )

    for index, placement in enumerate(manifest["fallback_placements"]):
        if not isinstance(placement, dict):
            actual_type = type(placement).__name__
            raise ValueError(
                f"{label}: diagnostics selected_execution_manifest fallback "
                f"placement {index} must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_FALLBACK_PLACEMENT.items():
            if key not in placement:
                raise ValueError(
                    f"{label}: missing diagnostics selected_execution_manifest "
                    f"fallback placement {index} field {key}"
                )
            if not _diagnostic_type_matches(placement[key], expected_type):
                actual_type = type(placement[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics selected_execution_manifest "
                    f"fallback placement {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def validate_diagnostics(diag: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_TOP_LEVEL.items():
        if key not in diag:
            raise ValueError(f"{label}: missing diagnostics field {key}")
        if not _diagnostic_type_matches(diag[key], expected_type):
            actual_type = type(diag[key]).__name__
            raise ValueError(
                f"{label}: diagnostics field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )

    plan = diag["plan"]
    for key, expected_type in DIAGNOSTIC_REQUIRED_PLAN.items():
        if key not in plan:
            raise ValueError(f"{label}: missing diagnostics plan field {key}")
        if not _diagnostic_type_matches(plan[key], expected_type):
            actual_type = type(plan[key]).__name__
            raise ValueError(
                f"{label}: diagnostics plan field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )

    schedule = diag["schedule"]
    if schedule is not None:
        for key, expected_type in DIAGNOSTIC_REQUIRED_SCHEDULE.items():
            if key not in schedule:
                raise ValueError(
                    f"{label}: missing diagnostics schedule field {key}"
                )
            if not _diagnostic_type_matches(schedule[key], expected_type):
                actual_type = type(schedule[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics schedule field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        for index, dependency in enumerate(schedule["dependencies"]):
            if not isinstance(dependency, dict):
                actual_type = type(dependency).__name__
                raise ValueError(
                    f"{label}: diagnostics schedule dependency {index} "
                    f"must be dict, got {actual_type}"
                )
            for key, expected_type in DIAGNOSTIC_REQUIRED_SCHEDULE_DEPENDENCY.items():
                if key not in dependency:
                    raise ValueError(
                        f"{label}: missing diagnostics schedule dependency "
                        f"{index} field {key}"
                    )
                if not _diagnostic_type_matches(dependency[key], expected_type):
                    actual_type = type(dependency[key]).__name__
                    raise ValueError(
                        f"{label}: diagnostics schedule dependency {index} "
                        f"field {key} must be "
                        f"{_diagnostic_type_name(expected_type)}, "
                        f"got {actual_type}"
                    )
        for index, step in enumerate(schedule["steps"]):
            if not isinstance(step, dict):
                actual_type = type(step).__name__
                raise ValueError(
                    f"{label}: diagnostics schedule step {index} must be dict, "
                    f"got {actual_type}"
                )
            for key, expected_type in DIAGNOSTIC_REQUIRED_SCHEDULE_STEP.items():
                if key not in step:
                    raise ValueError(
                        f"{label}: missing diagnostics schedule step "
                        f"{index} field {key}"
                    )
                if not _diagnostic_type_matches(step[key], expected_type):
                    actual_type = type(step[key]).__name__
                    raise ValueError(
                        f"{label}: diagnostics schedule step {index} "
                        f"field {key} must be "
                        f"{_diagnostic_type_name(expected_type)}, "
                        f"got {actual_type}"
                    )

    chains = diag["chains"]
    for key, expected_type in DIAGNOSTIC_REQUIRED_CHAINS.items():
        if key not in chains:
            raise ValueError(f"{label}: missing diagnostics chains field {key}")
        if not _diagnostic_type_matches(chains[key], expected_type):
            actual_type = type(chains[key]).__name__
            raise ValueError(
                f"{label}: diagnostics chains field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if chains["chain_count"] != len(chains["items"]):
        raise ValueError(
            f"{label}: diagnostics chains chain_count must match items length"
        )
    for index, chain in enumerate(chains["items"]):
        if not isinstance(chain, dict):
            actual_type = type(chain).__name__
            raise ValueError(
                f"{label}: diagnostics chain {index} must be dict, "
                f"got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_ITEM.items():
            if key not in chain:
                raise ValueError(
                    f"{label}: missing diagnostics chain {index} field {key}"
                )
            if not _diagnostic_type_matches(chain[key], expected_type):
                actual_type = type(chain[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics chain {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )

    islands = diag["islands"]
    for key, expected_type in DIAGNOSTIC_REQUIRED_ISLANDS.items():
        if key not in islands:
            raise ValueError(f"{label}: missing diagnostics islands field {key}")
        if not _diagnostic_type_matches(islands[key], expected_type):
            actual_type = type(islands[key]).__name__
            raise ValueError(
                f"{label}: diagnostics islands field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )
    if islands["island_count"] != len(islands["items"]):
        raise ValueError(
            f"{label}: diagnostics islands island_count must match items length"
        )
    for index, island in enumerate(islands["items"]):
        if not isinstance(island, dict):
            actual_type = type(island).__name__
            raise ValueError(
                f"{label}: diagnostics island {index} must be dict, "
                f"got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_ISLAND_ITEM.items():
            if key not in island:
                raise ValueError(
                    f"{label}: missing diagnostics island {index} field {key}"
                )
            if not _diagnostic_type_matches(island[key], expected_type):
                actual_type = type(island[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics island {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )

    _validate_chain_readiness(diag["chain_readiness"], label)
    _validate_resource_requirements(diag["resource_requirements"], label)
    _validate_island_resource_contracts(
        diag["island_resource_contracts"], label
    )
    _validate_capability_rules(diag["capability_rules"], label)
    _validate_cost_policy(diag["cost_policy"], label)
    _validate_dry_run_encode(diag["dry_run_encode"], label)
    _validate_abstract_command_lists(diag["abstract_command_lists"], label)
    _validate_command_list_splits(diag["command_list_splits"], label)
    _validate_encode_adapter(diag["encode_adapter"], label)
    _validate_fallback_placement(diag["fallback_placement"], label)
    _validate_fallback_workspace_budget(
        diag["fallback_workspace_budget"], label
    )

    preview_roles = [
        preview.get("role") if isinstance(preview, dict) else None
        for preview in diag["backend_previews"]
    ]
    if preview_roles != ["soft", "trace", "blitter2d", "nemap"]:
        raise ValueError(
            f"{label}: diagnostics backend previews must be "
            "soft, trace, blitter2d, nemap"
        )

    for preview_index, preview in enumerate(diag["backend_previews"]):
        if not isinstance(preview, dict):
            actual_type = type(preview).__name__
            raise ValueError(
                f"{label}: diagnostics backend preview {preview_index} "
                f"must be dict, got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_BACKEND_PREVIEW.items():
            if key not in preview:
                raise ValueError(
                    f"{label}: missing diagnostics backend preview "
                    f"{preview_index} field {key}"
                )
            if not _diagnostic_type_matches(preview[key], expected_type):
                actual_type = type(preview[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        expected_semantics = DIAGNOSTIC_BACKEND_PREVIEW_ROLE_SEMANTICS[
            preview["role"]
        ]
        for key, expected_value in expected_semantics.items():
            if preview[key] != expected_value:
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"role {preview['role']} field {key} must be "
                    f"{expected_value!r}, got {preview[key]!r}"
                )
        if preview["real_submit"]:
            raise ValueError(
                f"{label}: diagnostics backend preview {preview_index} "
                "must not report real submit"
            )

        preview_plan = preview["plan"]
        for key, expected_type in DIAGNOSTIC_REQUIRED_PLAN.items():
            if key not in preview_plan:
                raise ValueError(
                    f"{label}: missing diagnostics backend preview "
                    f"{preview_index} plan field {key}"
                )
            if not _diagnostic_type_matches(preview_plan[key], expected_type):
                actual_type = type(preview_plan[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"plan field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )

        preview_chains = preview["chains"]
        for key, expected_type in DIAGNOSTIC_REQUIRED_CHAINS.items():
            if key not in preview_chains:
                raise ValueError(
                    f"{label}: missing diagnostics backend preview "
                    f"{preview_index} chains field {key}"
                )
            if not _diagnostic_type_matches(preview_chains[key], expected_type):
                actual_type = type(preview_chains[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"chains field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        if preview_chains["chain_count"] != len(preview_chains["items"]):
            raise ValueError(
                f"{label}: diagnostics backend preview {preview_index} "
                "chains chain_count must match items length"
            )
        for chain_index, chain in enumerate(preview_chains["items"]):
            if not isinstance(chain, dict):
                actual_type = type(chain).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"chain {chain_index} must be dict, got {actual_type}"
                )
            for key, expected_type in DIAGNOSTIC_REQUIRED_CHAIN_ITEM.items():
                if key not in chain:
                    raise ValueError(
                        f"{label}: missing diagnostics backend preview "
                        f"{preview_index} chain {chain_index} field {key}"
                    )
                if not _diagnostic_type_matches(chain[key], expected_type):
                    actual_type = type(chain[key]).__name__
                    raise ValueError(
                        f"{label}: diagnostics backend preview "
                        f"{preview_index} chain {chain_index} field {key} "
                        f"must be {_diagnostic_type_name(expected_type)}, "
                        f"got {actual_type}"
                    )

        preview_islands = preview["islands"]
        for key, expected_type in DIAGNOSTIC_REQUIRED_ISLANDS.items():
            if key not in preview_islands:
                raise ValueError(
                    f"{label}: missing diagnostics backend preview "
                    f"{preview_index} islands field {key}"
                )
            if not _diagnostic_type_matches(preview_islands[key], expected_type):
                actual_type = type(preview_islands[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"islands field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )
        if preview_islands["island_count"] != len(preview_islands["items"]):
            raise ValueError(
                f"{label}: diagnostics backend preview {preview_index} "
                "islands island_count must match items length"
            )
        for island_index, island in enumerate(preview_islands["items"]):
            if not isinstance(island, dict):
                actual_type = type(island).__name__
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"island {island_index} must be dict, got {actual_type}"
                )
            for key, expected_type in DIAGNOSTIC_REQUIRED_ISLAND_ITEM.items():
                if key not in island:
                    raise ValueError(
                        f"{label}: missing diagnostics backend preview "
                        f"{preview_index} island {island_index} field {key}"
                    )
                if not _diagnostic_type_matches(island[key], expected_type):
                    actual_type = type(island[key]).__name__
                    raise ValueError(
                        f"{label}: diagnostics backend preview "
                        f"{preview_index} island {island_index} field {key} "
                        f"must be {_diagnostic_type_name(expected_type)}, "
                        f"got {actual_type}"
                    )

        _validate_chain_readiness(
            preview["chain_readiness"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_resource_requirements(
            preview["resource_requirements"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_island_resource_contracts(
            preview["island_resource_contracts"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_capability_rules(
            preview["capability_rules"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_cost_policy(
            preview["cost_policy"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_dry_run_encode(
            preview["dry_run_encode"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_abstract_command_lists(
            preview["abstract_command_lists"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_command_list_splits(
            preview["command_list_splits"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_encode_adapter(
            preview["encode_adapter"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_fallback_placement(
            preview["fallback_placement"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        _validate_fallback_workspace_budget(
            preview["fallback_workspace_budget"],
            f"{label}: diagnostics backend preview {preview_index}",
        )
        if preview["role"] in ("soft", "trace"):
            for decision_index, decision in enumerate(
                preview["cost_policy"]["decisions"]
            ):
                if decision["accepted"]:
                    raise ValueError(
                        f"{label}: diagnostics backend preview {preview_index} "
                        f"{preview['role']} cost policy decision "
                        f"{decision_index} must not be accepted"
                    )
            if preview["dry_run_encode"]["encoded_count"] != 0:
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"{preview['role']} dry-run encoded count must be zero"
                )
            if preview["encode_adapter"]["accepted_count"] != 0:
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"{preview['role']} encode-adapter accepted count "
                    "must be zero"
                )
            if (
                preview["abstract_command_lists"][
                    "ready_for_future_submit_count"
                ]
                != 0
            ):
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"{preview['role']} abstract ready future-submit count "
                    "must be zero"
                )
            if (
                preview["command_list_splits"][
                    "ready_for_future_submit_count"
                ]
                != 0
            ):
                raise ValueError(
                    f"{label}: diagnostics backend preview {preview_index} "
                    f"{preview['role']} split ready future-submit count "
                    "must be zero"
                )
        if preview["role"] == "trace":
            for item_index, item in enumerate(preview["chain_readiness"]["items"]):
                if item["submit_candidate"]:
                    raise ValueError(
                        f"{label}: diagnostics backend preview {preview_index} "
                        f"trace readiness item {item_index} must not be a "
                        "submit candidate"
                    )

    _validate_selected_execution_manifest(
        diag["selected_execution_manifest"], label
    )
    expected_manifest = build_selected_execution_manifest(
        diag["backend_previews"]
    )
    if diag["selected_execution_manifest"] != expected_manifest:
        raise ValueError(
            f"{label}: diagnostics selected_execution_manifest must match "
            "backend preview candidate selection"
        )

    for index, event in enumerate(diag["events"]):
        if not isinstance(event, dict):
            actual_type = type(event).__name__
            raise ValueError(
                f"{label}: diagnostics event {index} must be dict, "
                f"got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_EVENT.items():
            if key not in event:
                raise ValueError(
                    f"{label}: missing diagnostics event {index} field {key}"
                )
            if not _diagnostic_type_matches(event[key], expected_type):
                actual_type = type(event[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics event {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def diagnostics_summary(scene: dict, normalized: dict,
                        normalized_sha256: str) -> dict:
    events = normalized.get("events", [])
    event_kind_counts: dict[str, int] = {}
    flag_counts: dict[str, int] = {}
    for event in events:
        kind = str(event.get("kind_name", event["kind"]))
        event_kind_counts[kind] = event_kind_counts.get(kind, 0) + 1
        decoded = event.get("flags_decoded", {})
        for key, value in decoded.items():
            if isinstance(value, bool) and value:
                flag_counts[key] = flag_counts.get(key, 0) + 1

    plan = normalized.get("plan", {})
    schedule = normalized.get("schedule")
    schedule_summary = None
    if isinstance(schedule, dict):
        schedule_summary = {
            "pass_count": schedule.get("pass_count"),
            "dependency_count": schedule.get("dependency_count"),
            "step_count": schedule.get("step_count"),
            "dependency_overflow": schedule.get("dependency_overflow"),
            "schedule_overflow": schedule.get("schedule_overflow"),
            "scratch_overflow": schedule.get("scratch_overflow"),
            "cycle_detected": schedule.get("cycle_detected"),
        }
    chains = normalized.get("chains", {})
    chain_summary = {
        "graph": chains.get("graph", False),
        "chain_count": chains.get("chain_count", 0),
        "native_hardware_count": chains.get("native_hardware_count", 0),
        "software_fallback_count": chains.get("software_fallback_count", 0),
        "software_op_count": chains.get("software_op_count", 0),
        "unsupported_count": chains.get("unsupported_count", 0),
        "fallback_surface_count": chains.get("fallback_surface_count", 0),
        "synthetic_composite_count": chains.get("synthetic_composite_count", 0),
        "estimated_submit_count": chains.get("estimated_submit_count", 0),
        "estimated_context_restart_count": chains.get(
            "estimated_context_restart_count", 0
        ),
        "chain_overflow": chains.get("chain_overflow", False),
        "source_pass_overflow": chains.get("source_pass_overflow", False),
    }
    islands = normalized.get("islands", {})
    island_summary = {
        "graph": islands.get("graph", False),
        "island_count": islands.get("island_count", 0),
        "native_island_count": islands.get("native_island_count", 0),
        "bridged_island_count": islands.get("bridged_island_count", 0),
        "bridged_fallback_count": islands.get("bridged_fallback_count", 0),
        "fallback_surface_count": islands.get("fallback_surface_count", 0),
        "synthetic_composite_count": islands.get(
            "synthetic_composite_count", 0
        ),
        "barrier_count": islands.get("barrier_count", 0),
        "estimated_submit_count": islands.get("estimated_submit_count", 0),
        "estimated_context_restart_count": islands.get(
            "estimated_context_restart_count", 0
        ),
        "island_overflow": islands.get("island_overflow", False),
        "chain_overflow": islands.get("chain_overflow", False),
        "source_plan_overflow": islands.get("source_plan_overflow", False),
        "fallback_surface_overflow": islands.get(
            "fallback_surface_overflow", False
        ),
        "synthetic_composite_overflow": islands.get(
            "synthetic_composite_overflow", False
        ),
    }
    readiness = normalized.get("chain_readiness", {})
    readiness_summary = {
        "graph": readiness.get("graph", False),
        "item_count": readiness.get("item_count", 0),
        "submit_candidate_count": readiness.get("submit_candidate_count", 0),
        "fallback_bridgeable_count": readiness.get(
            "fallback_bridgeable_count", 0
        ),
        "needs_gpu_read_resource_count": readiness.get(
            "needs_gpu_read_resource_count", 0
        ),
        "needs_gpu_write_target_count": readiness.get(
            "needs_gpu_write_target_count", 0
        ),
        "needs_upload_handle_count": readiness.get(
            "needs_upload_handle_count", 0
        ),
        "needs_barrier_count": readiness.get("needs_barrier_count", 0),
        "readback_risk_count": readiness.get("readback_risk_count", 0),
        "unsupported_break_count": readiness.get("unsupported_break_count", 0),
        "command_capacity_pressure_count": readiness.get(
            "command_capacity_pressure_count", 0
        ),
        "readiness_overflow": readiness.get("readiness_overflow", False),
        "chain_overflow": readiness.get("chain_overflow", False),
        "source_plan_overflow": readiness.get("source_plan_overflow", False),
    }
    requirements = normalized.get("resource_requirements", {})
    requirement_summary = {
        "graph": requirements.get("graph", False),
        "item_count": requirements.get("item_count", 0),
        "gpu_read_resource_count": requirements.get(
            "gpu_read_resource_count", 0
        ),
        "gpu_write_target_count": requirements.get(
            "gpu_write_target_count", 0
        ),
        "upload_handle_count": requirements.get("upload_handle_count", 0),
        "barrier_count": requirements.get("barrier_count", 0),
        "fallback_surface_count": requirements.get(
            "fallback_surface_count", 0
        ),
        "synthetic_composite_count": requirements.get(
            "synthetic_composite_count", 0
        ),
        "readback_risk_count": requirements.get("readback_risk_count", 0),
        "anonymous_count": requirements.get("anonymous_count", 0),
        "requirement_overflow": requirements.get(
            "requirement_overflow", False
        ),
        "readiness_overflow": requirements.get("readiness_overflow", False),
        "chain_overflow": requirements.get("chain_overflow", False),
        "source_plan_overflow": requirements.get(
            "source_plan_overflow", False
        ),
        "fallback_surface_overflow": requirements.get(
            "fallback_surface_overflow", False
        ),
        "synthetic_composite_overflow": requirements.get(
            "synthetic_composite_overflow", False
        ),
    }
    island_contracts = normalized.get("island_resource_contracts", {})
    island_contract_summary = {
        "graph": island_contracts.get("graph", False),
        "contract_count": island_contracts.get("contract_count", 0),
        "requirement_count": island_contracts.get("requirement_count", 0),
        "gpu_read_resource_count": island_contracts.get(
            "gpu_read_resource_count", 0
        ),
        "gpu_write_target_count": island_contracts.get(
            "gpu_write_target_count", 0
        ),
        "upload_handle_count": island_contracts.get("upload_handle_count", 0),
        "barrier_count": island_contracts.get("barrier_count", 0),
        "fallback_surface_count": island_contracts.get(
            "fallback_surface_count", 0
        ),
        "synthetic_composite_count": island_contracts.get(
            "synthetic_composite_count", 0
        ),
        "readback_risk_count": island_contracts.get("readback_risk_count", 0),
        "anonymous_count": island_contracts.get("anonymous_count", 0),
        "bridge_satisfied_count": island_contracts.get(
            "bridge_satisfied_count", 0
        ),
        "submit_precondition_satisfied_count": island_contracts.get(
            "submit_precondition_satisfied_count", 0
        ),
        "unassigned_requirement_count": island_contracts.get(
            "unassigned_requirement_count", 0
        ),
        "contract_overflow": island_contracts.get("contract_overflow", False),
        "requirement_overflow": island_contracts.get(
            "requirement_overflow", False
        ),
        "source_requirement_overflow": island_contracts.get(
            "source_requirement_overflow", False
        ),
        "island_overflow": island_contracts.get("island_overflow", False),
        "chain_overflow": island_contracts.get("chain_overflow", False),
        "source_plan_overflow": island_contracts.get(
            "source_plan_overflow", False
        ),
        "fallback_bridge_overflow": island_contracts.get(
            "fallback_bridge_overflow", False
        ),
    }
    capability_rules = normalized.get("capability_rules", {})
    capability_rule_summary = {
        "graph": capability_rules.get("graph", False),
        "rule_count": capability_rules.get("rule_count", 0),
        "native_supported_count": capability_rules.get(
            "native_supported_count", 0
        ),
        "soft_supported_count": capability_rules.get("soft_supported_count", 0),
        "state_command_count": capability_rules.get("state_command_count", 0),
        "planned_native_count": capability_rules.get("planned_native_count", 0),
        "planned_software_count": capability_rules.get(
            "planned_software_count", 0
        ),
        "planned_unsupported_count": capability_rules.get(
            "planned_unsupported_count", 0
        ),
        "no_blocker_count": capability_rules.get("no_blocker_count", 0),
        "profile_disabled_count": capability_rules.get(
            "profile_disabled_count", 0
        ),
        "op_unsupported_count": capability_rules.get("op_unsupported_count", 0),
        "source_format_unsupported_count": capability_rules.get(
            "source_format_unsupported_count", 0
        ),
        "target_format_unsupported_count": capability_rules.get(
            "target_format_unsupported_count", 0
        ),
        "blend_mode_unsupported_count": capability_rules.get(
            "blend_mode_unsupported_count", 0
        ),
        "state_not_encodable_count": capability_rules.get(
            "state_not_encodable_count", 0
        ),
        "resource_not_encodable_count": capability_rules.get(
            "resource_not_encodable_count", 0
        ),
        "three_d_state_unsupported_count": capability_rules.get(
            "three_d_state_unsupported_count", 0
        ),
        "material_unsupported_count": capability_rules.get(
            "material_unsupported_count", 0
        ),
        "vertex_layout_unsupported_count": capability_rules.get(
            "vertex_layout_unsupported_count", 0
        ),
        "validation_failed_count": capability_rules.get(
            "validation_failed_count", 0
        ),
        "texture_feedback_unsupported_count": capability_rules.get(
            "texture_feedback_unsupported_count", 0
        ),
        "command_list_unavailable_count": capability_rules.get(
            "command_list_unavailable_count", 0
        ),
        "rule_overflow": capability_rules.get("rule_overflow", False),
        "source_pass_overflow": capability_rules.get(
            "source_pass_overflow", False
        ),
    }
    cost_policy = normalized.get("cost_policy", {})
    cost_policy_summary = {
        "graph": cost_policy.get("graph", False),
        "decision_count": cost_policy.get("decision_count", 0),
        "accepted_count": cost_policy.get("accepted_count", 0),
        "blocked_count": cost_policy.get("blocked_count", 0),
        "role_excluded_count": cost_policy.get("role_excluded_count", 0),
        "not_native_count": cost_policy.get("not_native_count", 0),
        "not_submit_candidate_count": cost_policy.get(
            "not_submit_candidate_count", 0
        ),
        "missing_upload_handle_count": cost_policy.get(
            "missing_upload_handle_count", 0
        ),
        "barrier_required_count": cost_policy.get("barrier_required_count", 0),
        "readback_risk_count": cost_policy.get("readback_risk_count", 0),
        "fallback_bridge_required_count": cost_policy.get(
            "fallback_bridge_required_count", 0
        ),
        "cost_submit_count": cost_policy.get("cost_submit_count", 0),
        "cost_context_restart_count": cost_policy.get(
            "cost_context_restart_count", 0
        ),
        "cost_target_switch_count": cost_policy.get(
            "cost_target_switch_count", 0
        ),
        "cost_resource_bind_count": cost_policy.get(
            "cost_resource_bind_count", 0
        ),
        "cost_state_change_count": cost_policy.get("cost_state_change_count", 0),
        "cost_barrier_cache_ownership_count": cost_policy.get(
            "cost_barrier_cache_ownership_count", 0
        ),
        "cost_fallback_allocation_count": cost_policy.get(
            "cost_fallback_allocation_count", 0
        ),
        "cost_fallback_composite_count": cost_policy.get(
            "cost_fallback_composite_count", 0
        ),
        "cost_command_capacity_count": cost_policy.get(
            "cost_command_capacity_count", 0
        ),
        "readiness_overflow_count": cost_policy.get(
            "readiness_overflow_count", 0
        ),
        "resource_requirement_overflow_count": cost_policy.get(
            "resource_requirement_overflow_count", 0
        ),
        "chain_overflow_count": cost_policy.get("chain_overflow_count", 0),
        "source_plan_overflow_count": cost_policy.get(
            "source_plan_overflow_count", 0
        ),
        "decision_overflow": cost_policy.get("decision_overflow", False),
        "readiness_overflow": cost_policy.get("readiness_overflow", False),
        "requirement_overflow": cost_policy.get("requirement_overflow", False),
        "chain_overflow": cost_policy.get("chain_overflow", False),
        "source_plan_overflow": cost_policy.get("source_plan_overflow", False),
    }
    dry_run = normalized.get("dry_run_encode", {})
    dry_run_summary = {
        "graph": dry_run.get("graph", False),
        "item_count": dry_run.get("item_count", 0),
        "encoded_count": dry_run.get("encoded_count", 0),
        "blocked_count": dry_run.get("blocked_count", 0),
        "skipped_count": dry_run.get("skipped_count", 0),
        "role_excluded_count": dry_run.get("role_excluded_count", 0),
        "not_native_count": dry_run.get("not_native_count", 0),
        "cost_policy_blocked_count": dry_run.get(
            "cost_policy_blocked_count", 0
        ),
        "missing_upload_handle_count": dry_run.get(
            "missing_upload_handle_count", 0
        ),
        "barrier_required_count": dry_run.get("barrier_required_count", 0),
        "readback_risk_count": dry_run.get("readback_risk_count", 0),
        "fallback_bridge_required_count": dry_run.get(
            "fallback_bridge_required_count", 0
        ),
        "capability_blocker_count": dry_run.get("capability_blocker_count", 0),
        "resource_requirement_blocker_count": dry_run.get(
            "resource_requirement_blocker_count", 0
        ),
        "command_list_unavailable_count": dry_run.get(
            "command_list_unavailable_count", 0
        ),
        "command_capacity_count": dry_run.get("command_capacity_count", 0),
        "state_not_encodable_count": dry_run.get(
            "state_not_encodable_count", 0
        ),
        "unsupported_op_count": dry_run.get("unsupported_op_count", 0),
        "validation_failed_count": dry_run.get("validation_failed_count", 0),
        "source_overflow_count": dry_run.get("source_overflow_count", 0),
        "report_overflow_count": dry_run.get("report_overflow_count", 0),
        "estimated_command_count": dry_run.get("estimated_command_count", 0),
        "estimated_command_bytes": dry_run.get("estimated_command_bytes", 0),
        "item_overflow": dry_run.get("item_overflow", False),
        "readiness_overflow": dry_run.get("readiness_overflow", False),
        "requirement_overflow": dry_run.get("requirement_overflow", False),
        "capability_rule_overflow": dry_run.get(
            "capability_rule_overflow", False
        ),
        "cost_policy_overflow": dry_run.get("cost_policy_overflow", False),
        "chain_overflow": dry_run.get("chain_overflow", False),
        "source_plan_overflow": dry_run.get("source_plan_overflow", False),
    }
    abstract_lists = normalized.get("abstract_command_lists", {})
    abstract_list_summary = {
        "graph": abstract_lists.get("graph", False),
        "list_count": abstract_lists.get("list_count", 0),
        "packet_count": abstract_lists.get("packet_count", 0),
        "ready_count": abstract_lists.get("ready_count", 0),
        "blocked_count": abstract_lists.get("blocked_count", 0),
        "skipped_count": abstract_lists.get("skipped_count", 0),
        "ready_for_future_submit_count": abstract_lists.get(
            "ready_for_future_submit_count", 0
        ),
        "bind_target_count": abstract_lists.get("bind_target_count", 0),
        "bind_resource_count": abstract_lists.get("bind_resource_count", 0),
        "barrier_count": abstract_lists.get("barrier_count", 0),
        "command_count": abstract_lists.get("command_count", 0),
        "fallback_surface_count": abstract_lists.get(
            "fallback_surface_count", 0
        ),
        "fallback_composite_count": abstract_lists.get(
            "fallback_composite_count", 0
        ),
        "readback_blocker_count": abstract_lists.get(
            "readback_blocker_count", 0
        ),
        "estimated_packet_count": abstract_lists.get(
            "estimated_packet_count", 0
        ),
        "estimated_packet_bytes": abstract_lists.get(
            "estimated_packet_bytes", 0
        ),
        "role_excluded_count": abstract_lists.get("role_excluded_count", 0),
        "dry_run_not_encoded_count": abstract_lists.get(
            "dry_run_not_encoded_count", 0
        ),
        "missing_upload_handle_count": abstract_lists.get(
            "missing_upload_handle_count", 0
        ),
        "barrier_required_count": abstract_lists.get(
            "barrier_required_count", 0
        ),
        "readback_risk_count": abstract_lists.get("readback_risk_count", 0),
        "fallback_bridge_required_count": abstract_lists.get(
            "fallback_bridge_required_count", 0
        ),
        "capability_blocker_count": abstract_lists.get(
            "capability_blocker_count", 0
        ),
        "resource_contract_blocker_count": abstract_lists.get(
            "resource_contract_blocker_count", 0
        ),
        "command_list_unavailable_count": abstract_lists.get(
            "command_list_unavailable_count", 0
        ),
        "command_capacity_count": abstract_lists.get(
            "command_capacity_count", 0
        ),
        "source_overflow_count": abstract_lists.get(
            "source_overflow_count", 0
        ),
        "list_capacity_overflow_count": abstract_lists.get(
            "list_capacity_overflow_count", 0
        ),
        "packet_capacity_overflow_count": abstract_lists.get(
            "packet_capacity_overflow_count", 0
        ),
        "list_overflow": abstract_lists.get("list_overflow", False),
        "packet_overflow": abstract_lists.get("packet_overflow", False),
        "contract_overflow": abstract_lists.get("contract_overflow", False),
        "dry_run_overflow": abstract_lists.get("dry_run_overflow", False),
        "chain_overflow": abstract_lists.get("chain_overflow", False),
        "source_plan_overflow": abstract_lists.get(
            "source_plan_overflow", False
        ),
    }
    command_list_splits = normalized.get("command_list_splits", {})
    command_list_split_summary = {
        "graph": command_list_splits.get("graph", False),
        "segment_count": command_list_splits.get("segment_count", 0),
        "ready_count": command_list_splits.get("ready_count", 0),
        "blocked_count": command_list_splits.get("blocked_count", 0),
        "skipped_count": command_list_splits.get("skipped_count", 0),
        "ready_for_future_submit_count": command_list_splits.get(
            "ready_for_future_submit_count", 0
        ),
        "split_count": command_list_splits.get("split_count", 0),
        "continuation_count": command_list_splits.get("continuation_count", 0),
        "rebind_target_count": command_list_splits.get(
            "rebind_target_count", 0
        ),
        "rebind_resources_count": command_list_splits.get(
            "rebind_resources_count", 0
        ),
        "bind_target_count": command_list_splits.get("bind_target_count", 0),
        "bind_resource_count": command_list_splits.get(
            "bind_resource_count", 0
        ),
        "barrier_count": command_list_splits.get("barrier_count", 0),
        "command_count": command_list_splits.get("command_count", 0),
        "fallback_surface_count": command_list_splits.get(
            "fallback_surface_count", 0
        ),
        "fallback_composite_count": command_list_splits.get(
            "fallback_composite_count", 0
        ),
        "readback_blocker_count": command_list_splits.get(
            "readback_blocker_count", 0
        ),
        "estimated_packet_count": command_list_splits.get(
            "estimated_packet_count", 0
        ),
        "estimated_packet_bytes": command_list_splits.get(
            "estimated_packet_bytes", 0
        ),
        "source_blocked_count": command_list_splits.get(
            "source_blocked_count", 0
        ),
        "source_skipped_count": command_list_splits.get(
            "source_skipped_count", 0
        ),
        "packet_capacity_split_count": command_list_splits.get(
            "packet_capacity_split_count", 0
        ),
        "command_capacity_split_count": command_list_splits.get(
            "command_capacity_split_count", 0
        ),
        "barrier_capacity_split_count": command_list_splits.get(
            "barrier_capacity_split_count", 0
        ),
        "bind_capacity_split_count": command_list_splits.get(
            "bind_capacity_split_count", 0
        ),
        "fallback_bridge_capacity_split_count": command_list_splits.get(
            "fallback_bridge_capacity_split_count", 0
        ),
        "byte_capacity_split_count": command_list_splits.get(
            "byte_capacity_split_count", 0
        ),
        "invalid_policy_count": command_list_splits.get(
            "invalid_policy_count", 0
        ),
        "source_overflow_count": command_list_splits.get(
            "source_overflow_count", 0
        ),
        "segment_capacity_overflow_count": command_list_splits.get(
            "segment_capacity_overflow_count", 0
        ),
        "segment_overflow": command_list_splits.get("segment_overflow", False),
        "source_list_overflow": command_list_splits.get(
            "source_list_overflow", False
        ),
        "source_packet_overflow": command_list_splits.get(
            "source_packet_overflow", False
        ),
        "source_contract_overflow": command_list_splits.get(
            "source_contract_overflow", False
        ),
        "source_dry_run_overflow": command_list_splits.get(
            "source_dry_run_overflow", False
        ),
        "source_chain_overflow": command_list_splits.get(
            "source_chain_overflow", False
        ),
        "source_plan_overflow": command_list_splits.get(
            "source_plan_overflow", False
        ),
    }
    encode_adapter = normalized.get("encode_adapter", {})
    encode_adapter_summary = {
        "graph": encode_adapter.get("graph", False),
        "item_count": encode_adapter.get("item_count", 0),
        "accepted_count": encode_adapter.get("accepted_count", 0),
        "blocked_count": encode_adapter.get("blocked_count", 0),
        "skipped_count": encode_adapter.get("skipped_count", 0),
        "ready_for_future_submit_count": encode_adapter.get(
            "ready_for_future_submit_count", 0
        ),
        "continuation_count": encode_adapter.get("continuation_count", 0),
        "rebind_target_count": encode_adapter.get("rebind_target_count", 0),
        "rebind_resources_count": encode_adapter.get(
            "rebind_resources_count", 0
        ),
        "bind_target_count": encode_adapter.get("bind_target_count", 0),
        "bind_resource_count": encode_adapter.get("bind_resource_count", 0),
        "barrier_count": encode_adapter.get("barrier_count", 0),
        "command_count": encode_adapter.get("command_count", 0),
        "fallback_surface_count": encode_adapter.get(
            "fallback_surface_count", 0
        ),
        "fallback_composite_count": encode_adapter.get(
            "fallback_composite_count", 0
        ),
        "readback_blocker_count": encode_adapter.get(
            "readback_blocker_count", 0
        ),
        "estimated_packet_count": encode_adapter.get(
            "estimated_packet_count", 0
        ),
        "estimated_packet_bytes": encode_adapter.get(
            "estimated_packet_bytes", 0
        ),
        "source_blocked_count": encode_adapter.get("source_blocked_count", 0),
        "source_skipped_count": encode_adapter.get("source_skipped_count", 0),
        "missing_callback_count": encode_adapter.get(
            "missing_callback_count", 0
        ),
        "adapter_rejected_count": encode_adapter.get(
            "adapter_rejected_count", 0
        ),
        "unsupported_packet_count": encode_adapter.get(
            "unsupported_packet_count", 0
        ),
        "command_list_unavailable_count": encode_adapter.get(
            "command_list_unavailable_count", 0
        ),
        "source_overflow_count": encode_adapter.get(
            "source_overflow_count", 0
        ),
        "report_capacity_overflow_count": encode_adapter.get(
            "report_capacity_overflow_count", 0
        ),
        "report_overflow": encode_adapter.get("report_overflow", False),
        "source_list_overflow": encode_adapter.get(
            "source_list_overflow", False
        ),
        "source_packet_overflow": encode_adapter.get(
            "source_packet_overflow", False
        ),
        "source_contract_overflow": encode_adapter.get(
            "source_contract_overflow", False
        ),
        "source_dry_run_overflow": encode_adapter.get(
            "source_dry_run_overflow", False
        ),
        "source_chain_overflow": encode_adapter.get(
            "source_chain_overflow", False
        ),
        "source_plan_overflow": encode_adapter.get(
            "source_plan_overflow", False
        ),
        "source_split_overflow": encode_adapter.get(
            "source_split_overflow", False
        ),
    }
    fallback_placement = normalized.get("fallback_placement", {})
    fallback_placement_summary = {
        "graph": fallback_placement.get("graph", False),
        "placement_count": fallback_placement.get("placement_count", 0),
        "non_fallback_chain_count": fallback_placement.get(
            "non_fallback_chain_count", 0
        ),
        "ordered_direct_count": fallback_placement.get(
            "ordered_direct_count", 0
        ),
        "independent_prerender_count": fallback_placement.get(
            "independent_prerender_count", 0
        ),
        "bridged_prerender_count": fallback_placement.get(
            "bridged_prerender_count", 0
        ),
        "cache_reuse_candidate_count": fallback_placement.get(
            "cache_reuse_candidate_count", 0
        ),
        "blocked_count": fallback_placement.get("blocked_count", 0),
        "bridgeable_count": fallback_placement.get("bridgeable_count", 0),
        "pre_renderable_count": fallback_placement.get(
            "pre_renderable_count", 0
        ),
        "cacheable_count": fallback_placement.get("cacheable_count", 0),
        "preserves_island_count": fallback_placement.get(
            "preserves_island_count", 0
        ),
        "estimated_temporary_bytes": fallback_placement.get(
            "estimated_temporary_bytes", 0
        ),
        "synthetic_composite_count": fallback_placement.get(
            "synthetic_composite_count", 0
        ),
        "role_excluded_count": fallback_placement.get("role_excluded_count", 0),
        "not_software_fallback_count": fallback_placement.get(
            "not_software_fallback_count", 0
        ),
        "ordered_dependency_count": fallback_placement.get(
            "ordered_dependency_count", 0
        ),
        "readback_required_count": fallback_placement.get(
            "readback_required_count", 0
        ),
        "missing_fallback_surface_count": fallback_placement.get(
            "missing_fallback_surface_count", 0
        ),
        "missing_synthetic_composite_count": fallback_placement.get(
            "missing_synthetic_composite_count", 0
        ),
        "bridge_target_mismatch_count": fallback_placement.get(
            "bridge_target_mismatch_count", 0
        ),
        "workspace_capacity_count": fallback_placement.get(
            "workspace_capacity_count", 0
        ),
        "barrier_required_count": fallback_placement.get(
            "barrier_required_count", 0
        ),
        "resource_contract_blocker_count": fallback_placement.get(
            "resource_contract_blocker_count", 0
        ),
        "abstract_list_not_ready_count": fallback_placement.get(
            "abstract_list_not_ready_count", 0
        ),
        "source_plan_overflow_count": fallback_placement.get(
            "source_plan_overflow_count", 0
        ),
        "placement_capacity_overflow_count": fallback_placement.get(
            "placement_capacity_overflow_count", 0
        ),
        "placement_overflow": fallback_placement.get(
            "placement_overflow", False
        ),
        "source_plan_overflow": fallback_placement.get(
            "source_plan_overflow", False
        ),
        "chain_overflow": fallback_placement.get("chain_overflow", False),
        "island_overflow": fallback_placement.get("island_overflow", False),
        "requirement_overflow": fallback_placement.get(
            "requirement_overflow", False
        ),
        "contract_overflow": fallback_placement.get("contract_overflow", False),
        "abstract_list_overflow": fallback_placement.get(
            "abstract_list_overflow", False
        ),
    }
    fallback_workspace_budget = normalized.get("fallback_workspace_budget", {})
    fallback_workspace_budget_summary = {
        "graph": fallback_workspace_budget.get("graph", False),
        "item_count": fallback_workspace_budget.get("item_count", 0),
        "fit_count": fallback_workspace_budget.get("fit_count", 0),
        "blocked_count": fallback_workspace_budget.get("blocked_count", 0),
        "skipped_count": fallback_workspace_budget.get("skipped_count", 0),
        "over_budget_count": fallback_workspace_budget.get(
            "over_budget_count", 0
        ),
        "bridgeable_count": fallback_workspace_budget.get(
            "bridgeable_count", 0
        ),
        "pre_renderable_count": fallback_workspace_budget.get(
            "pre_renderable_count", 0
        ),
        "cacheable_count": fallback_workspace_budget.get("cacheable_count", 0),
        "preserves_island_count": fallback_workspace_budget.get(
            "preserves_island_count", 0
        ),
        "estimated_temporary_bytes": fallback_workspace_budget.get(
            "estimated_temporary_bytes", 0
        ),
        "synthetic_composite_count": fallback_workspace_budget.get(
            "synthetic_composite_count", 0
        ),
        "ordered_direct_count": fallback_workspace_budget.get(
            "ordered_direct_count", 0
        ),
        "not_workspace_candidate_count": fallback_workspace_budget.get(
            "not_workspace_candidate_count", 0
        ),
        "placement_blocked_count": fallback_workspace_budget.get(
            "placement_blocked_count", 0
        ),
        "temporary_bytes_over_budget_count": fallback_workspace_budget.get(
            "temporary_bytes_over_budget_count", 0
        ),
        "synthetic_composite_over_budget_count": fallback_workspace_budget.get(
            "synthetic_composite_over_budget_count", 0
        ),
        "report_capacity_overflow_count": fallback_workspace_budget.get(
            "report_capacity_overflow_count", 0
        ),
        "report_overflow": fallback_workspace_budget.get(
            "report_overflow", False
        ),
        "source_placement_overflow": fallback_workspace_budget.get(
            "source_placement_overflow", False
        ),
        "source_plan_overflow": fallback_workspace_budget.get(
            "source_plan_overflow", False
        ),
        "chain_overflow": fallback_workspace_budget.get(
            "chain_overflow", False
        ),
        "island_overflow": fallback_workspace_budget.get(
            "island_overflow", False
        ),
        "requirement_overflow": fallback_workspace_budget.get(
            "requirement_overflow", False
        ),
        "contract_overflow": fallback_workspace_budget.get(
            "contract_overflow", False
        ),
        "abstract_list_overflow": fallback_workspace_budget.get(
            "abstract_list_overflow", False
        ),
    }
    backend_preview_summary = []
    for preview in normalized.get("backend_previews", []):
        if not isinstance(preview, dict):
            continue
        preview_chains = preview.get("chains", {})
        preview_islands = preview.get("islands", {})
        preview_readiness = preview.get("chain_readiness", {})
        preview_requirements = preview.get("resource_requirements", {})
        preview_island_contracts = preview.get("island_resource_contracts", {})
        preview_capability_rules = preview.get("capability_rules", {})
        preview_cost_policy = preview.get("cost_policy", {})
        preview_dry_run = preview.get("dry_run_encode", {})
        preview_abstract_lists = preview.get("abstract_command_lists", {})
        preview_command_list_splits = preview.get("command_list_splits", {})
        preview_encode_adapter = preview.get("encode_adapter", {})
        preview_fallback_placement = preview.get("fallback_placement", {})
        preview_fallback_workspace_budget = preview.get(
            "fallback_workspace_budget", {}
        )
        preview_plan = preview.get("plan", {})
        candidate_for_hardware = bool(
            preview.get("candidate_for_hardware_island", False)
        )
        records_diagnostics = bool(preview.get("records_diagnostics", False))
        native_hardware_count = preview_chains.get("native_hardware_count", 0)
        native_island_count = preview_islands.get("native_island_count", 0)
        backend_preview_summary.append(
            {
                "role": preview.get("role"),
                "name": preview.get("name"),
                "role_class": preview.get("role_class"),
                "draws_pixels": preview.get("draws_pixels", False),
                "encodes_commands": preview.get("encodes_commands", False),
                "records_diagnostics": records_diagnostics,
                "candidate_for_hardware_island": candidate_for_hardware,
                "graph": preview.get("graph", False),
                "ok": preview.get("ok", False),
                "status": preview.get("status"),
                "real_submit": preview.get("real_submit", False),
                "backend_kind": preview.get("backend_kind"),
                "pass_count": preview_plan.get("pass_count"),
                "chain_count": preview_chains.get("chain_count", 0),
                "native_hardware_count": preview_chains.get(
                    "native_hardware_count", 0
                ),
                "software_fallback_count": preview_chains.get(
                    "software_fallback_count", 0
                ),
                "software_op_count": preview_chains.get(
                    "software_op_count", 0
                ),
                "unsupported_count": preview_chains.get(
                    "unsupported_count", 0
                ),
                "candidate_native_hardware_count": native_hardware_count
                if candidate_for_hardware
                else 0,
                "diagnostic_native_hardware_count": native_hardware_count
                if records_diagnostics and not candidate_for_hardware
                else 0,
                "island_count": preview_islands.get("island_count", 0),
                "native_island_count": preview_islands.get(
                    "native_island_count", 0
                ),
                "bridged_island_count": preview_islands.get(
                    "bridged_island_count", 0
                ),
                "readiness_item_count": preview_readiness.get("item_count", 0),
                "submit_candidate_count": preview_readiness.get(
                    "submit_candidate_count", 0
                ),
                "candidate_submit_count": preview_readiness.get(
                    "submit_candidate_count", 0
                )
                if candidate_for_hardware
                else 0,
                "diagnostic_submit_count": preview_readiness.get(
                    "submit_candidate_count", 0
                )
                if records_diagnostics and not candidate_for_hardware
                else 0,
                "needs_upload_handle_count": preview_readiness.get(
                    "needs_upload_handle_count", 0
                ),
                "needs_barrier_count": preview_readiness.get(
                    "needs_barrier_count", 0
                ),
                "readback_risk_count": preview_readiness.get(
                    "readback_risk_count", 0
                ),
                "resource_requirement_count": preview_requirements.get(
                    "item_count", 0
                ),
                "gpu_read_resource_count": preview_requirements.get(
                    "gpu_read_resource_count", 0
                ),
                "gpu_write_target_count": preview_requirements.get(
                    "gpu_write_target_count", 0
                ),
                "upload_handle_count": preview_requirements.get(
                    "upload_handle_count", 0
                ),
                "resource_barrier_count": preview_requirements.get(
                    "barrier_count", 0
                ),
                "resource_requirement_overflow": preview_requirements.get(
                    "requirement_overflow", False
                ),
                "island_resource_contract_count": preview_island_contracts.get(
                    "contract_count", 0
                ),
                "island_resource_requirement_count": preview_island_contracts.get(
                    "requirement_count", 0
                ),
                "island_contract_submit_precondition_satisfied_count":
                    preview_island_contracts.get(
                        "submit_precondition_satisfied_count", 0
                    ),
                "island_contract_upload_handle_count": preview_island_contracts.get(
                    "upload_handle_count", 0
                ),
                "island_contract_barrier_count": preview_island_contracts.get(
                    "barrier_count", 0
                ),
                "island_contract_readback_risk_count": preview_island_contracts.get(
                    "readback_risk_count", 0
                ),
                "island_contract_overflow": preview_island_contracts.get(
                    "contract_overflow", False
                ),
                "island_contract_requirement_overflow":
                    preview_island_contracts.get("requirement_overflow", False),
                "capability_rule_count": preview_capability_rules.get(
                    "rule_count", 0
                ),
                "capability_native_supported_count": preview_capability_rules.get(
                    "native_supported_count", 0
                ),
                "capability_soft_supported_count": preview_capability_rules.get(
                    "soft_supported_count", 0
                ),
                "capability_op_unsupported_count": preview_capability_rules.get(
                    "op_unsupported_count", 0
                ),
                "capability_state_not_encodable_count": preview_capability_rules.get(
                    "state_not_encodable_count", 0
                ),
                "capability_resource_not_encodable_count": preview_capability_rules.get(
                    "resource_not_encodable_count", 0
                ),
                "capability_three_d_state_unsupported_count": preview_capability_rules.get(
                    "three_d_state_unsupported_count", 0
                ),
                "capability_material_unsupported_count": preview_capability_rules.get(
                    "material_unsupported_count", 0
                ),
                "capability_vertex_layout_unsupported_count": preview_capability_rules.get(
                    "vertex_layout_unsupported_count", 0
                ),
                "capability_rule_overflow": preview_capability_rules.get(
                    "rule_overflow", False
                ),
                "cost_policy_decision_count": preview_cost_policy.get(
                    "decision_count", 0
                ),
                "cost_policy_accepted_count": preview_cost_policy.get(
                    "accepted_count", 0
                ),
                "cost_policy_blocked_count": preview_cost_policy.get(
                    "blocked_count", 0
                ),
                "cost_policy_role_excluded_count": preview_cost_policy.get(
                    "role_excluded_count", 0
                ),
                "cost_policy_not_native_count": preview_cost_policy.get(
                    "not_native_count", 0
                ),
                "cost_policy_not_submit_candidate_count": preview_cost_policy.get(
                    "not_submit_candidate_count", 0
                ),
                "cost_policy_missing_upload_handle_count": preview_cost_policy.get(
                    "missing_upload_handle_count", 0
                ),
                "cost_policy_barrier_required_count": preview_cost_policy.get(
                    "barrier_required_count", 0
                ),
                "cost_policy_readback_risk_count": preview_cost_policy.get(
                    "readback_risk_count", 0
                ),
                "cost_policy_fallback_bridge_required_count": preview_cost_policy.get(
                    "fallback_bridge_required_count", 0
                ),
                "cost_policy_cost_command_capacity_count": preview_cost_policy.get(
                    "cost_command_capacity_count", 0
                ),
                "cost_policy_decision_overflow": preview_cost_policy.get(
                    "decision_overflow", False
                ),
                "dry_run_item_count": preview_dry_run.get("item_count", 0),
                "dry_run_encoded_count": preview_dry_run.get(
                    "encoded_count", 0
                ),
                "dry_run_blocked_count": preview_dry_run.get(
                    "blocked_count", 0
                ),
                "dry_run_skipped_count": preview_dry_run.get(
                    "skipped_count", 0
                ),
                "dry_run_role_excluded_count": preview_dry_run.get(
                    "role_excluded_count", 0
                ),
                "dry_run_not_native_count": preview_dry_run.get(
                    "not_native_count", 0
                ),
                "dry_run_missing_upload_handle_count": preview_dry_run.get(
                    "missing_upload_handle_count", 0
                ),
                "dry_run_barrier_required_count": preview_dry_run.get(
                    "barrier_required_count", 0
                ),
                "dry_run_readback_risk_count": preview_dry_run.get(
                    "readback_risk_count", 0
                ),
                "dry_run_capability_blocker_count": preview_dry_run.get(
                    "capability_blocker_count", 0
                ),
                "dry_run_item_overflow": preview_dry_run.get(
                    "item_overflow", False
                ),
                "abstract_list_count": preview_abstract_lists.get(
                    "list_count", 0
                ),
                "abstract_packet_count": preview_abstract_lists.get(
                    "packet_count", 0
                ),
                "abstract_ready_count": preview_abstract_lists.get(
                    "ready_count", 0
                ),
                "abstract_blocked_count": preview_abstract_lists.get(
                    "blocked_count", 0
                ),
                "abstract_skipped_count": preview_abstract_lists.get(
                    "skipped_count", 0
                ),
                "abstract_ready_for_future_submit_count":
                    preview_abstract_lists.get(
                        "ready_for_future_submit_count", 0
                    ),
                "abstract_bind_target_count": preview_abstract_lists.get(
                    "bind_target_count", 0
                ),
                "abstract_bind_resource_count": preview_abstract_lists.get(
                    "bind_resource_count", 0
                ),
                "abstract_barrier_count": preview_abstract_lists.get(
                    "barrier_count", 0
                ),
                "abstract_command_count": preview_abstract_lists.get(
                    "command_count", 0
                ),
                "abstract_role_excluded_count": preview_abstract_lists.get(
                    "role_excluded_count", 0
                ),
                "abstract_missing_upload_handle_count":
                    preview_abstract_lists.get(
                        "missing_upload_handle_count", 0
                    ),
                "abstract_barrier_required_count": preview_abstract_lists.get(
                    "barrier_required_count", 0
                ),
                "abstract_readback_risk_count": preview_abstract_lists.get(
                    "readback_risk_count", 0
                ),
                "abstract_capability_blocker_count":
                    preview_abstract_lists.get("capability_blocker_count", 0),
                "abstract_resource_contract_blocker_count":
                    preview_abstract_lists.get(
                        "resource_contract_blocker_count", 0
                    ),
                "abstract_list_overflow": preview_abstract_lists.get(
                    "list_overflow", False
                ),
                "abstract_packet_overflow": preview_abstract_lists.get(
                    "packet_overflow", False
                ),
                "command_list_split_segment_count":
                    preview_command_list_splits.get("segment_count", 0),
                "command_list_split_ready_count":
                    preview_command_list_splits.get("ready_count", 0),
                "command_list_split_blocked_count":
                    preview_command_list_splits.get("blocked_count", 0),
                "command_list_split_skipped_count":
                    preview_command_list_splits.get("skipped_count", 0),
                "command_list_split_ready_for_future_submit_count":
                    preview_command_list_splits.get(
                        "ready_for_future_submit_count", 0
                    ),
                "command_list_split_split_count":
                    preview_command_list_splits.get("split_count", 0),
                "command_list_split_continuation_count":
                    preview_command_list_splits.get("continuation_count", 0),
                "command_list_split_rebind_target_count":
                    preview_command_list_splits.get("rebind_target_count", 0),
                "command_list_split_rebind_resources_count":
                    preview_command_list_splits.get(
                        "rebind_resources_count", 0
                    ),
                "command_list_split_packet_capacity_count":
                    preview_command_list_splits.get(
                        "packet_capacity_split_count", 0
                    ),
                "command_list_split_invalid_policy_count":
                    preview_command_list_splits.get("invalid_policy_count", 0),
                "command_list_split_source_overflow_count":
                    preview_command_list_splits.get("source_overflow_count", 0),
                "command_list_split_segment_capacity_overflow_count":
                    preview_command_list_splits.get(
                        "segment_capacity_overflow_count", 0
                    ),
                "command_list_split_segment_overflow":
                    preview_command_list_splits.get("segment_overflow", False),
                "encode_adapter_item_count": preview_encode_adapter.get(
                    "item_count", 0
                ),
                "encode_adapter_accepted_count": preview_encode_adapter.get(
                    "accepted_count", 0
                ),
                "encode_adapter_blocked_count": preview_encode_adapter.get(
                    "blocked_count", 0
                ),
                "encode_adapter_skipped_count": preview_encode_adapter.get(
                    "skipped_count", 0
                ),
                "encode_adapter_ready_for_future_submit_count":
                    preview_encode_adapter.get(
                        "ready_for_future_submit_count", 0
                    ),
                "encode_adapter_continuation_count":
                    preview_encode_adapter.get("continuation_count", 0),
                "encode_adapter_rebind_target_count":
                    preview_encode_adapter.get("rebind_target_count", 0),
                "encode_adapter_rebind_resources_count":
                    preview_encode_adapter.get("rebind_resources_count", 0),
                "encode_adapter_estimated_packet_count":
                    preview_encode_adapter.get("estimated_packet_count", 0),
                "encode_adapter_estimated_packet_bytes":
                    preview_encode_adapter.get("estimated_packet_bytes", 0),
                "encode_adapter_source_blocked_count":
                    preview_encode_adapter.get("source_blocked_count", 0),
                "encode_adapter_source_skipped_count":
                    preview_encode_adapter.get("source_skipped_count", 0),
                "encode_adapter_missing_callback_count":
                    preview_encode_adapter.get("missing_callback_count", 0),
                "encode_adapter_adapter_rejected_count":
                    preview_encode_adapter.get("adapter_rejected_count", 0),
                "encode_adapter_unsupported_packet_count":
                    preview_encode_adapter.get("unsupported_packet_count", 0),
                "encode_adapter_command_list_unavailable_count":
                    preview_encode_adapter.get(
                        "command_list_unavailable_count", 0
                    ),
                "encode_adapter_source_overflow_count":
                    preview_encode_adapter.get("source_overflow_count", 0),
                "encode_adapter_report_capacity_overflow_count":
                    preview_encode_adapter.get(
                        "report_capacity_overflow_count", 0
                    ),
                "encode_adapter_report_overflow":
                    preview_encode_adapter.get("report_overflow", False),
                "fallback_placement_count": preview_fallback_placement.get(
                    "placement_count", 0
                ),
                "fallback_placement_ordered_direct_count":
                    preview_fallback_placement.get("ordered_direct_count", 0),
                "fallback_placement_independent_prerender_count":
                    preview_fallback_placement.get(
                        "independent_prerender_count", 0
                    ),
                "fallback_placement_bridged_prerender_count":
                    preview_fallback_placement.get(
                        "bridged_prerender_count", 0
                    ),
                "fallback_placement_cache_reuse_candidate_count":
                    preview_fallback_placement.get(
                        "cache_reuse_candidate_count", 0
                    ),
                "fallback_placement_blocked_count":
                    preview_fallback_placement.get("blocked_count", 0),
                "fallback_placement_bridgeable_count":
                    preview_fallback_placement.get("bridgeable_count", 0),
                "fallback_placement_pre_renderable_count":
                    preview_fallback_placement.get("pre_renderable_count", 0),
                "fallback_placement_cacheable_count":
                    preview_fallback_placement.get("cacheable_count", 0),
                "fallback_placement_preserves_island_count":
                    preview_fallback_placement.get(
                        "preserves_island_count", 0
                    ),
                "fallback_placement_barrier_required_count":
                    preview_fallback_placement.get("barrier_required_count", 0),
                "fallback_placement_readback_required_count":
                    preview_fallback_placement.get(
                        "readback_required_count", 0
                    ),
                "fallback_placement_resource_contract_blocker_count":
                    preview_fallback_placement.get(
                        "resource_contract_blocker_count", 0
                    ),
                "fallback_placement_abstract_list_not_ready_count":
                    preview_fallback_placement.get(
                        "abstract_list_not_ready_count", 0
                    ),
                "fallback_placement_overflow":
                    preview_fallback_placement.get(
                        "placement_overflow", False
                    ),
                "fallback_placement_source_plan_overflow":
                    preview_fallback_placement.get(
                        "source_plan_overflow", False
                    ),
                "fallback_workspace_budget_item_count":
                    preview_fallback_workspace_budget.get("item_count", 0),
                "fallback_workspace_budget_fit_count":
                    preview_fallback_workspace_budget.get("fit_count", 0),
                "fallback_workspace_budget_blocked_count":
                    preview_fallback_workspace_budget.get("blocked_count", 0),
                "fallback_workspace_budget_skipped_count":
                    preview_fallback_workspace_budget.get("skipped_count", 0),
                "fallback_workspace_budget_over_budget_count":
                    preview_fallback_workspace_budget.get(
                        "over_budget_count", 0
                    ),
                "fallback_workspace_budget_bridgeable_count":
                    preview_fallback_workspace_budget.get(
                        "bridgeable_count", 0
                    ),
                "fallback_workspace_budget_pre_renderable_count":
                    preview_fallback_workspace_budget.get(
                        "pre_renderable_count", 0
                    ),
                "fallback_workspace_budget_cacheable_count":
                    preview_fallback_workspace_budget.get("cacheable_count", 0),
                "fallback_workspace_budget_preserves_island_count":
                    preview_fallback_workspace_budget.get(
                        "preserves_island_count", 0
                    ),
                "fallback_workspace_budget_temporary_bytes":
                    preview_fallback_workspace_budget.get(
                        "estimated_temporary_bytes", 0
                    ),
                "fallback_workspace_budget_synthetic_composite_count":
                    preview_fallback_workspace_budget.get(
                        "synthetic_composite_count", 0
                    ),
                "fallback_workspace_budget_placement_blocked_count":
                    preview_fallback_workspace_budget.get(
                        "placement_blocked_count", 0
                    ),
                "fallback_workspace_budget_temporary_over_budget_count":
                    preview_fallback_workspace_budget.get(
                        "temporary_bytes_over_budget_count", 0
                    ),
                "fallback_workspace_budget_composite_over_budget_count":
                    preview_fallback_workspace_budget.get(
                        "synthetic_composite_over_budget_count", 0
                    ),
                "fallback_workspace_budget_report_overflow":
                    preview_fallback_workspace_budget.get(
                        "report_overflow", False
                    ),
                "cost_policy_readiness_overflow": preview_cost_policy.get(
                    "readiness_overflow", False
                ),
                "cost_policy_requirement_overflow": preview_cost_policy.get(
                    "requirement_overflow", False
                ),
                "cost_policy_chain_overflow": preview_cost_policy.get(
                    "chain_overflow", False
                ),
                "cost_policy_source_plan_overflow": preview_cost_policy.get(
                    "source_plan_overflow", False
                ),
                "candidate_native_island_count": native_island_count
                if candidate_for_hardware
                else 0,
                "diagnostic_native_island_count": native_island_count
                if records_diagnostics and not candidate_for_hardware
                else 0,
                "chain_overflow": preview_chains.get(
                    "chain_overflow", False
                ),
                "island_overflow": preview_islands.get(
                    "island_overflow", False
                ),
            }
        )
    selected_execution = normalized.get("selected_execution_manifest", {})
    selected_execution_blockers: dict[str, int] = {}
    if isinstance(selected_execution, dict):
        for unit in selected_execution.get("execution_units", []):
            if not isinstance(unit, dict):
                continue
            for blocker in unit.get("blockers", []):
                blocker_name = str(blocker)
                selected_execution_blockers[blocker_name] = (
                    selected_execution_blockers.get(blocker_name, 0) + 1
                )
    selected_workspace_budget_summary = (
        selected_execution.get("workspace_budget_summary", {})
        if isinstance(selected_execution, dict)
        else {}
    )
    if not isinstance(selected_workspace_budget_summary, dict):
        selected_workspace_budget_summary = {}
    selected_execution_summary = {
        "version": selected_execution.get("version", 0)
        if isinstance(selected_execution, dict)
        else 0,
        "policy": selected_execution.get("policy")
        if isinstance(selected_execution, dict)
        else None,
        "status": selected_execution.get("status")
        if isinstance(selected_execution, dict)
        else None,
        "selected_role": selected_execution.get("selected_role")
        if isinstance(selected_execution, dict)
        else None,
        "selected_preview_index": selected_execution.get(
            "selected_preview_index", -1
        )
        if isinstance(selected_execution, dict)
        else -1,
        "primary_reason": selected_execution.get("primary_reason")
        if isinstance(selected_execution, dict)
        else None,
        "has_ready_abstract_lists": selected_execution.get(
            "has_ready_abstract_lists", False
        )
        if isinstance(selected_execution, dict)
        else False,
        "selected_real_submit_count": int(
            bool(
                selected_execution.get("selected_real_submit", False)
                if isinstance(selected_execution, dict)
                else False
            )
        ),
        "selected_preview_error_count": int(
            bool(
                selected_execution.get("selected_preview_error", False)
                if isinstance(selected_execution, dict)
                else False
            )
        ),
        "selected_preview_overflow_count": int(
            bool(
                selected_execution.get("selected_preview_overflow", False)
                if isinstance(selected_execution, dict)
                else False
            )
        ),
        "execution_unit_count": selected_execution.get(
            "execution_unit_count", 0
        )
        if isinstance(selected_execution, dict)
        else 0,
        "accepted_count": selected_execution.get("accepted_count", 0)
        if isinstance(selected_execution, dict)
        else 0,
        "blocked_count": selected_execution.get("blocked_count", 0)
        if isinstance(selected_execution, dict)
        else 0,
        "skipped_count": selected_execution.get("skipped_count", 0)
        if isinstance(selected_execution, dict)
        else 0,
        "ready_for_future_submit_count": selected_execution.get(
            "ready_for_future_submit_count", 0
        )
        if isinstance(selected_execution, dict)
        else 0,
        "estimated_packet_count": selected_execution.get(
            "estimated_packet_count", 0
        )
        if isinstance(selected_execution, dict)
        else 0,
        "estimated_packet_bytes": selected_execution.get(
            "estimated_packet_bytes", 0
        )
        if isinstance(selected_execution, dict)
        else 0,
        "fallback_placement_count": selected_execution.get(
            "fallback_placement_count", 0
        )
        if isinstance(selected_execution, dict)
        else 0,
        "workspace_budget_summary": {
            key: (
                bool(selected_workspace_budget_summary.get(key, False))
                if expected_type is bool
                else int(selected_workspace_budget_summary.get(key, 0) or 0)
            )
            for key, expected_type in (
                DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_WORKSPACE_BUDGET_SUMMARY.items()
            )
        },
        "unit_blocker_counts": dict(sorted(selected_execution_blockers.items())),
    }
    return {
        "name": scene["name"],
        "profile": scene["profile"],
        "target": normalized.get("target"),
        "normalized_sha256": normalized_sha256,
        "plan": {
            "pass_count": plan.get("pass_count"),
            "backend_kind": plan.get("backend_kind"),
            "cost": plan.get("cost"),
            "stats": plan.get("stats", {}),
            "graph_stats": plan.get("graph_stats") or {},
        },
        "schedule": schedule_summary,
        "chains": chain_summary,
        "islands": island_summary,
        "chain_readiness": readiness_summary,
        "resource_requirements": requirement_summary,
        "island_resource_contracts": island_contract_summary,
        "capability_rules": capability_rule_summary,
        "cost_policy": cost_policy_summary,
        "dry_run_encode": dry_run_summary,
        "abstract_command_lists": abstract_list_summary,
        "command_list_splits": command_list_split_summary,
        "encode_adapter": encode_adapter_summary,
        "fallback_placement": fallback_placement_summary,
        "fallback_workspace_budget": fallback_workspace_budget_summary,
        "selected_execution_manifest": selected_execution_summary,
        "backend_previews": backend_preview_summary,
        "event_count": len(events),
        "event_kind_counts": dict(sorted(event_kind_counts.items())),
        "flag_counts": dict(sorted(flag_counts.items())),
    }


def _add_numeric_totals(totals: dict, values: dict) -> None:
    for key, value in values.items():
        if isinstance(value, bool):
            continue
        if isinstance(value, (int, float)):
            totals[key] = totals.get(key, 0) + value


def _has_overflow_values(values: dict) -> bool:
    return any(
        key.endswith("_overflow") and value is True
        for key, value in values.items()
    )


def _per_1000(numerator: int, denominator: int) -> int:
    if denominator <= 0:
        return 0
    return (int(numerator) * 1000) // int(denominator)


def _scorecard_inclusion_class(role: str, semantics: dict) -> str:
    if bool(semantics.get("candidate_for_hardware_island", False)):
        return "hardware_candidate_scaffold"
    if role == "soft" or bool(semantics.get("draws_pixels", False)):
        return "software_oracle_baseline"
    if role == "trace" or bool(semantics.get("records_diagnostics", False)):
        return "diagnostics_recorder_baseline"
    return "excluded_baseline"


def _scorecard_blockers(totals: dict[str, int]) -> list[dict[str, int]]:
    blocker_counts = {
        "software_fallback": int(totals.get("software_fallback_count", 0) or 0),
        "unsupported": int(totals.get("unsupported_count", 0) or 0),
        "needs_barrier": int(totals.get("needs_barrier_count", 0) or 0),
        "needs_upload_handle": int(
            totals.get("needs_upload_handle_count", 0) or 0
        ),
        "readback_risk": int(totals.get("readback_risk_count", 0) or 0),
        "capability_op_unsupported": int(
            totals.get("capability_op_unsupported_count", 0) or 0
        ),
        "capability_state_not_encodable": int(
            totals.get("capability_state_not_encodable_count", 0) or 0
        ),
        "capability_resource_not_encodable": int(
            totals.get("capability_resource_not_encodable_count", 0) or 0
        ),
        "capability_3d_state_unsupported": int(
            totals.get("capability_three_d_state_unsupported_count", 0) or 0
        ),
        "capability_material_unsupported": int(
            totals.get("capability_material_unsupported_count", 0) or 0
        ),
        "capability_vertex_layout_unsupported": int(
            totals.get("capability_vertex_layout_unsupported_count", 0) or 0
        ),
        "cost_policy_missing_upload_handle": int(
            totals.get("cost_policy_missing_upload_handle_count", 0) or 0
        ),
        "cost_policy_barrier_required": int(
            totals.get("cost_policy_barrier_required_count", 0) or 0
        ),
        "cost_policy_readback_risk": int(
            totals.get("cost_policy_readback_risk_count", 0) or 0
        ),
        "cost_policy_fallback_bridge_required": int(
            totals.get("cost_policy_fallback_bridge_required_count", 0) or 0
        ),
        "cost_policy_command_capacity": int(
            totals.get("cost_policy_cost_command_capacity_count", 0) or 0
        ),
        "dry_run_missing_upload_handle": int(
            totals.get("dry_run_missing_upload_handle_count", 0) or 0
        ),
        "dry_run_barrier_required": int(
            totals.get("dry_run_barrier_required_count", 0) or 0
        ),
        "dry_run_readback_risk": int(
            totals.get("dry_run_readback_risk_count", 0) or 0
        ),
        "dry_run_capability_blocker": int(
            totals.get("dry_run_capability_blocker_count", 0) or 0
        ),
        "abstract_missing_upload_handle": int(
            totals.get("abstract_missing_upload_handle_count", 0) or 0
        ),
        "abstract_barrier_required": int(
            totals.get("abstract_barrier_required_count", 0) or 0
        ),
        "abstract_readback_risk": int(
            totals.get("abstract_readback_risk_count", 0) or 0
        ),
        "abstract_capability_blocker": int(
            totals.get("abstract_capability_blocker_count", 0) or 0
        ),
        "abstract_resource_contract_blocker": int(
            totals.get("abstract_resource_contract_blocker_count", 0) or 0
        ),
        "encode_adapter_source_blocked": int(
            totals.get("encode_adapter_source_blocked_count", 0) or 0
        ),
        "encode_adapter_source_skipped": int(
            totals.get("encode_adapter_source_skipped_count", 0) or 0
        ),
        "encode_adapter_missing_callback": int(
            totals.get("encode_adapter_missing_callback_count", 0) or 0
        ),
        "encode_adapter_rejected": int(
            totals.get("encode_adapter_adapter_rejected_count", 0) or 0
        ),
        "encode_adapter_unsupported_packet": int(
            totals.get("encode_adapter_unsupported_packet_count", 0) or 0
        ),
        "encode_adapter_unavailable": int(
            totals.get("encode_adapter_command_list_unavailable_count", 0)
            or 0
        ),
        "fallback_placement_barrier_required": int(
            totals.get("fallback_placement_barrier_required_count", 0) or 0
        ),
        "fallback_placement_readback_required": int(
            totals.get("fallback_placement_readback_required_count", 0) or 0
        ),
        "fallback_placement_resource_contract_blocker": int(
            totals.get(
                "fallback_placement_resource_contract_blocker_count", 0
            )
            or 0
        ),
        "fallback_placement_abstract_list_not_ready": int(
            totals.get("fallback_placement_abstract_list_not_ready_count", 0)
            or 0
        ),
        "island_contract_upload_handle": int(
            totals.get("island_contract_upload_handle_count", 0) or 0
        ),
        "island_contract_barrier": int(
            totals.get("island_contract_barrier_count", 0) or 0
        ),
        "island_contract_readback_risk": int(
            totals.get("island_contract_readback_risk_count", 0) or 0
        ),
    }
    readiness_items = int(totals.get("readiness_item_count", 0) or 0)
    return [
        {
            "kind": kind,
            "count": count,
            "per_1000_readiness_items": _per_1000(count, readiness_items),
        }
        for kind, count in sorted(
            blocker_counts.items(), key=lambda item: (-item[1], item[0])
        )
        if count > 0
    ]


BACKEND_SELECTION_CANDIDATE_ROLES = ("blitter2d", "nemap")
BACKEND_SELECTION_BASELINE_ROLES = ("soft", "trace")
BACKEND_SELECTION_TIE_ORDER = {"nemap": 0, "blitter2d": 1}


BACKEND_SELECTION_OVERFLOW_FIELDS = (
    "chain_overflow",
    "island_overflow",
    "resource_requirement_overflow",
    "island_contract_overflow",
    "island_contract_requirement_overflow",
    "capability_rule_overflow",
    "cost_policy_decision_overflow",
    "cost_policy_readiness_overflow",
    "cost_policy_requirement_overflow",
    "cost_policy_chain_overflow",
    "cost_policy_source_plan_overflow",
    "dry_run_item_overflow",
    "abstract_list_overflow",
    "abstract_packet_overflow",
    "fallback_placement_overflow",
    "fallback_placement_source_plan_overflow",
)


# 中文：候选选择只看这些原始整数指标；当前阶段禁止加权评分，避免在没有
# 真实硬件目标时伪造性能排序。
# EN: Candidate selection uses only these raw integer metrics. This stage
# forbids weighted scores so we do not invent performance rankings before a
# concrete hardware target exists.
BACKEND_SELECTION_METRIC_FIELDS = (
    "abstract_ready_for_future_submit_count",
    "abstract_ready_count",
    "abstract_blocked_count",
    "abstract_packet_count",
    "dry_run_encoded_count",
    "dry_run_blocked_count",
    "dry_run_skipped_count",
    "cost_policy_accepted_count",
    "candidate_submit_count",
    "candidate_native_island_count",
    "native_island_count",
    "chain_count",
    "real_submit_count",
    "fallback_placement_count",
    "fallback_placement_bridged_prerender_count",
    "fallback_placement_bridgeable_count",
    "fallback_placement_pre_renderable_count",
    "fallback_placement_cacheable_count",
    "fallback_placement_blocked_count",
)


def _selection_preview_has_overflow(preview: dict) -> bool:
    return any(bool(preview.get(field, False)) for field in BACKEND_SELECTION_OVERFLOW_FIELDS)


def _selection_role_reason(preview: dict) -> str:
    # 中文：先排除角色语义和错误/overflow，再看是否有 ready abstract list。
    # 这保持 soft/trace 永远不能被选成硬件候选。
    # EN: Exclude role semantics and errors/overflows before readiness checks.
    # This keeps soft/trace from ever becoming hardware candidates.
    role = str(preview.get("role", ""))
    if role not in BACKEND_SELECTION_CANDIDATE_ROLES:
        return "role_excluded"
    if not bool(preview.get("ok", False)):
        return "preview_error"
    if bool(preview.get("real_submit", False)):
        return "real_submit_enabled"
    if _selection_preview_has_overflow(preview):
        return "preview_overflow"
    if not bool(preview.get("candidate_for_hardware_island", False)):
        return "not_hardware_candidate"
    if int(preview.get("abstract_ready_for_future_submit_count", 0) or 0) <= 0:
        return "no_ready_abstract_list"
    return "selectable"


def _selection_candidate_metrics(preview: dict) -> dict:
    metrics = {
        field: int(preview.get(field, 0) or 0)
        for field in BACKEND_SELECTION_METRIC_FIELDS
    }
    metrics["preview_overflow"] = _selection_preview_has_overflow(preview)
    metrics["ok"] = bool(preview.get("ok", False))
    metrics["real_submit"] = bool(preview.get("real_submit", False))
    metrics["candidate_for_hardware_island"] = bool(
        preview.get("candidate_for_hardware_island", False)
    )
    return metrics


def _selection_candidate_row(preview: dict) -> dict:
    reason = _selection_role_reason(preview)
    return {
        "role": preview.get("role"),
        "role_class": preview.get("role_class"),
        "inclusion_class": _scorecard_inclusion_class(
            str(preview.get("role", "")), preview
        ),
        "selectable": reason == "selectable",
        "reason": reason,
        "metrics": _selection_candidate_metrics(preview),
    }


def _selection_sort_key(row: dict) -> tuple[int, int, int, int, int]:
    # 中文：确定性 tie-break：ready list 多者优先，其次 dry-run encoded，
    # 再按 blocker/packet 压力小者优先，最后固定 nemap > blitter2d。
    # EN: Deterministic tie-break: more ready lists, then dry-run encoded,
    # lower blocker/packet pressure, then stable nemap-over-blitter2d order.
    metrics = row.get("metrics", {})
    role = str(row.get("role", ""))
    return (
        -int(metrics.get("abstract_ready_for_future_submit_count", 0) or 0),
        -int(metrics.get("dry_run_encoded_count", 0) or 0),
        int(metrics.get("abstract_blocked_count", 0) or 0),
        int(metrics.get("abstract_packet_count", 0) or 0),
        BACKEND_SELECTION_TIE_ORDER.get(role, 99),
    )


def _selection_blocked_reason(candidate_rows: list[dict]) -> str:
    priority = (
        "preview_error",
        "real_submit_enabled",
        "preview_overflow",
        "not_hardware_candidate",
        "no_ready_abstract_list",
    )
    reasons = {str(row.get("reason")) for row in candidate_rows}
    for reason in priority:
        if reason in reasons:
            return reason
    return "no_selectable_candidate"


def _raw_preview_has_selection_overflow(preview: dict) -> bool:
    # 中文：任何上游 scaffold overflow 都会阻止候选选择；selection 不尝试
    # 在不完整诊断上猜测可执行性。
    # EN: Any upstream scaffold overflow blocks selection; selection does not
    # infer executability from incomplete diagnostics.
    chains = preview.get("chains", {})
    islands = preview.get("islands", {})
    requirements = preview.get("resource_requirements", {})
    island_contracts = preview.get("island_resource_contracts", {})
    capability_rules = preview.get("capability_rules", {})
    cost_policy = preview.get("cost_policy", {})
    dry_run = preview.get("dry_run_encode", {})
    abstract_lists = preview.get("abstract_command_lists", {})
    fallback_placement = preview.get("fallback_placement", {})
    return any(
        bool(value)
        for value in (
            chains.get("chain_overflow", False),
            islands.get("island_overflow", False),
            requirements.get("requirement_overflow", False),
            island_contracts.get("contract_overflow", False),
            island_contracts.get("requirement_overflow", False),
            capability_rules.get("rule_overflow", False),
            cost_policy.get("decision_overflow", False),
            cost_policy.get("readiness_overflow", False),
            cost_policy.get("requirement_overflow", False),
            cost_policy.get("chain_overflow", False),
            cost_policy.get("source_plan_overflow", False),
            dry_run.get("item_overflow", False),
            abstract_lists.get("list_overflow", False),
            abstract_lists.get("packet_overflow", False),
            fallback_placement.get("placement_overflow", False),
            fallback_placement.get("source_plan_overflow", False),
        )
    )


def _raw_selection_candidate_metrics(preview: dict) -> dict:
    candidate_for_hardware = bool(
        preview.get("candidate_for_hardware_island", False)
    )
    chains = preview.get("chains", {})
    islands = preview.get("islands", {})
    readiness = preview.get("chain_readiness", {})
    cost_policy = preview.get("cost_policy", {})
    dry_run = preview.get("dry_run_encode", {})
    abstract_lists = preview.get("abstract_command_lists", {})
    fallback_placement = preview.get("fallback_placement", {})
    return {
        "abstract_ready_for_future_submit_count": int(
            abstract_lists.get("ready_for_future_submit_count", 0) or 0
        ),
        "abstract_ready_count": int(abstract_lists.get("ready_count", 0) or 0),
        "abstract_blocked_count": int(
            abstract_lists.get("blocked_count", 0) or 0
        ),
        "abstract_packet_count": int(
            abstract_lists.get("packet_count", 0) or 0
        ),
        "dry_run_encoded_count": int(dry_run.get("encoded_count", 0) or 0),
        "dry_run_blocked_count": int(dry_run.get("blocked_count", 0) or 0),
        "dry_run_skipped_count": int(dry_run.get("skipped_count", 0) or 0),
        "cost_policy_accepted_count": int(
            cost_policy.get("accepted_count", 0) or 0
        ),
        "candidate_submit_count": int(
            readiness.get("submit_candidate_count", 0) or 0
        )
        if candidate_for_hardware
        else 0,
        "candidate_native_island_count": int(
            islands.get("native_island_count", 0) or 0
        )
        if candidate_for_hardware
        else 0,
        "native_island_count": int(islands.get("native_island_count", 0) or 0),
        "chain_count": int(chains.get("chain_count", 0) or 0),
        "real_submit_count": int(bool(preview.get("real_submit", False))),
        "fallback_placement_count": int(
            fallback_placement.get("placement_count", 0) or 0
        ),
        "fallback_placement_bridged_prerender_count": int(
            fallback_placement.get("bridged_prerender_count", 0) or 0
        ),
        "fallback_placement_bridgeable_count": int(
            fallback_placement.get("bridgeable_count", 0) or 0
        ),
        "fallback_placement_pre_renderable_count": int(
            fallback_placement.get("pre_renderable_count", 0) or 0
        ),
        "fallback_placement_cacheable_count": int(
            fallback_placement.get("cacheable_count", 0) or 0
        ),
        "fallback_placement_blocked_count": int(
            fallback_placement.get("blocked_count", 0) or 0
        ),
        "preview_overflow": _raw_preview_has_selection_overflow(preview),
        "ok": bool(preview.get("ok", False)),
        "real_submit": bool(preview.get("real_submit", False)),
        "candidate_for_hardware_island": candidate_for_hardware,
    }


def _raw_selection_role_reason(preview: dict) -> str:
    role = str(preview.get("role", ""))
    metrics = _raw_selection_candidate_metrics(preview)
    if role not in BACKEND_SELECTION_CANDIDATE_ROLES:
        return "role_excluded"
    if not metrics["ok"]:
        return "preview_error"
    if metrics["real_submit"]:
        return "real_submit_enabled"
    if metrics["preview_overflow"]:
        return "preview_overflow"
    if not metrics["candidate_for_hardware_island"]:
        return "not_hardware_candidate"
    if metrics["abstract_ready_for_future_submit_count"] <= 0:
        return "no_ready_abstract_list"
    return "selectable"


def _raw_selection_candidate_row(preview: dict, preview_index: int) -> dict:
    reason = _raw_selection_role_reason(preview)
    role = str(preview.get("role", ""))
    return {
        "role": role,
        "preview_index": preview_index,
        "role_class": preview.get("role_class"),
        "inclusion_class": _scorecard_inclusion_class(role, preview),
        "selectable": reason == "selectable",
        "reason": reason,
        "metrics": _raw_selection_candidate_metrics(preview),
    }


def _selected_execution_empty_resource_summary() -> dict:
    # 中文：blocked/no-candidate 场景必须输出完整零值 summary，保持 JSON schema
    # 稳定，避免消费者按 status 分支解析不同 shape。
    # EN: blocked/no-candidate scenes still emit a full zero summary, keeping
    # JSON shape stable for consumers.
    return {
        "resource_requirement_count": 0,
        "gpu_read_resource_count": 0,
        "gpu_write_target_count": 0,
        "upload_handle_count": 0,
        "resource_barrier_count": 0,
        "island_resource_contract_count": 0,
        "island_resource_requirement_count": 0,
        "island_contract_submit_precondition_satisfied_count": 0,
        "island_contract_upload_handle_count": 0,
        "island_contract_barrier_count": 0,
        "island_contract_readback_risk_count": 0,
        "abstract_list_count": 0,
        "abstract_ready_for_future_submit_count": 0,
        "command_list_split_segment_count": 0,
        "command_list_split_ready_for_future_submit_count": 0,
        "encode_adapter_item_count": 0,
        "encode_adapter_ready_for_future_submit_count": 0,
    }


def _selected_execution_resource_summary(preview: dict | None) -> dict:
    if not isinstance(preview, dict):
        return _selected_execution_empty_resource_summary()
    requirements = preview.get("resource_requirements", {})
    contracts = preview.get("island_resource_contracts", {})
    abstract_lists = preview.get("abstract_command_lists", {})
    splits = preview.get("command_list_splits", {})
    adapter = preview.get("encode_adapter", {})
    return {
        "resource_requirement_count": int(requirements.get("item_count", 0) or 0),
        "gpu_read_resource_count": int(
            requirements.get("gpu_read_resource_count", 0) or 0
        ),
        "gpu_write_target_count": int(
            requirements.get("gpu_write_target_count", 0) or 0
        ),
        "upload_handle_count": int(requirements.get("upload_handle_count", 0) or 0),
        "resource_barrier_count": int(requirements.get("barrier_count", 0) or 0),
        "island_resource_contract_count": int(
            contracts.get("contract_count", 0) or 0
        ),
        "island_resource_requirement_count": int(
            contracts.get("requirement_count", 0) or 0
        ),
        "island_contract_submit_precondition_satisfied_count": int(
            contracts.get("submit_precondition_satisfied_count", 0) or 0
        ),
        "island_contract_upload_handle_count": int(
            contracts.get("upload_handle_count", 0) or 0
        ),
        "island_contract_barrier_count": int(
            contracts.get("barrier_count", 0) or 0
        ),
        "island_contract_readback_risk_count": int(
            contracts.get("readback_risk_count", 0) or 0
        ),
        "abstract_list_count": int(abstract_lists.get("list_count", 0) or 0),
        "abstract_ready_for_future_submit_count": int(
            abstract_lists.get("ready_for_future_submit_count", 0) or 0
        ),
        "command_list_split_segment_count": int(
            splits.get("segment_count", 0) or 0
        ),
        "command_list_split_ready_for_future_submit_count": int(
            splits.get("ready_for_future_submit_count", 0) or 0
        ),
        "encode_adapter_item_count": int(adapter.get("item_count", 0) or 0),
        "encode_adapter_ready_for_future_submit_count": int(
            adapter.get("ready_for_future_submit_count", 0) or 0
        ),
    }


def _selected_execution_empty_fallback_summary() -> dict:
    return {
        "placement_count": 0,
        "ordered_direct_count": 0,
        "independent_prerender_count": 0,
        "bridged_prerender_count": 0,
        "cache_reuse_candidate_count": 0,
        "blocked_count": 0,
        "bridgeable_count": 0,
        "pre_renderable_count": 0,
        "cacheable_count": 0,
        "preserves_island_count": 0,
        "estimated_temporary_bytes": 0,
        "synthetic_composite_count": 0,
    }


def _selected_execution_fallback_summary(preview: dict | None) -> dict:
    if not isinstance(preview, dict):
        return _selected_execution_empty_fallback_summary()
    placement = preview.get("fallback_placement", {})
    summary = _selected_execution_empty_fallback_summary()
    for key in summary:
        summary[key] = int(placement.get(key, 0) or 0)
    return summary


def _selected_execution_empty_workspace_budget_summary() -> dict:
    return {
        "item_count": 0,
        "fit_count": 0,
        "blocked_count": 0,
        "skipped_count": 0,
        "over_budget_count": 0,
        "bridgeable_count": 0,
        "pre_renderable_count": 0,
        "cacheable_count": 0,
        "preserves_island_count": 0,
        "estimated_temporary_bytes": 0,
        "synthetic_composite_count": 0,
        "placement_blocked_count": 0,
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
    }


def _selected_execution_workspace_budget_summary(preview: dict | None) -> dict:
    # 中文：这里只复制 selected role 的紧凑计数；详细 workspace item 仍留在
    # backend_previews，避免 handoff manifest 变成另一个完整诊断层。
    # EN: Copy only compact counts for the selected role. Detailed workspace
    # items stay in backend_previews so the handoff manifest remains compact.
    if not isinstance(preview, dict):
        return _selected_execution_empty_workspace_budget_summary()
    budget = preview.get("fallback_workspace_budget", {})
    summary = _selected_execution_empty_workspace_budget_summary()
    for key, expected_type in (
        DIAGNOSTIC_REQUIRED_SELECTED_EXECUTION_WORKSPACE_BUDGET_SUMMARY.items()
    ):
        if expected_type is bool:
            summary[key] = bool(budget.get(key, False))
        else:
            summary[key] = int(budget.get(key, 0) or 0)
    return summary


def build_selected_execution_manifest(previews: list[dict]) -> dict:
    # 中文：这是 per-scene 的最终 advisory handoff。它只重组已有 preview 数据，
    # 不重新规划、不选择真实 backend、不生成命令 buffer。
    # EN: This is the per-scene final advisory handoff. It only repackages
    # existing preview data; it does not replan, choose a runtime backend, or
    # emit command buffers.
    preview_by_role: dict[str, tuple[int, dict]] = {
        str(preview.get("role", "")): (index, preview)
        for index, preview in enumerate(previews)
        if isinstance(preview, dict)
    }
    candidate_rows = [
        _raw_selection_candidate_row(preview_by_role[role][1],
                                     preview_by_role[role][0])
        for role in BACKEND_SELECTION_CANDIDATE_ROLES
        if role in preview_by_role
    ]
    selectable = [row for row in candidate_rows if row["selectable"]]
    selected_preview: dict | None = None
    selected_metrics: dict | None = None
    selected_role: str | None = None
    selected_preview_index = -1
    if selectable:
        selected_row = sorted(selectable, key=_selection_sort_key)[0]
        selected_role = str(selected_row["role"])
        selected_preview_index, selected_preview = preview_by_role[selected_role]
        selected_metrics = dict(selected_row["metrics"])
        status = "selected"
        primary_reason = "ready_abstract_list"
    elif candidate_rows:
        status = "blocked"
        primary_reason = _selection_blocked_reason(candidate_rows)
    else:
        status = "no_candidate"
        primary_reason = "no_candidate_role"

    selected_adapter = (
        selected_preview.get("encode_adapter", {})
        if isinstance(selected_preview, dict)
        else {}
    )
    execution_units = []
    for unit_index, item in enumerate(selected_adapter.get("items", [])):
        # 中文：execution unit 只复制 encode-adapter row 的稳定字段；packet 详情
        # 仍通过 source list/segment 索引回查。
        # EN: Execution units copy only stable encode-adapter fields; packet
        # details remain available by following source list/segment references.
        if not isinstance(item, dict):
            continue
        unit = {
            "unit_index": unit_index,
            "source_preview_index": selected_preview_index,
            "source_role": selected_role or "",
        }
        for key in DIAGNOSTIC_REQUIRED_ENCODE_ADAPTER_ITEM:
            unit[key] = item.get(key)
        execution_units.append(unit)

    selected_fallback = (
        selected_preview.get("fallback_placement", {})
        if isinstance(selected_preview, dict)
        else {}
    )
    fallback_placements = []
    for placement_index, item in enumerate(
        selected_fallback.get("placements", [])
    ):
        if not isinstance(item, dict):
            continue
        placement = {
            "placement_index": placement_index,
            "source_preview_index": selected_preview_index,
            "source_role": selected_role or "",
        }
        for key in DIAGNOSTIC_REQUIRED_FALLBACK_PLACEMENT_ITEM:
            placement[key] = item.get(key)
        fallback_placements.append(placement)

    excluded_roles = [
        {"role": role, "preview_index": preview_by_role[role][0]}
        for role in BACKEND_SELECTION_BASELINE_ROLES
        if role in preview_by_role
    ]

    return {
        "version": 1,
        "policy": "raw_metric_selection",
        "weighted": False,
        "candidate_role_names": list(BACKEND_SELECTION_CANDIDATE_ROLES),
        "baseline_role_names": list(BACKEND_SELECTION_BASELINE_ROLES),
        "tie_break_order": ["nemap", "blitter2d"],
        "status": status,
        "selected_role": selected_role,
        "selected_preview_index": selected_preview_index,
        "primary_reason": primary_reason,
        "has_ready_abstract_lists": bool(
            selected_metrics
            and selected_metrics.get(
                "abstract_ready_for_future_submit_count", 0
            )
            > 0
        ),
        "selected_real_submit": bool(
            selected_metrics and selected_metrics.get("real_submit", False)
        ),
        "selected_preview_error": bool(
            selected_metrics and not selected_metrics.get("ok", False)
        ),
        "selected_preview_overflow": bool(
            selected_metrics and selected_metrics.get("preview_overflow", False)
        ),
        "selected_metrics": selected_metrics,
        "candidate_roles": candidate_rows,
        "excluded_roles": excluded_roles,
        "resource_summary": _selected_execution_resource_summary(
            selected_preview
        ),
        "fallback_summary": _selected_execution_fallback_summary(
            selected_preview
        ),
        "workspace_budget_summary": _selected_execution_workspace_budget_summary(
            selected_preview
        ),
        "execution_unit_count": len(execution_units),
        "accepted_count": int(selected_adapter.get("accepted_count", 0) or 0),
        "blocked_count": int(selected_adapter.get("blocked_count", 0) or 0),
        "skipped_count": int(selected_adapter.get("skipped_count", 0) or 0),
        "ready_for_future_submit_count": int(
            selected_adapter.get("ready_for_future_submit_count", 0) or 0
        ),
        "estimated_packet_count": int(
            selected_adapter.get("estimated_packet_count", 0) or 0
        ),
        "estimated_packet_bytes": int(
            selected_adapter.get("estimated_packet_bytes", 0) or 0
        ),
        "execution_units": execution_units,
        "fallback_placement_count": len(fallback_placements),
        "fallback_placements": fallback_placements,
    }


def build_backend_candidate_selection(summary_scenes: list[dict]) -> dict:
    # 中文：summary 级选择用于报告“当前最像未来硬件 handoff 的 scaffold”，
    # 不改变每个 scene 的渲染路径。
    # EN: Summary-level selection reports which scaffold best resembles a
    # future hardware handoff today; it never changes scene rendering.
    scene_rows: list[dict] = []
    status_counts: dict[str, int] = {
        "selected": 0,
        "blocked": 0,
        "no_candidate": 0,
    }
    selected_role_counts: dict[str, int] = {
        role: 0 for role in BACKEND_SELECTION_CANDIDATE_ROLES
    }
    primary_reason_counts: dict[str, int] = {}
    selected_metric_totals: dict[str, int] = {
        field: 0 for field in BACKEND_SELECTION_METRIC_FIELDS
    }
    selected_role_metric_totals: dict[str, dict[str, int]] = {
        role: {field: 0 for field in BACKEND_SELECTION_METRIC_FIELDS}
        for role in BACKEND_SELECTION_CANDIDATE_ROLES
    }
    selected_real_submit_count = 0
    selected_preview_error_count = 0
    selected_preview_overflow_count = 0
    selected_ready_abstract_list_count = 0

    for scene in summary_scenes:
        previews = [
            preview
            for preview in scene.get("backend_previews", [])
            if isinstance(preview, dict)
        ]
        preview_by_role = {
            str(preview.get("role", "")): preview for preview in previews
        }
        candidate_rows = [
            _selection_candidate_row(preview_by_role[role])
            for role in BACKEND_SELECTION_CANDIDATE_ROLES
            if role in preview_by_role
        ]
        selectable = [row for row in candidate_rows if row.get("selectable")]

        selected_role = None
        selected_metrics = None
        if selectable:
            selected = sorted(selectable, key=_selection_sort_key)[0]
            selected_role = str(selected["role"])
            selected_metrics = dict(selected["metrics"])
            status = "selected"
            primary_reason = "ready_abstract_list"
            selected_role_counts[selected_role] += 1
            selected_ready_abstract_list_count += int(
                selected_metrics.get("abstract_ready_for_future_submit_count", 0)
                or 0
            )
            selected_real_submit_count += int(
                bool(selected_metrics.get("real_submit", False))
            )
            selected_preview_error_count += int(
                not bool(selected_metrics.get("ok", False))
            )
            selected_preview_overflow_count += int(
                bool(selected_metrics.get("preview_overflow", False))
            )
            for field in BACKEND_SELECTION_METRIC_FIELDS:
                value = int(selected_metrics.get(field, 0) or 0)
                selected_metric_totals[field] += value
                selected_role_metric_totals[selected_role][field] += value
        elif candidate_rows:
            status = "blocked"
            primary_reason = _selection_blocked_reason(candidate_rows)
        else:
            status = "no_candidate"
            primary_reason = "no_candidate_role"

        status_counts[status] += 1
        primary_reason_counts[primary_reason] = (
            primary_reason_counts.get(primary_reason, 0) + 1
        )

        scene_rows.append(
            {
                "scene": scene.get("name"),
                "profile": scene.get("profile"),
                "status": status,
                "selected_role": selected_role,
                "primary_reason": primary_reason,
                "has_ready_abstract_lists": bool(
                    selected_metrics
                    and int(
                        selected_metrics.get(
                            "abstract_ready_for_future_submit_count", 0
                        )
                        or 0
                    )
                    > 0
                ),
                "selected_metrics": selected_metrics,
                "candidate_roles": candidate_rows,
                "excluded_roles": [
                    role
                    for role in BACKEND_SELECTION_BASELINE_ROLES
                    if role in preview_by_role
                ],
            }
        )

    return {
        "version": 1,
        "policy": "raw_metric_selection",
        "weighted": False,
        "scene_count": len(summary_scenes),
        "candidate_roles": list(BACKEND_SELECTION_CANDIDATE_ROLES),
        "baseline_roles": list(BACKEND_SELECTION_BASELINE_ROLES),
        "tie_break_order": ["nemap", "blitter2d"],
        "status_counts": dict(sorted(status_counts.items())),
        "selected_role_counts": dict(sorted(selected_role_counts.items())),
        "primary_reason_counts": dict(sorted(primary_reason_counts.items())),
        "selected_scene_count": status_counts["selected"],
        "blocked_scene_count": status_counts["blocked"],
        "no_candidate_scene_count": status_counts["no_candidate"],
        "selected_ready_abstract_list_count": selected_ready_abstract_list_count,
        "selected_real_submit_count": selected_real_submit_count,
        "selected_preview_error_count": selected_preview_error_count,
        "selected_preview_overflow_count": selected_preview_overflow_count,
        "selected_metric_totals": dict(sorted(selected_metric_totals.items())),
        "selected_role_metric_totals": {
            role: dict(sorted(totals.items()))
            for role, totals in sorted(selected_role_metric_totals.items())
        },
        "scene_rows": scene_rows,
    }


def build_backend_candidate_scorecard(
    scene_count: int,
    role_totals_by_name: dict[str, dict[str, int]],
    role_semantics_by_name: dict[str, dict],
    preview_error_scenes: list[str],
    preview_overflow_scenes: list[str],
    preview_real_submit_scenes: list[str],
) -> dict:
    rows = []
    candidate_roles: list[str] = []
    baseline_roles: list[str] = []

    for role in sorted(role_totals_by_name):
        totals = role_totals_by_name[role]
        semantics = role_semantics_by_name.get(role, {})
        inclusion_class = _scorecard_inclusion_class(role, semantics)
        included = inclusion_class == "hardware_candidate_scaffold"
        if included:
            candidate_roles.append(role)
        else:
            baseline_roles.append(role)

        preview_count = int(totals.get("preview_count", 0) or 0)
        chain_count = int(totals.get("chain_count", 0) or 0)
        island_count = int(totals.get("island_count", 0) or 0)
        readiness_items = int(totals.get("readiness_item_count", 0) or 0)
        native_hardware_count = int(
            totals.get("native_hardware_count", 0) or 0
        )
        native_island_count = int(totals.get("native_island_count", 0) or 0)
        submit_candidate_count = int(
            totals.get("submit_candidate_count", 0) or 0
        )
        software_fallback_count = int(
            totals.get("software_fallback_count", 0) or 0
        )
        unsupported_count = int(totals.get("unsupported_count", 0) or 0)
        needs_barrier_count = int(
            totals.get("needs_barrier_count", 0) or 0
        )
        needs_upload_handle_count = int(
            totals.get("needs_upload_handle_count", 0) or 0
        )
        readback_risk_count = int(totals.get("readback_risk_count", 0) or 0)
        resource_requirement_count = int(
            totals.get("resource_requirement_count", 0) or 0
        )
        island_contract_count = int(
            totals.get("island_resource_contract_count", 0) or 0
        )
        upload_handle_count = int(totals.get("upload_handle_count", 0) or 0)
        capability_rule_count = int(
            totals.get("capability_rule_count", 0) or 0
        )
        capability_native_supported_count = int(
            totals.get("capability_native_supported_count", 0) or 0
        )
        cost_policy_decision_count = int(
            totals.get("cost_policy_decision_count", 0) or 0
        )
        cost_policy_accepted_count = int(
            totals.get("cost_policy_accepted_count", 0) or 0
        )
        dry_run_item_count = int(totals.get("dry_run_item_count", 0) or 0)
        dry_run_encoded_count = int(
            totals.get("dry_run_encoded_count", 0) or 0
        )
        abstract_list_count = int(totals.get("abstract_list_count", 0) or 0)
        abstract_ready_count = int(totals.get("abstract_ready_count", 0) or 0)
        abstract_packet_count = int(
            totals.get("abstract_packet_count", 0) or 0
        )
        split_segment_count = int(
            totals.get("command_list_split_segment_count", 0) or 0
        )
        split_ready_count = int(
            totals.get("command_list_split_ready_count", 0) or 0
        )
        encode_adapter_item_count = int(
            totals.get("encode_adapter_item_count", 0) or 0
        )
        encode_adapter_accepted_count = int(
            totals.get("encode_adapter_accepted_count", 0) or 0
        )

        rows.append(
            {
                "role": role,
                "role_class": semantics.get("role_class"),
                "inclusion_class": inclusion_class,
                "included_in_hardware_candidate_score": included,
                "draws_pixels": bool(semantics.get("draws_pixels", False)),
                "encodes_commands": bool(
                    semantics.get("encodes_commands", False)
                ),
                "records_diagnostics": bool(
                    semantics.get("records_diagnostics", False)
                ),
                "candidate_for_hardware_island": bool(
                    semantics.get("candidate_for_hardware_island", False)
                ),
                "preview_count": preview_count,
                "ok_count": int(totals.get("ok_count", 0) or 0),
                "graph_count": int(totals.get("graph_count", 0) or 0),
                "real_submit_count": int(
                    totals.get("real_submit_count", 0) or 0
                ),
                "pass_count": int(totals.get("pass_count", 0) or 0),
                "chain_count": chain_count,
                "native_hardware_count": native_hardware_count,
                "candidate_native_hardware_count": int(
                    totals.get("candidate_native_hardware_count", 0) or 0
                ),
                "diagnostic_native_hardware_count": int(
                    totals.get("diagnostic_native_hardware_count", 0) or 0
                ),
                "software_fallback_count": software_fallback_count,
                "software_op_count": int(
                    totals.get("software_op_count", 0) or 0
                ),
                "unsupported_count": unsupported_count,
                "island_count": island_count,
                "native_island_count": native_island_count,
                "candidate_native_island_count": int(
                    totals.get("candidate_native_island_count", 0) or 0
                ),
                "diagnostic_native_island_count": int(
                    totals.get("diagnostic_native_island_count", 0) or 0
                ),
                "bridged_island_count": int(
                    totals.get("bridged_island_count", 0) or 0
                ),
                "readiness_item_count": readiness_items,
                "submit_candidate_count": submit_candidate_count,
                "candidate_submit_count": int(
                    totals.get("candidate_submit_count", 0) or 0
                ),
                "diagnostic_submit_count": int(
                    totals.get("diagnostic_submit_count", 0) or 0
                ),
                "needs_upload_handle_count": needs_upload_handle_count,
                "needs_barrier_count": needs_barrier_count,
                "readback_risk_count": readback_risk_count,
                "resource_requirement_count": resource_requirement_count,
                "gpu_read_resource_count": int(
                    totals.get("gpu_read_resource_count", 0) or 0
                ),
                "gpu_write_target_count": int(
                    totals.get("gpu_write_target_count", 0) or 0
                ),
                "upload_handle_count": upload_handle_count,
                "resource_barrier_count": int(
                    totals.get("resource_barrier_count", 0) or 0
                ),
                "resource_requirement_overflow_count": int(
                    totals.get("resource_requirement_overflow_count", 0) or 0
                ),
                "island_resource_contract_count": island_contract_count,
                "island_resource_requirement_count": int(
                    totals.get("island_resource_requirement_count", 0) or 0
                ),
                "island_contract_submit_precondition_satisfied_count": int(
                    totals.get(
                        "island_contract_submit_precondition_satisfied_count", 0
                    )
                    or 0
                ),
                "island_contract_upload_handle_count": int(
                    totals.get("island_contract_upload_handle_count", 0) or 0
                ),
                "island_contract_barrier_count": int(
                    totals.get("island_contract_barrier_count", 0) or 0
                ),
                "island_contract_readback_risk_count": int(
                    totals.get("island_contract_readback_risk_count", 0) or 0
                ),
                "island_contract_overflow_count": int(
                    totals.get("island_contract_overflow_count", 0) or 0
                ),
                "island_contract_requirement_overflow_count": int(
                    totals.get("island_contract_requirement_overflow_count", 0)
                    or 0
                ),
                "capability_rule_count": capability_rule_count,
                "capability_native_supported_count": capability_native_supported_count,
                "capability_soft_supported_count": int(
                    totals.get("capability_soft_supported_count", 0) or 0
                ),
                "capability_op_unsupported_count": int(
                    totals.get("capability_op_unsupported_count", 0) or 0
                ),
                "capability_state_not_encodable_count": int(
                    totals.get("capability_state_not_encodable_count", 0) or 0
                ),
                "capability_resource_not_encodable_count": int(
                    totals.get("capability_resource_not_encodable_count", 0) or 0
                ),
                "capability_three_d_state_unsupported_count": int(
                    totals.get("capability_three_d_state_unsupported_count", 0)
                    or 0
                ),
                "capability_material_unsupported_count": int(
                    totals.get("capability_material_unsupported_count", 0) or 0
                ),
                "capability_vertex_layout_unsupported_count": int(
                    totals.get("capability_vertex_layout_unsupported_count", 0)
                    or 0
                ),
                "capability_rule_overflow_count": int(
                    totals.get("capability_rule_overflow_count", 0) or 0
                ),
                "cost_policy_decision_count": cost_policy_decision_count,
                "cost_policy_accepted_count": cost_policy_accepted_count,
                "cost_policy_blocked_count": int(
                    totals.get("cost_policy_blocked_count", 0) or 0
                ),
                "cost_policy_missing_upload_handle_count": int(
                    totals.get("cost_policy_missing_upload_handle_count", 0) or 0
                ),
                "cost_policy_barrier_required_count": int(
                    totals.get("cost_policy_barrier_required_count", 0) or 0
                ),
                "cost_policy_readback_risk_count": int(
                    totals.get("cost_policy_readback_risk_count", 0) or 0
                ),
                "cost_policy_decision_overflow_count": int(
                    totals.get("cost_policy_decision_overflow_count", 0) or 0
                ),
                "dry_run_item_count": dry_run_item_count,
                "dry_run_encoded_count": dry_run_encoded_count,
                "dry_run_blocked_count": int(
                    totals.get("dry_run_blocked_count", 0) or 0
                ),
                "dry_run_skipped_count": int(
                    totals.get("dry_run_skipped_count", 0) or 0
                ),
                "dry_run_missing_upload_handle_count": int(
                    totals.get("dry_run_missing_upload_handle_count", 0) or 0
                ),
                "dry_run_barrier_required_count": int(
                    totals.get("dry_run_barrier_required_count", 0) or 0
                ),
                "dry_run_readback_risk_count": int(
                    totals.get("dry_run_readback_risk_count", 0) or 0
                ),
                "dry_run_capability_blocker_count": int(
                    totals.get("dry_run_capability_blocker_count", 0) or 0
                ),
                "dry_run_item_overflow_count": int(
                    totals.get("dry_run_item_overflow_count", 0) or 0
                ),
                "abstract_list_count": abstract_list_count,
                "abstract_packet_count": abstract_packet_count,
                "abstract_ready_count": abstract_ready_count,
                "abstract_blocked_count": int(
                    totals.get("abstract_blocked_count", 0) or 0
                ),
                "abstract_skipped_count": int(
                    totals.get("abstract_skipped_count", 0) or 0
                ),
                "abstract_ready_for_future_submit_count": int(
                    totals.get("abstract_ready_for_future_submit_count", 0)
                    or 0
                ),
                "abstract_bind_target_count": int(
                    totals.get("abstract_bind_target_count", 0) or 0
                ),
                "abstract_bind_resource_count": int(
                    totals.get("abstract_bind_resource_count", 0) or 0
                ),
                "abstract_barrier_count": int(
                    totals.get("abstract_barrier_count", 0) or 0
                ),
                "abstract_command_count": int(
                    totals.get("abstract_command_count", 0) or 0
                ),
                "abstract_missing_upload_handle_count": int(
                    totals.get("abstract_missing_upload_handle_count", 0) or 0
                ),
                "abstract_barrier_required_count": int(
                    totals.get("abstract_barrier_required_count", 0) or 0
                ),
                "abstract_readback_risk_count": int(
                    totals.get("abstract_readback_risk_count", 0) or 0
                ),
                "abstract_capability_blocker_count": int(
                    totals.get("abstract_capability_blocker_count", 0) or 0
                ),
                "abstract_resource_contract_blocker_count": int(
                    totals.get("abstract_resource_contract_blocker_count", 0)
                    or 0
                ),
                "abstract_list_overflow_count": int(
                    totals.get("abstract_list_overflow_count", 0) or 0
                ),
                "abstract_packet_overflow_count": int(
                    totals.get("abstract_packet_overflow_count", 0) or 0
                ),
                "command_list_split_segment_count": split_segment_count,
                "command_list_split_ready_count": split_ready_count,
                "command_list_split_blocked_count": int(
                    totals.get("command_list_split_blocked_count", 0) or 0
                ),
                "command_list_split_skipped_count": int(
                    totals.get("command_list_split_skipped_count", 0) or 0
                ),
                "command_list_split_ready_for_future_submit_count": int(
                    totals.get(
                        "command_list_split_ready_for_future_submit_count", 0
                    )
                    or 0
                ),
                "command_list_split_split_count": int(
                    totals.get("command_list_split_split_count", 0) or 0
                ),
                "command_list_split_continuation_count": int(
                    totals.get("command_list_split_continuation_count", 0)
                    or 0
                ),
                "command_list_split_rebind_target_count": int(
                    totals.get("command_list_split_rebind_target_count", 0)
                    or 0
                ),
                "command_list_split_rebind_resources_count": int(
                    totals.get("command_list_split_rebind_resources_count", 0)
                    or 0
                ),
                "command_list_split_packet_capacity_count": int(
                    totals.get("command_list_split_packet_capacity_count", 0)
                    or 0
                ),
                "command_list_split_segment_overflow_count": int(
                    totals.get("command_list_split_segment_overflow_count", 0)
                    or 0
                ),
                "encode_adapter_item_count": encode_adapter_item_count,
                "encode_adapter_accepted_count": encode_adapter_accepted_count,
                "encode_adapter_blocked_count": int(
                    totals.get("encode_adapter_blocked_count", 0) or 0
                ),
                "encode_adapter_skipped_count": int(
                    totals.get("encode_adapter_skipped_count", 0) or 0
                ),
                "encode_adapter_ready_for_future_submit_count": int(
                    totals.get(
                        "encode_adapter_ready_for_future_submit_count", 0
                    )
                    or 0
                ),
                "encode_adapter_continuation_count": int(
                    totals.get("encode_adapter_continuation_count", 0) or 0
                ),
                "encode_adapter_rebind_target_count": int(
                    totals.get("encode_adapter_rebind_target_count", 0) or 0
                ),
                "encode_adapter_rebind_resources_count": int(
                    totals.get("encode_adapter_rebind_resources_count", 0)
                    or 0
                ),
                "encode_adapter_estimated_packet_count": int(
                    totals.get("encode_adapter_estimated_packet_count", 0)
                    or 0
                ),
                "encode_adapter_estimated_packet_bytes": int(
                    totals.get("encode_adapter_estimated_packet_bytes", 0)
                    or 0
                ),
                "encode_adapter_source_blocked_count": int(
                    totals.get("encode_adapter_source_blocked_count", 0) or 0
                ),
                "encode_adapter_source_skipped_count": int(
                    totals.get("encode_adapter_source_skipped_count", 0) or 0
                ),
                "encode_adapter_missing_callback_count": int(
                    totals.get("encode_adapter_missing_callback_count", 0)
                    or 0
                ),
                "encode_adapter_adapter_rejected_count": int(
                    totals.get("encode_adapter_adapter_rejected_count", 0)
                    or 0
                ),
                "encode_adapter_unsupported_packet_count": int(
                    totals.get("encode_adapter_unsupported_packet_count", 0)
                    or 0
                ),
                "encode_adapter_command_list_unavailable_count": int(
                    totals.get(
                        "encode_adapter_command_list_unavailable_count", 0
                    )
                    or 0
                ),
                "encode_adapter_source_overflow_count": int(
                    totals.get("encode_adapter_source_overflow_count", 0) or 0
                ),
                "encode_adapter_report_capacity_overflow_count": int(
                    totals.get(
                        "encode_adapter_report_capacity_overflow_count", 0
                    )
                    or 0
                ),
                "encode_adapter_report_overflow_count": int(
                    totals.get("encode_adapter_report_overflow_count", 0) or 0
                ),
                "fallback_placement_count": int(
                    totals.get("fallback_placement_count", 0) or 0
                ),
                "fallback_placement_bridged_prerender_count": int(
                    totals.get("fallback_placement_bridged_prerender_count", 0)
                    or 0
                ),
                "fallback_placement_bridgeable_count": int(
                    totals.get("fallback_placement_bridgeable_count", 0) or 0
                ),
                "fallback_placement_pre_renderable_count": int(
                    totals.get("fallback_placement_pre_renderable_count", 0)
                    or 0
                ),
                "fallback_placement_cacheable_count": int(
                    totals.get("fallback_placement_cacheable_count", 0) or 0
                ),
                "fallback_placement_blocked_count": int(
                    totals.get("fallback_placement_blocked_count", 0) or 0
                ),
                "fallback_placement_barrier_required_count": int(
                    totals.get("fallback_placement_barrier_required_count", 0)
                    or 0
                ),
                "fallback_placement_readback_required_count": int(
                    totals.get("fallback_placement_readback_required_count", 0)
                    or 0
                ),
                "fallback_placement_resource_contract_blocker_count": int(
                    totals.get(
                        "fallback_placement_resource_contract_blocker_count", 0
                    )
                    or 0
                ),
                "fallback_placement_abstract_list_not_ready_count": int(
                    totals.get(
                        "fallback_placement_abstract_list_not_ready_count", 0
                    )
                    or 0
                ),
                "fallback_placement_overflow_count": int(
                    totals.get("fallback_placement_overflow_count", 0) or 0
                ),
                "fallback_workspace_budget_item_count": int(
                    totals.get("fallback_workspace_budget_item_count", 0) or 0
                ),
                "fallback_workspace_budget_fit_count": int(
                    totals.get("fallback_workspace_budget_fit_count", 0) or 0
                ),
                "fallback_workspace_budget_blocked_count": int(
                    totals.get("fallback_workspace_budget_blocked_count", 0)
                    or 0
                ),
                "fallback_workspace_budget_skipped_count": int(
                    totals.get("fallback_workspace_budget_skipped_count", 0)
                    or 0
                ),
                "fallback_workspace_budget_over_budget_count": int(
                    totals.get(
                        "fallback_workspace_budget_over_budget_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_bridgeable_count": int(
                    totals.get(
                        "fallback_workspace_budget_bridgeable_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_pre_renderable_count": int(
                    totals.get(
                        "fallback_workspace_budget_pre_renderable_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_cacheable_count": int(
                    totals.get(
                        "fallback_workspace_budget_cacheable_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_preserves_island_count": int(
                    totals.get(
                        "fallback_workspace_budget_preserves_island_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_temporary_bytes": int(
                    totals.get("fallback_workspace_budget_temporary_bytes", 0)
                    or 0
                ),
                "fallback_workspace_budget_synthetic_composite_count": int(
                    totals.get(
                        "fallback_workspace_budget_synthetic_composite_count",
                        0,
                    )
                    or 0
                ),
                "fallback_workspace_budget_placement_blocked_count": int(
                    totals.get(
                        "fallback_workspace_budget_placement_blocked_count", 0
                    )
                    or 0
                ),
                "fallback_workspace_budget_temporary_over_budget_count": int(
                    totals.get(
                        "fallback_workspace_budget_temporary_over_budget_count",
                        0,
                    )
                    or 0
                ),
                "fallback_workspace_budget_composite_over_budget_count": int(
                    totals.get(
                        "fallback_workspace_budget_composite_over_budget_count",
                        0,
                    )
                    or 0
                ),
                "fallback_workspace_budget_report_overflow_count": int(
                    totals.get(
                        "fallback_workspace_budget_report_overflow_count", 0
                    )
                    or 0
                ),
                "ratios": {
                    "native_hardware_per_1000_chains": _per_1000(
                        native_hardware_count, chain_count
                    ),
                    "software_fallback_per_1000_chains": _per_1000(
                        software_fallback_count, chain_count
                    ),
                    "unsupported_per_1000_chains": _per_1000(
                        unsupported_count, chain_count
                    ),
                    "native_islands_per_1000_islands": _per_1000(
                        native_island_count, island_count
                    ),
                    "submit_candidates_per_1000_chains": _per_1000(
                        submit_candidate_count, chain_count
                    ),
                    "submit_candidates_per_1000_scenes": _per_1000(
                        submit_candidate_count, scene_count
                    ),
                    "barrier_blockers_per_1000_readiness_items": _per_1000(
                        needs_barrier_count, readiness_items
                    ),
                    "upload_requirements_per_1000_readiness_items": _per_1000(
                        needs_upload_handle_count, readiness_items
                    ),
                    "readback_risk_per_1000_readiness_items": _per_1000(
                        readback_risk_count, readiness_items
                    ),
                    "upload_handles_per_1000_requirements": _per_1000(
                        upload_handle_count, resource_requirement_count
                    ),
                    "island_contracts_per_1000_islands": _per_1000(
                        island_contract_count, island_count
                    ),
                    "native_supported_per_1000_capability_rules": _per_1000(
                        capability_native_supported_count, capability_rule_count
                    ),
                    "cost_policy_accepted_per_1000_decisions": _per_1000(
                        cost_policy_accepted_count, cost_policy_decision_count
                    ),
                    "dry_run_encoded_per_1000_items": _per_1000(
                        dry_run_encoded_count, dry_run_item_count
                    ),
                    "abstract_ready_per_1000_lists": _per_1000(
                        abstract_ready_count, abstract_list_count
                    ),
                    "abstract_packets_per_1000_lists": _per_1000(
                        abstract_packet_count, abstract_list_count
                    ),
                    "encode_adapter_accepted_per_1000_items": _per_1000(
                        encode_adapter_accepted_count,
                        encode_adapter_item_count,
                    ),
                },
                "blockers": _scorecard_blockers(totals) if included else [],
            }
        )

    trace_totals = role_totals_by_name.get("trace", {})
    soft_semantics = role_semantics_by_name.get("soft", {})
    trace_semantics = role_semantics_by_name.get("trace", {})
    gates = {
        "preview_error_scene_count": len(preview_error_scenes),
        "preview_overflow_scene_count": len(preview_overflow_scenes),
        "preview_real_submit_scene_count": len(preview_real_submit_scenes),
        "trace_submit_candidate_count": int(
            trace_totals.get("submit_candidate_count", 0) or 0
        ),
        "trace_candidate_for_hardware_island": bool(
            trace_semantics.get("candidate_for_hardware_island", False)
        ),
        "soft_candidate_for_hardware_island": bool(
            soft_semantics.get("candidate_for_hardware_island", False)
        ),
    }
    gates["passed"] = (
        gates["preview_error_scene_count"] == 0
        and gates["preview_overflow_scene_count"] == 0
        and gates["preview_real_submit_scene_count"] == 0
        and gates["trace_submit_candidate_count"] == 0
        and not gates["trace_candidate_for_hardware_island"]
        and not gates["soft_candidate_for_hardware_island"]
    )

    return {
        "version": 1,
        "policy": "raw_gates",
        "weighted": False,
        "scene_count": scene_count,
        "candidate_roles": candidate_roles,
        "baseline_roles": baseline_roles,
        "hard_gates": gates,
        "rows": rows,
    }


def diagnostics_aggregate_summary(summary_scenes: list[dict]) -> dict:
    # 中文：这是 diagnostics.summary.json 的唯一聚合入口。新增诊断字段时，
    # 必须同时补 schema validation、aggregate、drift policy，避免只改一侧。
    # EN: This is the single aggregation point for diagnostics.summary.json.
    # New diagnostic fields must update validation, aggregate, and drift policy
    # together.
    profiles: dict[str, int] = {}
    event_kind_totals: dict[str, int] = {}
    flag_totals: dict[str, int] = {}
    plan_stat_totals: dict[str, int | float] = {}
    graph_stat_totals: dict[str, int | float] = {}
    fallback_scenes: list[str] = []
    resource_hazard_scenes: list[str] = []
    schedule_scenes: list[str] = []
    schedule_overflow_scenes: list[str] = []
    schedule_cycle_scenes: list[str] = []
    schedule_dependency_total = 0
    schedule_step_total = 0
    chain_stat_totals: dict[str, int | float] = {}
    chain_scenes: list[str] = []
    graph_chain_scenes: list[str] = []
    chain_overflow_scenes: list[str] = []
    source_pass_overflow_scenes: list[str] = []
    island_stat_totals: dict[str, int | float] = {}
    island_scenes: list[str] = []
    graph_island_scenes: list[str] = []
    bridged_island_scenes: list[str] = []
    island_overflow_scenes: list[str] = []
    island_chain_overflow_scenes: list[str] = []
    island_source_plan_overflow_scenes: list[str] = []
    island_fallback_overflow_scenes: list[str] = []
    readiness_stat_totals: dict[str, int | float] = {}
    readiness_scenes: list[str] = []
    graph_readiness_scenes: list[str] = []
    readiness_overflow_scenes: list[str] = []
    readiness_chain_overflow_scenes: list[str] = []
    readiness_source_plan_overflow_scenes: list[str] = []
    requirement_stat_totals: dict[str, int | float] = {}
    requirement_scenes: list[str] = []
    graph_requirement_scenes: list[str] = []
    requirement_overflow_scenes: list[str] = []
    requirement_chain_overflow_scenes: list[str] = []
    requirement_source_plan_overflow_scenes: list[str] = []
    requirement_fallback_overflow_scenes: list[str] = []
    island_contract_stat_totals: dict[str, int | float] = {}
    island_contract_scenes: list[str] = []
    graph_island_contract_scenes: list[str] = []
    island_contract_overflow_scenes: list[str] = []
    island_contract_requirement_overflow_scenes: list[str] = []
    island_contract_chain_overflow_scenes: list[str] = []
    island_contract_source_plan_overflow_scenes: list[str] = []
    island_contract_fallback_bridge_overflow_scenes: list[str] = []
    capability_rule_stat_totals: dict[str, int | float] = {}
    capability_rule_scenes: list[str] = []
    graph_capability_rule_scenes: list[str] = []
    capability_rule_overflow_scenes: list[str] = []
    capability_rule_source_pass_overflow_scenes: list[str] = []
    cost_policy_stat_totals: dict[str, int | float] = {}
    cost_policy_scenes: list[str] = []
    graph_cost_policy_scenes: list[str] = []
    cost_policy_decision_overflow_scenes: list[str] = []
    cost_policy_readiness_overflow_scenes: list[str] = []
    cost_policy_requirement_overflow_scenes: list[str] = []
    cost_policy_chain_overflow_scenes: list[str] = []
    cost_policy_source_plan_overflow_scenes: list[str] = []
    dry_run_stat_totals: dict[str, int | float] = {}
    dry_run_scenes: list[str] = []
    graph_dry_run_scenes: list[str] = []
    dry_run_overflow_scenes: list[str] = []
    abstract_list_stat_totals: dict[str, int | float] = {}
    abstract_list_scenes: list[str] = []
    graph_abstract_list_scenes: list[str] = []
    abstract_list_overflow_scenes: list[str] = []
    command_list_split_stat_totals: dict[str, int | float] = {}
    command_list_split_scenes: list[str] = []
    graph_command_list_split_scenes: list[str] = []
    command_list_split_overflow_scenes: list[str] = []
    encode_adapter_stat_totals: dict[str, int | float] = {}
    encode_adapter_scenes: list[str] = []
    graph_encode_adapter_scenes: list[str] = []
    encode_adapter_overflow_scenes: list[str] = []
    fallback_placement_stat_totals: dict[str, int | float] = {}
    fallback_placement_scenes: list[str] = []
    graph_fallback_placement_scenes: list[str] = []
    fallback_placement_overflow_scenes: list[str] = []
    fallback_workspace_budget_stat_totals: dict[str, int | float] = {}
    fallback_workspace_budget_scenes: list[str] = []
    graph_fallback_workspace_budget_scenes: list[str] = []
    fallback_workspace_budget_overflow_scenes: list[str] = []
    selected_execution_stat_totals: dict[str, int | float] = {}
    selected_execution_scenes: list[str] = []
    selected_execution_status_counts: dict[str, int] = {}
    selected_execution_selected_role_counts: dict[str, int] = {}
    selected_execution_primary_reason_counts: dict[str, int] = {}
    selected_execution_unit_blocker_totals: dict[str, int] = {}
    selected_execution_workspace_budget_stat_totals: dict[str, int | float] = {}
    selected_execution_workspace_budget_scenes: list[str] = []
    selected_execution_workspace_budget_overflow_scenes: list[str] = []
    selected_execution_real_submit_scenes: list[str] = []
    selected_execution_preview_error_scenes: list[str] = []
    selected_execution_preview_overflow_scenes: list[str] = []
    backend_preview_role_totals: dict[str, dict[str, int]] = {}
    backend_preview_role_semantics: dict[str, dict] = {}
    backend_preview_error_scenes: list[str] = []
    backend_preview_real_submit_scenes: list[str] = []
    backend_preview_overflow_scenes: list[str] = []
    overflow_scenes: list[str] = []
    max_event_count = 0
    max_event_scene = None

    for scene in summary_scenes:
        name = scene["name"]
        profile = scene["profile"]
        profiles[profile] = profiles.get(profile, 0) + 1

        for key, value in scene.get("event_kind_counts", {}).items():
            event_kind_totals[key] = event_kind_totals.get(key, 0) + value
        for key, value in scene.get("flag_counts", {}).items():
            flag_totals[key] = flag_totals.get(key, 0) + value

        plan = scene.get("plan", {})
        stats = plan.get("stats", {})
        graph_stats = plan.get("graph_stats", {})
        _add_numeric_totals(plan_stat_totals, stats)
        _add_numeric_totals(graph_stat_totals, graph_stats)
        schedule = scene.get("schedule")
        if isinstance(schedule, dict):
            schedule_scenes.append(name)
            schedule_dependency_total += int(
                schedule.get("dependency_count", 0) or 0
            )
            schedule_step_total += int(schedule.get("step_count", 0) or 0)
            if (
                schedule.get("dependency_overflow")
                or schedule.get("schedule_overflow")
                or schedule.get("scratch_overflow")
            ):
                schedule_overflow_scenes.append(name)
            if schedule.get("cycle_detected"):
                schedule_cycle_scenes.append(name)

        chains = scene.get("chains", {})
        if isinstance(chains, dict):
            chain_scenes.append(name)
            _add_numeric_totals(chain_stat_totals, chains)
            if chains.get("graph"):
                graph_chain_scenes.append(name)
            if chains.get("chain_overflow"):
                chain_overflow_scenes.append(name)
            if chains.get("source_pass_overflow"):
                source_pass_overflow_scenes.append(name)

        islands = scene.get("islands", {})
        if isinstance(islands, dict):
            island_scenes.append(name)
            _add_numeric_totals(island_stat_totals, islands)
            if islands.get("graph"):
                graph_island_scenes.append(name)
            if islands.get("bridged_island_count", 0):
                bridged_island_scenes.append(name)
            if islands.get("island_overflow"):
                island_overflow_scenes.append(name)
            if islands.get("chain_overflow"):
                island_chain_overflow_scenes.append(name)
            if islands.get("source_plan_overflow"):
                island_source_plan_overflow_scenes.append(name)
            if (
                islands.get("fallback_surface_overflow")
                or islands.get("synthetic_composite_overflow")
            ):
                island_fallback_overflow_scenes.append(name)

        readiness = scene.get("chain_readiness", {})
        if isinstance(readiness, dict):
            readiness_scenes.append(name)
            _add_numeric_totals(readiness_stat_totals, readiness)
            if readiness.get("graph"):
                graph_readiness_scenes.append(name)
            if readiness.get("readiness_overflow"):
                readiness_overflow_scenes.append(name)
            if readiness.get("chain_overflow"):
                readiness_chain_overflow_scenes.append(name)
            if readiness.get("source_plan_overflow"):
                readiness_source_plan_overflow_scenes.append(name)

        requirements = scene.get("resource_requirements", {})
        if isinstance(requirements, dict):
            requirement_scenes.append(name)
            _add_numeric_totals(requirement_stat_totals, requirements)
            if requirements.get("graph"):
                graph_requirement_scenes.append(name)
            if requirements.get("requirement_overflow"):
                requirement_overflow_scenes.append(name)
            if requirements.get("chain_overflow"):
                requirement_chain_overflow_scenes.append(name)
            if requirements.get("source_plan_overflow"):
                requirement_source_plan_overflow_scenes.append(name)
            if (
                requirements.get("fallback_surface_overflow")
                or requirements.get("synthetic_composite_overflow")
            ):
                requirement_fallback_overflow_scenes.append(name)

        island_contracts = scene.get("island_resource_contracts", {})
        if isinstance(island_contracts, dict):
            island_contract_scenes.append(name)
            _add_numeric_totals(island_contract_stat_totals, island_contracts)
            if island_contracts.get("graph"):
                graph_island_contract_scenes.append(name)
            if island_contracts.get("contract_overflow"):
                island_contract_overflow_scenes.append(name)
            if (
                island_contracts.get("requirement_overflow")
                or island_contracts.get("source_requirement_overflow")
            ):
                island_contract_requirement_overflow_scenes.append(name)
            if island_contracts.get("chain_overflow"):
                island_contract_chain_overflow_scenes.append(name)
            if island_contracts.get("source_plan_overflow"):
                island_contract_source_plan_overflow_scenes.append(name)
            if island_contracts.get("fallback_bridge_overflow"):
                island_contract_fallback_bridge_overflow_scenes.append(name)

        capability_rules = scene.get("capability_rules", {})
        if isinstance(capability_rules, dict):
            capability_rule_scenes.append(name)
            _add_numeric_totals(capability_rule_stat_totals, capability_rules)
            if capability_rules.get("graph"):
                graph_capability_rule_scenes.append(name)
            if capability_rules.get("rule_overflow"):
                capability_rule_overflow_scenes.append(name)
            if capability_rules.get("source_pass_overflow"):
                capability_rule_source_pass_overflow_scenes.append(name)

        cost_policy = scene.get("cost_policy", {})
        if isinstance(cost_policy, dict):
            cost_policy_scenes.append(name)
            _add_numeric_totals(cost_policy_stat_totals, cost_policy)
            if cost_policy.get("graph"):
                graph_cost_policy_scenes.append(name)
            if cost_policy.get("decision_overflow"):
                cost_policy_decision_overflow_scenes.append(name)
            if cost_policy.get("readiness_overflow"):
                cost_policy_readiness_overflow_scenes.append(name)
            if cost_policy.get("requirement_overflow"):
                cost_policy_requirement_overflow_scenes.append(name)
            if cost_policy.get("chain_overflow"):
                cost_policy_chain_overflow_scenes.append(name)
            if cost_policy.get("source_plan_overflow"):
                cost_policy_source_plan_overflow_scenes.append(name)

        dry_run = scene.get("dry_run_encode", {})
        if isinstance(dry_run, dict):
            dry_run_scenes.append(name)
            _add_numeric_totals(dry_run_stat_totals, dry_run)
            if dry_run.get("graph"):
                graph_dry_run_scenes.append(name)
            if (
                dry_run.get("item_overflow")
                or dry_run.get("readiness_overflow")
                or dry_run.get("requirement_overflow")
                or dry_run.get("capability_rule_overflow")
                or dry_run.get("cost_policy_overflow")
                or dry_run.get("chain_overflow")
                or dry_run.get("source_plan_overflow")
            ):
                dry_run_overflow_scenes.append(name)

        abstract_lists = scene.get("abstract_command_lists", {})
        if isinstance(abstract_lists, dict):
            abstract_list_scenes.append(name)
            _add_numeric_totals(abstract_list_stat_totals, abstract_lists)
            if abstract_lists.get("graph"):
                graph_abstract_list_scenes.append(name)
            if (
                abstract_lists.get("list_overflow")
                or abstract_lists.get("packet_overflow")
                or abstract_lists.get("contract_overflow")
                or abstract_lists.get("dry_run_overflow")
                or abstract_lists.get("chain_overflow")
                or abstract_lists.get("source_plan_overflow")
            ):
                abstract_list_overflow_scenes.append(name)

        command_list_splits = scene.get("command_list_splits", {})
        if isinstance(command_list_splits, dict):
            command_list_split_scenes.append(name)
            _add_numeric_totals(
                command_list_split_stat_totals, command_list_splits
            )
            if command_list_splits.get("graph"):
                graph_command_list_split_scenes.append(name)
            if (
                command_list_splits.get("segment_overflow")
                or command_list_splits.get("source_list_overflow")
                or command_list_splits.get("source_packet_overflow")
                or command_list_splits.get("source_contract_overflow")
                or command_list_splits.get("source_dry_run_overflow")
                or command_list_splits.get("source_chain_overflow")
                or command_list_splits.get("source_plan_overflow")
            ):
                command_list_split_overflow_scenes.append(name)

        encode_adapter = scene.get("encode_adapter", {})
        if isinstance(encode_adapter, dict):
            encode_adapter_scenes.append(name)
            _add_numeric_totals(encode_adapter_stat_totals, encode_adapter)
            if encode_adapter.get("graph"):
                graph_encode_adapter_scenes.append(name)
            if (
                encode_adapter.get("report_overflow")
                or encode_adapter.get("source_list_overflow")
                or encode_adapter.get("source_packet_overflow")
                or encode_adapter.get("source_contract_overflow")
                or encode_adapter.get("source_dry_run_overflow")
                or encode_adapter.get("source_chain_overflow")
                or encode_adapter.get("source_plan_overflow")
                or encode_adapter.get("source_split_overflow")
            ):
                encode_adapter_overflow_scenes.append(name)

        fallback_placement = scene.get("fallback_placement", {})
        if isinstance(fallback_placement, dict):
            fallback_placement_scenes.append(name)
            _add_numeric_totals(
                fallback_placement_stat_totals, fallback_placement
            )
            if fallback_placement.get("graph"):
                graph_fallback_placement_scenes.append(name)
            if (
                fallback_placement.get("placement_overflow")
                or fallback_placement.get("source_plan_overflow")
                or fallback_placement.get("chain_overflow")
                or fallback_placement.get("island_overflow")
                or fallback_placement.get("requirement_overflow")
                or fallback_placement.get("contract_overflow")
                or fallback_placement.get("abstract_list_overflow")
            ):
                fallback_placement_overflow_scenes.append(name)

        fallback_workspace_budget = scene.get("fallback_workspace_budget", {})
        if isinstance(fallback_workspace_budget, dict):
            fallback_workspace_budget_scenes.append(name)
            _add_numeric_totals(
                fallback_workspace_budget_stat_totals,
                fallback_workspace_budget,
            )
            if fallback_workspace_budget.get("graph"):
                graph_fallback_workspace_budget_scenes.append(name)
            if (
                fallback_workspace_budget.get("report_overflow")
                or fallback_workspace_budget.get("source_placement_overflow")
                or fallback_workspace_budget.get("source_plan_overflow")
                or fallback_workspace_budget.get("chain_overflow")
                or fallback_workspace_budget.get("island_overflow")
                or fallback_workspace_budget.get("requirement_overflow")
                or fallback_workspace_budget.get("contract_overflow")
                or fallback_workspace_budget.get("abstract_list_overflow")
            ):
                fallback_workspace_budget_overflow_scenes.append(name)

        selected_execution = scene.get("selected_execution_manifest", {})
        if isinstance(selected_execution, dict):
            selected_execution_scenes.append(name)
            for key in (
                "execution_unit_count",
                "accepted_count",
                "blocked_count",
                "skipped_count",
                "ready_for_future_submit_count",
                "estimated_packet_count",
                "estimated_packet_bytes",
                "fallback_placement_count",
                "selected_real_submit_count",
                "selected_preview_error_count",
                "selected_preview_overflow_count",
            ):
                selected_execution_stat_totals[key] = (
                    selected_execution_stat_totals.get(key, 0)
                    + int(selected_execution.get(key, 0) or 0)
                )
            status = str(selected_execution.get("status", "unknown"))
            selected_execution_status_counts[status] = (
                selected_execution_status_counts.get(status, 0) + 1
            )
            role = selected_execution.get("selected_role")
            if role is not None:
                role_name = str(role)
                selected_execution_selected_role_counts[role_name] = (
                    selected_execution_selected_role_counts.get(role_name, 0)
                    + 1
                )
            reason = str(selected_execution.get("primary_reason", "unknown"))
            selected_execution_primary_reason_counts[reason] = (
                selected_execution_primary_reason_counts.get(reason, 0) + 1
            )
            for blocker, count in selected_execution.get(
                "unit_blocker_counts", {}
            ).items():
                blocker_name = str(blocker)
                selected_execution_unit_blocker_totals[blocker_name] = (
                    selected_execution_unit_blocker_totals.get(blocker_name, 0)
                    + int(count)
                )
            workspace_budget = selected_execution.get(
                "workspace_budget_summary", {}
            )
            if isinstance(workspace_budget, dict):
                selected_execution_workspace_budget_scenes.append(name)
                _add_numeric_totals(
                    selected_execution_workspace_budget_stat_totals,
                    workspace_budget,
                )
                if _has_overflow_values(workspace_budget) or any(
                    int(workspace_budget.get(key, 0) or 0) > 0
                    for key in (
                        "source_placement_overflow_count",
                        "source_plan_overflow_count",
                        "chain_overflow_count",
                        "island_overflow_count",
                        "requirement_overflow_count",
                        "contract_overflow_count",
                        "abstract_list_overflow_count",
                        "report_capacity_overflow_count",
                    )
                ):
                    selected_execution_workspace_budget_overflow_scenes.append(
                        name
                    )
            if selected_execution.get("selected_real_submit_count", 0):
                selected_execution_real_submit_scenes.append(name)
            if selected_execution.get("selected_preview_error_count", 0):
                selected_execution_preview_error_scenes.append(name)
            if selected_execution.get("selected_preview_overflow_count", 0):
                selected_execution_preview_overflow_scenes.append(name)

        preview_scene_error = False
        preview_scene_real_submit = False
        preview_scene_overflow = False
        for preview in scene.get("backend_previews", []):
            if not isinstance(preview, dict):
                continue
            role = str(preview.get("role", "unknown"))
            candidate_for_hardware = bool(
                preview.get("candidate_for_hardware_island", False)
            )
            records_diagnostics = bool(
                preview.get("records_diagnostics", False)
            )
            backend_preview_role_semantics.setdefault(
                role,
                {
                    "role_class": preview.get("role_class"),
                    "draws_pixels": bool(preview.get("draws_pixels", False)),
                    "encodes_commands": bool(
                        preview.get("encodes_commands", False)
                    ),
                    "records_diagnostics": records_diagnostics,
                    "candidate_for_hardware_island": candidate_for_hardware,
                },
            )
            role_totals = backend_preview_role_totals.setdefault(
                role,
                {
                    "preview_count": 0,
                    "ok_count": 0,
                    "graph_count": 0,
                    "real_submit_count": 0,
                    "draws_pixels_count": 0,
                    "encodes_commands_count": 0,
                    "records_diagnostics_count": 0,
                    "candidate_for_hardware_island_count": 0,
                    "pass_count": 0,
                    "chain_count": 0,
                    "native_hardware_count": 0,
                    "candidate_native_hardware_count": 0,
                    "diagnostic_native_hardware_count": 0,
                    "software_fallback_count": 0,
                    "software_op_count": 0,
                    "unsupported_count": 0,
                    "island_count": 0,
                    "native_island_count": 0,
                    "candidate_native_island_count": 0,
                    "diagnostic_native_island_count": 0,
                    "bridged_island_count": 0,
                    "readiness_item_count": 0,
                    "submit_candidate_count": 0,
                    "candidate_submit_count": 0,
                    "diagnostic_submit_count": 0,
                    "needs_upload_handle_count": 0,
                    "needs_barrier_count": 0,
                    "readback_risk_count": 0,
                    "resource_requirement_count": 0,
                    "gpu_read_resource_count": 0,
                    "gpu_write_target_count": 0,
                    "upload_handle_count": 0,
                    "resource_barrier_count": 0,
                    "resource_requirement_overflow_count": 0,
                    "island_resource_contract_count": 0,
                    "island_resource_requirement_count": 0,
                    "island_contract_submit_precondition_satisfied_count": 0,
                    "island_contract_upload_handle_count": 0,
                    "island_contract_barrier_count": 0,
                    "island_contract_readback_risk_count": 0,
                    "island_contract_overflow_count": 0,
                    "island_contract_requirement_overflow_count": 0,
                    "capability_rule_count": 0,
                    "capability_native_supported_count": 0,
                    "capability_soft_supported_count": 0,
                    "capability_op_unsupported_count": 0,
                    "capability_state_not_encodable_count": 0,
                    "capability_resource_not_encodable_count": 0,
                    "capability_three_d_state_unsupported_count": 0,
                    "capability_material_unsupported_count": 0,
                    "capability_vertex_layout_unsupported_count": 0,
                    "capability_rule_overflow_count": 0,
                    "cost_policy_decision_count": 0,
                    "cost_policy_accepted_count": 0,
                    "cost_policy_blocked_count": 0,
                    "cost_policy_role_excluded_count": 0,
                    "cost_policy_not_native_count": 0,
                    "cost_policy_not_submit_candidate_count": 0,
                    "cost_policy_missing_upload_handle_count": 0,
                    "cost_policy_barrier_required_count": 0,
                    "cost_policy_readback_risk_count": 0,
                    "cost_policy_fallback_bridge_required_count": 0,
                    "cost_policy_cost_command_capacity_count": 0,
                    "cost_policy_decision_overflow_count": 0,
                    "dry_run_item_count": 0,
                    "dry_run_encoded_count": 0,
                    "dry_run_blocked_count": 0,
                    "dry_run_skipped_count": 0,
                    "dry_run_role_excluded_count": 0,
                    "dry_run_not_native_count": 0,
                    "dry_run_missing_upload_handle_count": 0,
                    "dry_run_barrier_required_count": 0,
                    "dry_run_readback_risk_count": 0,
                    "dry_run_capability_blocker_count": 0,
                    "dry_run_item_overflow_count": 0,
                    "abstract_list_count": 0,
                    "abstract_packet_count": 0,
                    "abstract_ready_count": 0,
                    "abstract_blocked_count": 0,
                    "abstract_skipped_count": 0,
                    "abstract_ready_for_future_submit_count": 0,
                    "abstract_bind_target_count": 0,
                    "abstract_bind_resource_count": 0,
                    "abstract_barrier_count": 0,
                    "abstract_command_count": 0,
                    "abstract_role_excluded_count": 0,
                    "abstract_missing_upload_handle_count": 0,
                    "abstract_barrier_required_count": 0,
                    "abstract_readback_risk_count": 0,
                    "abstract_capability_blocker_count": 0,
                    "abstract_resource_contract_blocker_count": 0,
                    "abstract_list_overflow_count": 0,
                    "abstract_packet_overflow_count": 0,
                    "command_list_split_segment_count": 0,
                    "command_list_split_ready_count": 0,
                    "command_list_split_blocked_count": 0,
                    "command_list_split_skipped_count": 0,
                    "command_list_split_ready_for_future_submit_count": 0,
                    "command_list_split_split_count": 0,
                    "command_list_split_continuation_count": 0,
                    "command_list_split_rebind_target_count": 0,
                    "command_list_split_rebind_resources_count": 0,
                    "command_list_split_packet_capacity_count": 0,
                    "command_list_split_invalid_policy_count": 0,
                    "command_list_split_source_overflow_count": 0,
                    "command_list_split_segment_capacity_overflow_count": 0,
                    "command_list_split_segment_overflow_count": 0,
                    "encode_adapter_item_count": 0,
                    "encode_adapter_accepted_count": 0,
                    "encode_adapter_blocked_count": 0,
                    "encode_adapter_skipped_count": 0,
                    "encode_adapter_ready_for_future_submit_count": 0,
                    "encode_adapter_continuation_count": 0,
                    "encode_adapter_rebind_target_count": 0,
                    "encode_adapter_rebind_resources_count": 0,
                    "encode_adapter_estimated_packet_count": 0,
                    "encode_adapter_estimated_packet_bytes": 0,
                    "encode_adapter_source_blocked_count": 0,
                    "encode_adapter_source_skipped_count": 0,
                    "encode_adapter_missing_callback_count": 0,
                    "encode_adapter_adapter_rejected_count": 0,
                    "encode_adapter_unsupported_packet_count": 0,
                    "encode_adapter_command_list_unavailable_count": 0,
                    "encode_adapter_source_overflow_count": 0,
                    "encode_adapter_report_capacity_overflow_count": 0,
                    "encode_adapter_report_overflow_count": 0,
                    "fallback_placement_count": 0,
                    "fallback_placement_ordered_direct_count": 0,
                    "fallback_placement_independent_prerender_count": 0,
                    "fallback_placement_bridged_prerender_count": 0,
                    "fallback_placement_cache_reuse_candidate_count": 0,
                    "fallback_placement_blocked_count": 0,
                    "fallback_placement_bridgeable_count": 0,
                    "fallback_placement_pre_renderable_count": 0,
                    "fallback_placement_cacheable_count": 0,
                    "fallback_placement_preserves_island_count": 0,
                    "fallback_placement_barrier_required_count": 0,
                    "fallback_placement_readback_required_count": 0,
                    "fallback_placement_resource_contract_blocker_count": 0,
                    "fallback_placement_abstract_list_not_ready_count": 0,
                    "fallback_placement_overflow_count": 0,
                    "fallback_placement_source_plan_overflow_count": 0,
                    "fallback_workspace_budget_item_count": 0,
                    "fallback_workspace_budget_fit_count": 0,
                    "fallback_workspace_budget_blocked_count": 0,
                    "fallback_workspace_budget_skipped_count": 0,
                    "fallback_workspace_budget_over_budget_count": 0,
                    "fallback_workspace_budget_bridgeable_count": 0,
                    "fallback_workspace_budget_pre_renderable_count": 0,
                    "fallback_workspace_budget_cacheable_count": 0,
                    "fallback_workspace_budget_preserves_island_count": 0,
                    "fallback_workspace_budget_temporary_bytes": 0,
                    "fallback_workspace_budget_synthetic_composite_count": 0,
                    "fallback_workspace_budget_placement_blocked_count": 0,
                    "fallback_workspace_budget_temporary_over_budget_count": 0,
                    "fallback_workspace_budget_composite_over_budget_count": 0,
                    "fallback_workspace_budget_report_overflow_count": 0,
                },
            )
            role_totals["preview_count"] += 1
            if preview.get("ok"):
                role_totals["ok_count"] += 1
            else:
                preview_scene_error = True
            if preview.get("graph"):
                role_totals["graph_count"] += 1
            if preview.get("real_submit"):
                role_totals["real_submit_count"] += 1
                preview_scene_real_submit = True
            if preview.get("draws_pixels"):
                role_totals["draws_pixels_count"] += 1
            if preview.get("encodes_commands"):
                role_totals["encodes_commands_count"] += 1
            if records_diagnostics:
                role_totals["records_diagnostics_count"] += 1
            if candidate_for_hardware:
                role_totals["candidate_for_hardware_island_count"] += 1
            for key in (
                "pass_count",
                "chain_count",
                "native_hardware_count",
                "software_fallback_count",
                "software_op_count",
                "unsupported_count",
                "island_count",
                "native_island_count",
                "bridged_island_count",
                "readiness_item_count",
                "submit_candidate_count",
                "needs_upload_handle_count",
                "needs_barrier_count",
                "readback_risk_count",
                "resource_requirement_count",
                "gpu_read_resource_count",
                "gpu_write_target_count",
                "upload_handle_count",
                "resource_barrier_count",
                "island_resource_contract_count",
                "island_resource_requirement_count",
                "island_contract_submit_precondition_satisfied_count",
                "island_contract_upload_handle_count",
                "island_contract_barrier_count",
                "island_contract_readback_risk_count",
                "capability_rule_count",
                "capability_native_supported_count",
                "capability_soft_supported_count",
                "capability_op_unsupported_count",
                "capability_state_not_encodable_count",
                "capability_resource_not_encodable_count",
                "capability_three_d_state_unsupported_count",
                "capability_material_unsupported_count",
                "capability_vertex_layout_unsupported_count",
                "cost_policy_decision_count",
                "cost_policy_accepted_count",
                "cost_policy_blocked_count",
                "cost_policy_role_excluded_count",
                "cost_policy_not_native_count",
                "cost_policy_not_submit_candidate_count",
                "cost_policy_missing_upload_handle_count",
                "cost_policy_barrier_required_count",
                "cost_policy_readback_risk_count",
                "cost_policy_fallback_bridge_required_count",
                "cost_policy_cost_command_capacity_count",
                "dry_run_item_count",
                "dry_run_encoded_count",
                "dry_run_blocked_count",
                "dry_run_skipped_count",
                "dry_run_role_excluded_count",
                "dry_run_not_native_count",
                "dry_run_missing_upload_handle_count",
                "dry_run_barrier_required_count",
                "dry_run_readback_risk_count",
                "dry_run_capability_blocker_count",
                "abstract_list_count",
                "abstract_packet_count",
                "abstract_ready_count",
                "abstract_blocked_count",
                "abstract_skipped_count",
                "abstract_ready_for_future_submit_count",
                "abstract_bind_target_count",
                "abstract_bind_resource_count",
                "abstract_barrier_count",
                "abstract_command_count",
                "abstract_role_excluded_count",
                "abstract_missing_upload_handle_count",
                "abstract_barrier_required_count",
                "abstract_readback_risk_count",
                "abstract_capability_blocker_count",
                "abstract_resource_contract_blocker_count",
                "command_list_split_segment_count",
                "command_list_split_ready_count",
                "command_list_split_blocked_count",
                "command_list_split_skipped_count",
                "command_list_split_ready_for_future_submit_count",
                "command_list_split_split_count",
                "command_list_split_continuation_count",
                "command_list_split_rebind_target_count",
                "command_list_split_rebind_resources_count",
                "command_list_split_packet_capacity_count",
                "command_list_split_invalid_policy_count",
                "command_list_split_source_overflow_count",
                "command_list_split_segment_capacity_overflow_count",
                "encode_adapter_item_count",
                "encode_adapter_accepted_count",
                "encode_adapter_blocked_count",
                "encode_adapter_skipped_count",
                "encode_adapter_ready_for_future_submit_count",
                "encode_adapter_continuation_count",
                "encode_adapter_rebind_target_count",
                "encode_adapter_rebind_resources_count",
                "encode_adapter_estimated_packet_count",
                "encode_adapter_estimated_packet_bytes",
                "encode_adapter_source_blocked_count",
                "encode_adapter_source_skipped_count",
                "encode_adapter_missing_callback_count",
                "encode_adapter_adapter_rejected_count",
                "encode_adapter_unsupported_packet_count",
                "encode_adapter_command_list_unavailable_count",
                "encode_adapter_source_overflow_count",
                "encode_adapter_report_capacity_overflow_count",
                "fallback_placement_count",
                "fallback_placement_ordered_direct_count",
                "fallback_placement_independent_prerender_count",
                "fallback_placement_bridged_prerender_count",
                "fallback_placement_cache_reuse_candidate_count",
                "fallback_placement_blocked_count",
                "fallback_placement_bridgeable_count",
                "fallback_placement_pre_renderable_count",
                "fallback_placement_cacheable_count",
                "fallback_placement_preserves_island_count",
                "fallback_placement_barrier_required_count",
                "fallback_placement_readback_required_count",
                "fallback_placement_resource_contract_blocker_count",
                "fallback_placement_abstract_list_not_ready_count",
                "fallback_workspace_budget_item_count",
                "fallback_workspace_budget_fit_count",
                "fallback_workspace_budget_blocked_count",
                "fallback_workspace_budget_skipped_count",
                "fallback_workspace_budget_over_budget_count",
                "fallback_workspace_budget_bridgeable_count",
                "fallback_workspace_budget_pre_renderable_count",
                "fallback_workspace_budget_cacheable_count",
                "fallback_workspace_budget_preserves_island_count",
                "fallback_workspace_budget_temporary_bytes",
                "fallback_workspace_budget_synthetic_composite_count",
                "fallback_workspace_budget_placement_blocked_count",
                "fallback_workspace_budget_temporary_over_budget_count",
                "fallback_workspace_budget_composite_over_budget_count",
            ):
                role_totals[key] += int(preview.get(key, 0) or 0)
            if preview.get("resource_requirement_overflow"):
                role_totals["resource_requirement_overflow_count"] += 1
            if preview.get("island_contract_overflow"):
                role_totals["island_contract_overflow_count"] += 1
            if preview.get("island_contract_requirement_overflow"):
                role_totals["island_contract_requirement_overflow_count"] += 1
            if preview.get("capability_rule_overflow"):
                role_totals["capability_rule_overflow_count"] += 1
            if preview.get("cost_policy_decision_overflow"):
                role_totals["cost_policy_decision_overflow_count"] += 1
            if preview.get("dry_run_item_overflow"):
                role_totals["dry_run_item_overflow_count"] += 1
            if preview.get("abstract_list_overflow"):
                role_totals["abstract_list_overflow_count"] += 1
            if preview.get("abstract_packet_overflow"):
                role_totals["abstract_packet_overflow_count"] += 1
            if preview.get("command_list_split_segment_overflow"):
                role_totals["command_list_split_segment_overflow_count"] += 1
            if preview.get("encode_adapter_report_overflow"):
                role_totals["encode_adapter_report_overflow_count"] += 1
            if preview.get("fallback_placement_overflow"):
                role_totals["fallback_placement_overflow_count"] += 1
            if preview.get("fallback_placement_source_plan_overflow"):
                role_totals[
                    "fallback_placement_source_plan_overflow_count"
                ] += 1
            if preview.get("fallback_workspace_budget_report_overflow"):
                role_totals[
                    "fallback_workspace_budget_report_overflow_count"
                ] += 1
            native_hardware_count = int(
                preview.get("native_hardware_count", 0) or 0
            )
            native_island_count = int(
                preview.get("native_island_count", 0) or 0
            )
            if candidate_for_hardware:
                role_totals[
                    "candidate_native_hardware_count"
                ] += native_hardware_count
                role_totals[
                    "candidate_native_island_count"
                ] += native_island_count
                role_totals["candidate_submit_count"] += int(
                    preview.get("submit_candidate_count", 0) or 0
                )
            elif records_diagnostics:
                role_totals[
                    "diagnostic_native_hardware_count"
                ] += native_hardware_count
                role_totals[
                    "diagnostic_native_island_count"
                ] += native_island_count
                role_totals["diagnostic_submit_count"] += int(
                    preview.get("submit_candidate_count", 0) or 0
                )
            if (
                preview.get("chain_overflow")
                or preview.get("island_overflow")
                or preview.get("resource_requirement_overflow")
                or preview.get("island_contract_overflow")
                or preview.get("island_contract_requirement_overflow")
                or preview.get("capability_rule_overflow")
                or preview.get("cost_policy_decision_overflow")
                or preview.get("cost_policy_readiness_overflow")
                or preview.get("cost_policy_requirement_overflow")
                or preview.get("cost_policy_chain_overflow")
                or preview.get("cost_policy_source_plan_overflow")
                or preview.get("dry_run_item_overflow")
                or preview.get("abstract_list_overflow")
                or preview.get("abstract_packet_overflow")
                or preview.get("command_list_split_segment_overflow")
                or preview.get("encode_adapter_report_overflow")
                or preview.get("fallback_placement_overflow")
                or preview.get("fallback_placement_source_plan_overflow")
            ):
                preview_scene_overflow = True
        if preview_scene_error:
            backend_preview_error_scenes.append(name)
        if preview_scene_real_submit:
            backend_preview_real_submit_scenes.append(name)
        if preview_scene_overflow:
            backend_preview_overflow_scenes.append(name)

        event_kinds = scene.get("event_kind_counts", {})
        if (
            stats.get("fallback_independent", 0)
            or stats.get("fallback_ordered_direct", 0)
            or stats.get("fallback_surface_count", 0)
            or graph_stats.get("fallback_surface_count", 0)
            or event_kinds.get("fallback_surface", 0)
            or event_kinds.get("synthetic_composite", 0)
        ):
            fallback_scenes.append(name)

        if (
            graph_stats.get("hazard_count", 0)
            or graph_stats.get("same_pass_feedback_count", 0)
            or graph_stats.get("future_feedback_count", 0)
            or graph_stats.get("stale_feedback_count", 0)
            or graph_stats.get("anonymous_feedback_count", 0)
            or event_kinds.get("resource_hazard", 0)
        ):
            resource_hazard_scenes.append(name)

        if (
            _has_overflow_values(stats)
            or _has_overflow_values(graph_stats)
            or name in schedule_overflow_scenes
            or name in chain_overflow_scenes
            or name in source_pass_overflow_scenes
            or name in island_overflow_scenes
            or name in island_chain_overflow_scenes
            or name in island_source_plan_overflow_scenes
            or name in island_fallback_overflow_scenes
            or name in readiness_overflow_scenes
            or name in readiness_chain_overflow_scenes
            or name in readiness_source_plan_overflow_scenes
            or name in requirement_overflow_scenes
            or name in requirement_chain_overflow_scenes
            or name in requirement_source_plan_overflow_scenes
            or name in requirement_fallback_overflow_scenes
            or name in capability_rule_overflow_scenes
            or name in capability_rule_source_pass_overflow_scenes
            or name in cost_policy_decision_overflow_scenes
            or name in cost_policy_readiness_overflow_scenes
            or name in cost_policy_requirement_overflow_scenes
            or name in cost_policy_chain_overflow_scenes
            or name in cost_policy_source_plan_overflow_scenes
            or name in dry_run_overflow_scenes
            or name in abstract_list_overflow_scenes
            or name in command_list_split_overflow_scenes
            or name in encode_adapter_overflow_scenes
            or name in fallback_placement_overflow_scenes
            or name in backend_preview_overflow_scenes
            or event_kinds.get("overflow", 0)
            or any("overflow" in key for key in scene.get("flag_counts", {}))
        ):
            overflow_scenes.append(name)

        event_count = int(scene.get("event_count", 0))
        if event_count > max_event_count:
            max_event_count = event_count
            max_event_scene = name

    return {
        "profiles": dict(sorted(profiles.items())),
        "event_kind_totals": dict(sorted(event_kind_totals.items())),
        "flag_totals": dict(sorted(flag_totals.items())),
        "plan_stat_totals": dict(sorted(plan_stat_totals.items())),
        "graph_stat_totals": dict(sorted(graph_stat_totals.items())),
        "fallback_scenes": fallback_scenes,
        "resource_hazard_scenes": resource_hazard_scenes,
        "scheduled_graph_scene_count": len(schedule_scenes),
        "schedule_dependency_total": schedule_dependency_total,
        "schedule_step_total": schedule_step_total,
        "schedule_scenes": schedule_scenes,
        "schedule_overflow_scenes": schedule_overflow_scenes,
        "schedule_cycle_scenes": schedule_cycle_scenes,
        "chain_stat_totals": dict(sorted(chain_stat_totals.items())),
        "chain_scene_count": len(chain_scenes),
        "chain_scenes": chain_scenes,
        "graph_chain_scenes": graph_chain_scenes,
        "chain_overflow_scenes": chain_overflow_scenes,
        "source_pass_overflow_scenes": source_pass_overflow_scenes,
        "island_stat_totals": dict(sorted(island_stat_totals.items())),
        "island_scene_count": len(island_scenes),
        "island_scenes": island_scenes,
        "graph_island_scenes": graph_island_scenes,
        "bridged_island_scenes": bridged_island_scenes,
        "island_overflow_scenes": island_overflow_scenes,
        "island_chain_overflow_scenes": island_chain_overflow_scenes,
        "island_source_plan_overflow_scenes": island_source_plan_overflow_scenes,
        "island_fallback_overflow_scenes": island_fallback_overflow_scenes,
        "readiness_stat_totals": dict(sorted(readiness_stat_totals.items())),
        "readiness_scene_count": len(readiness_scenes),
        "readiness_scenes": readiness_scenes,
        "graph_readiness_scenes": graph_readiness_scenes,
        "readiness_overflow_scenes": readiness_overflow_scenes,
        "readiness_chain_overflow_scenes": readiness_chain_overflow_scenes,
        "readiness_source_plan_overflow_scenes": readiness_source_plan_overflow_scenes,
        "resource_requirement_stat_totals": dict(
            sorted(requirement_stat_totals.items())
        ),
        "resource_requirement_scene_count": len(requirement_scenes),
        "resource_requirement_scenes": requirement_scenes,
        "graph_resource_requirement_scenes": graph_requirement_scenes,
        "resource_requirement_overflow_scenes": requirement_overflow_scenes,
        "resource_requirement_chain_overflow_scenes": requirement_chain_overflow_scenes,
        "resource_requirement_source_plan_overflow_scenes": requirement_source_plan_overflow_scenes,
        "resource_requirement_fallback_overflow_scenes": requirement_fallback_overflow_scenes,
        "island_resource_contract_stat_totals": dict(
            sorted(island_contract_stat_totals.items())
        ),
        "island_resource_contract_scene_count": len(island_contract_scenes),
        "island_resource_contract_scenes": island_contract_scenes,
        "graph_island_resource_contract_scenes": graph_island_contract_scenes,
        "island_resource_contract_overflow_scenes": island_contract_overflow_scenes,
        "island_resource_contract_requirement_overflow_scenes":
            island_contract_requirement_overflow_scenes,
        "island_resource_contract_chain_overflow_scenes":
            island_contract_chain_overflow_scenes,
        "island_resource_contract_source_plan_overflow_scenes":
            island_contract_source_plan_overflow_scenes,
        "island_resource_contract_fallback_bridge_overflow_scenes":
            island_contract_fallback_bridge_overflow_scenes,
        "capability_rule_stat_totals": dict(
            sorted(capability_rule_stat_totals.items())
        ),
        "capability_rule_scene_count": len(capability_rule_scenes),
        "capability_rule_scenes": capability_rule_scenes,
        "graph_capability_rule_scenes": graph_capability_rule_scenes,
        "capability_rule_overflow_scenes": capability_rule_overflow_scenes,
        "capability_rule_source_pass_overflow_scenes": capability_rule_source_pass_overflow_scenes,
        "cost_policy_stat_totals": dict(sorted(cost_policy_stat_totals.items())),
        "cost_policy_scene_count": len(cost_policy_scenes),
        "cost_policy_scenes": cost_policy_scenes,
        "graph_cost_policy_scenes": graph_cost_policy_scenes,
        "cost_policy_decision_overflow_scenes": cost_policy_decision_overflow_scenes,
        "cost_policy_readiness_overflow_scenes": cost_policy_readiness_overflow_scenes,
        "cost_policy_requirement_overflow_scenes": cost_policy_requirement_overflow_scenes,
        "cost_policy_chain_overflow_scenes": cost_policy_chain_overflow_scenes,
        "cost_policy_source_plan_overflow_scenes": cost_policy_source_plan_overflow_scenes,
        "dry_run_encode_stat_totals": dict(sorted(dry_run_stat_totals.items())),
        "dry_run_encode_scene_count": len(dry_run_scenes),
        "dry_run_encode_scenes": dry_run_scenes,
        "graph_dry_run_encode_scenes": graph_dry_run_scenes,
        "dry_run_encode_overflow_scenes": dry_run_overflow_scenes,
        "abstract_command_list_stat_totals": dict(
            sorted(abstract_list_stat_totals.items())
        ),
        "abstract_command_list_scene_count": len(abstract_list_scenes),
        "abstract_command_list_scenes": abstract_list_scenes,
        "graph_abstract_command_list_scenes": graph_abstract_list_scenes,
        "abstract_command_list_overflow_scenes": abstract_list_overflow_scenes,
        "command_list_split_stat_totals": dict(
            sorted(command_list_split_stat_totals.items())
        ),
        "command_list_split_scene_count": len(command_list_split_scenes),
        "command_list_split_scenes": command_list_split_scenes,
        "graph_command_list_split_scenes": graph_command_list_split_scenes,
        "command_list_split_overflow_scenes":
            command_list_split_overflow_scenes,
        "encode_adapter_stat_totals": dict(
            sorted(encode_adapter_stat_totals.items())
        ),
        "encode_adapter_scene_count": len(encode_adapter_scenes),
        "encode_adapter_scenes": encode_adapter_scenes,
        "graph_encode_adapter_scenes": graph_encode_adapter_scenes,
        "encode_adapter_overflow_scenes": encode_adapter_overflow_scenes,
        "fallback_placement_stat_totals": dict(
            sorted(fallback_placement_stat_totals.items())
        ),
        "fallback_placement_scene_count": len(fallback_placement_scenes),
        "fallback_placement_scenes": fallback_placement_scenes,
        "graph_fallback_placement_scenes": graph_fallback_placement_scenes,
        "fallback_placement_overflow_scenes":
            fallback_placement_overflow_scenes,
        "fallback_workspace_budget_stat_totals": dict(
            sorted(fallback_workspace_budget_stat_totals.items())
        ),
        "fallback_workspace_budget_scene_count": len(
            fallback_workspace_budget_scenes
        ),
        "fallback_workspace_budget_scenes": fallback_workspace_budget_scenes,
        "graph_fallback_workspace_budget_scenes":
            graph_fallback_workspace_budget_scenes,
        "fallback_workspace_budget_overflow_scenes":
            fallback_workspace_budget_overflow_scenes,
        "selected_execution_stat_totals": dict(
            sorted(selected_execution_stat_totals.items())
        ),
        "selected_execution_scene_count": len(selected_execution_scenes),
        "selected_execution_scenes": selected_execution_scenes,
        "selected_execution_status_counts": dict(
            sorted(selected_execution_status_counts.items())
        ),
        "selected_execution_selected_role_counts": dict(
            sorted(selected_execution_selected_role_counts.items())
        ),
        "selected_execution_primary_reason_counts": dict(
            sorted(selected_execution_primary_reason_counts.items())
        ),
        "selected_execution_unit_blocker_totals": dict(
            sorted(selected_execution_unit_blocker_totals.items())
        ),
        "selected_execution_workspace_budget_stat_totals": dict(
            sorted(selected_execution_workspace_budget_stat_totals.items())
        ),
        "selected_execution_workspace_budget_scene_count": len(
            selected_execution_workspace_budget_scenes
        ),
        "selected_execution_workspace_budget_scenes":
            selected_execution_workspace_budget_scenes,
        "selected_execution_workspace_budget_overflow_scenes":
            selected_execution_workspace_budget_overflow_scenes,
        "selected_execution_real_submit_scenes":
            selected_execution_real_submit_scenes,
        "selected_execution_preview_error_scenes":
            selected_execution_preview_error_scenes,
        "selected_execution_preview_overflow_scenes":
            selected_execution_preview_overflow_scenes,
        "backend_preview_role_totals": dict(
            sorted(
                (role, dict(sorted(totals.items())))
                for role, totals in backend_preview_role_totals.items()
            )
        ),
        "backend_preview_role_semantics": dict(
            sorted(backend_preview_role_semantics.items())
        ),
        "backend_candidate_scorecard": build_backend_candidate_scorecard(
            len(summary_scenes),
            backend_preview_role_totals,
            backend_preview_role_semantics,
            backend_preview_error_scenes,
            backend_preview_overflow_scenes,
            backend_preview_real_submit_scenes,
        ),
        "backend_candidate_selection": build_backend_candidate_selection(
            summary_scenes
        ),
        "backend_preview_error_scenes": backend_preview_error_scenes,
        "backend_preview_real_submit_scenes": backend_preview_real_submit_scenes,
        "backend_preview_overflow_scenes": backend_preview_overflow_scenes,
        "overflow_scenes": overflow_scenes,
        "max_event_count": max_event_count,
        "max_event_scene": max_event_scene,
    }


def _compact_diagnostic_value(value):
    if isinstance(value, dict):
        return {"type": "object", "keys": sorted(value.keys())}
    if isinstance(value, list):
        return {"type": "array", "len": len(value)}
    return value


def _diagnostic_event_context(root: dict, path: str) -> dict:
    marker = "$.events["
    start = path.find(marker)
    if start < 0:
        return {}
    index_start = start + len(marker)
    index_end = path.find("]", index_start)
    if index_end < 0:
        return {}
    try:
        event_index = int(path[index_start:index_end])
    except ValueError:
        return {}
    events = root.get("events", [])
    if event_index < 0 or event_index >= len(events):
        return {"event_index": event_index}
    event = events[event_index]
    if not isinstance(event, dict):
        return {"event_index": event_index}
    return {
        "event_index": event_index,
        "event_kind": event.get("kind"),
        "event_kind_name": event.get("kind_name"),
        "pass_index": event.get("pass_index"),
        "op_index": event.get("op_index"),
        "command_kind": event.get("command_kind"),
    }


def diff_diagnostics(clang_value, rust_value, path: str = "$",
                     max_diffs: int = MAX_DIAGNOSTIC_DIFFS) -> list[dict]:
    diffs: list[dict] = []
    clang_root = clang_value if isinstance(clang_value, dict) else {}
    rust_root = rust_value if isinstance(rust_value, dict) else {}

    def append_diff(current_path: str, mismatch: str, clang, rust) -> None:
        context = (
            _diagnostic_event_context(clang_root, current_path)
            or _diagnostic_event_context(rust_root, current_path)
        )
        diff = {
            "path": current_path,
            "type": mismatch,
            "mismatch": mismatch,
            "clang": _compact_diagnostic_value(clang),
            "rust": _compact_diagnostic_value(rust),
            "clang_type": type(clang).__name__,
            "rust_type": type(rust).__name__,
        }
        if context:
            diff["context"] = context
        diffs.append(diff)

    def walk(a, b, current_path: str) -> None:
        if len(diffs) >= max_diffs:
            return
        if type(a) is not type(b):
            append_diff(current_path, "type_mismatch", a, b)
            return
        if isinstance(a, dict):
            keys = sorted(set(a.keys()) | set(b.keys()))
            for key in keys:
                child_path = f"{current_path}.{key}"
                if key not in a:
                    append_diff(child_path, "missing_from_clang",
                                "<missing>", b[key])
                elif key not in b:
                    append_diff(child_path, "missing_from_rust",
                                a[key], "<missing>")
                else:
                    walk(a[key], b[key], child_path)
                if len(diffs) >= max_diffs:
                    return
            return
        if isinstance(a, list):
            length = max(len(a), len(b))
            for index in range(length):
                child_path = f"{current_path}[{index}]"
                if index >= len(a):
                    append_diff(child_path, "missing_from_clang",
                                "<missing>", b[index])
                elif index >= len(b):
                    append_diff(child_path, "missing_from_rust",
                                a[index], "<missing>")
                else:
                    walk(a[index], b[index], child_path)
                if len(diffs) >= max_diffs:
                    return
            return
        if a != b:
            append_diff(current_path, "value_mismatch", a, b)

    walk(clang_value, rust_value, path)
    return diffs


def write_diagnostic_diff(out_dir: Path, scene: dict, clang_normalized: dict,
                          rust_normalized: dict) -> Path:
    diff = {
        "version": 1,
        "format": "FGFX generated diagnostics normalized diff",
        "strict": True,
        "scene": scene["name"],
        "profile": scene["profile"],
        "clang_normalized_sha256": diagnostics_sha256(clang_normalized),
        "rust_normalized_sha256": diagnostics_sha256(rust_normalized),
        "max_diffs": MAX_DIAGNOSTIC_DIFFS,
        "diffs": diff_diagnostics(clang_normalized, rust_normalized),
    }
    path = out_dir / "diagnostics.diff.json"
    path.write_text(json.dumps(diff, indent=2) + "\n", encoding="utf-8")
    return path


def check_diagnostics(c_dump: Path, rust_dump: Path, out_dir: Path) -> None:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    clang_dir = out_dir / "clang"
    rust_dir = out_dir / "rust"
    compare_scenes = []
    summary_scenes = []

    clang_dir.mkdir(parents=True, exist_ok=True)
    rust_dir.mkdir(parents=True, exist_ok=True)

    for scene in scenes:
        name = scene["name"]
        diag_name = scene_diag_name(name)
        c_diag = clang_dir / diag_name
        r_diag = rust_dir / diag_name

        run_diag(c_dump, name, c_diag)
        run_diag(rust_dump, name, r_diag)

        with c_diag.open("r", encoding="utf-8") as f:
            clang_json = json.load(f)
        with r_diag.open("r", encoding="utf-8") as f:
            rust_json = json.load(f)

        try:
            validate_diagnostics(clang_json, f"{name} clang")
            validate_diagnostics(rust_json, f"{name} rust")
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc

        clang_normalized = normalize_diagnostics(clang_json)
        rust_normalized = normalize_diagnostics(rust_json)
        normalized_sha256 = diagnostics_sha256(clang_normalized)
        diagnostics_match = clang_normalized == rust_normalized
        if not diagnostics_match:
            diff_path = write_diagnostic_diff(
                out_dir, scene, clang_normalized, rust_normalized
            )
            raise SystemExit(
                f"{name} diagnostics do not match; diff: {diff_path}"
            )

        compare_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "diag_json": diag_name,
                "clang_diag_sha256": sha256_file(c_diag),
                "rust_diag_sha256": sha256_file(r_diag),
                "normalized_sha256": normalized_sha256,
                "diagnostics_match": diagnostics_match,
            }
        )
        summary_scenes.append(
            diagnostics_summary(scene, clang_normalized, normalized_sha256)
        )

    compare = {
        "version": 1,
        "format": "FGFX generated diagnostics C/Rust normalized comparison",
        "strict": True,
        "scene_count": len(compare_scenes),
        "diagnostics_match": all(
            scene["diagnostics_match"] for scene in compare_scenes
        ),
        "scenes": compare_scenes,
    }
    compare_path = out_dir / "diagnostics.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    summary = {
        "version": 1,
        "format": "FGFX generated diagnostics summary",
        "strict": True,
        "scene_count": len(summary_scenes),
        "diagnostics_match": compare["diagnostics_match"],
        "aggregate": diagnostics_aggregate_summary(summary_scenes),
        "scenes": summary_scenes,
    }
    summary_path = out_dir / "diagnostics.summary.json"
    summary_path.write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Diagnostics check passed for {len(compare_scenes)} scenes")
    print(f"Diagnostics compare manifest: {compare_path}")
    print(f"Diagnostics summary: {summary_path}")


def check_all(c_dump: Path, rust_dump: Path, out_dir: Path,
              diag: bool = False) -> None:
    if out_dir.exists():
        compare_path = out_dir / "manifest.compare.json"
        if compare_path.exists():
            compare_path.unlink()

    clang_actual = check_golden(c_dump, out_dir / "clang")
    rust_actual = check_golden(rust_dump, out_dir / "rust")
    write_compare_manifest(out_dir, clang_actual, rust_actual)
    if diag:
        check_diagnostics(c_dump, rust_dump, out_dir)


def existing_tool(path: str) -> Path:
    tool = (ROOT / path).resolve() if not Path(path).is_absolute() else Path(path)
    if not tool.exists():
        raise argparse.ArgumentTypeError(f"tool does not exist: {tool}")
    return tool


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)

    update = sub.add_parser("update")
    update.add_argument("--c-dump", type=existing_tool, required=True)
    update.add_argument("--rust-dump", type=existing_tool, required=True)

    check_c = sub.add_parser("check-c")
    check_c.add_argument("--dump", type=existing_tool, required=True)
    check_c.add_argument("--out-dir", type=Path,
                         default=DEFAULT_CHECK_DIR / "clang")

    check_rust = sub.add_parser("check-rust")
    check_rust.add_argument("--dump", type=existing_tool, required=True)
    check_rust.add_argument("--out-dir", type=Path,
                            default=DEFAULT_CHECK_DIR / "rust")

    check_all_cmd = sub.add_parser("check-all")
    check_all_cmd.add_argument("--c-dump", type=existing_tool, required=True)
    check_all_cmd.add_argument("--rust-dump", type=existing_tool,
                               required=True)
    check_all_cmd.add_argument("--out-dir", type=Path,
                               default=DEFAULT_CHECK_DIR)
    check_all_cmd.add_argument("--diag", action="store_true")

    args = parser.parse_args()
    if args.cmd == "update":
        update_golden(args.c_dump, args.rust_dump)
    elif args.cmd in {"check-c", "check-rust"}:
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_golden(args.dump, out_dir)
    elif args.cmd == "check-all":
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_all(args.c_dump, args.rust_dump, out_dir, args.diag)


if __name__ == "__main__":
    main()
