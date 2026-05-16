use super::*;

pub(super) const COST_POLICY_REASONS: [CostPolicyReason; 20] = [
    CostPolicyReason::RoleExcluded,
    CostPolicyReason::NotNative,
    CostPolicyReason::NotSubmitCandidate,
    CostPolicyReason::MissingUploadHandle,
    CostPolicyReason::BarrierRequired,
    CostPolicyReason::ReadbackRisk,
    CostPolicyReason::FallbackBridgeRequired,
    CostPolicyReason::CostSubmit,
    CostPolicyReason::CostContextRestart,
    CostPolicyReason::CostTargetSwitch,
    CostPolicyReason::CostResourceBind,
    CostPolicyReason::CostStateChange,
    CostPolicyReason::CostBarrierCacheOwnership,
    CostPolicyReason::CostFallbackAllocation,
    CostPolicyReason::CostFallbackComposite,
    CostPolicyReason::CostCommandCapacity,
    CostPolicyReason::ReadinessOverflow,
    CostPolicyReason::ResourceRequirementOverflow,
    CostPolicyReason::ChainOverflow,
    CostPolicyReason::SourcePlanOverflow,
];

pub(super) fn cost_policy_add_reason(decision: &mut CostPolicyDecision, reason: CostPolicyReason) {
    if reason == CostPolicyReason::None {
        return;
    }
    if decision.primary_reason == CostPolicyReason::None {
        decision.primary_reason = reason;
    }
    decision.reason_mask |= reason.bit();
}

pub(super) fn cost_policy_requirement_count(
    requirements: &ResourceRequirementManifest,
    chain_index: u32,
) -> u32 {
    requirements
        .items
        .iter()
        .filter(|item| item.chain_index == chain_index)
        .count() as u32
}

pub(super) fn cost_policy_add_reason_summary(
    report: &mut CostPolicyReport,
    reason: CostPolicyReason,
) {
    match reason {
        CostPolicyReason::None => {}
        CostPolicyReason::RoleExcluded => report.role_excluded_count += 1,
        CostPolicyReason::NotNative => report.not_native_count += 1,
        CostPolicyReason::NotSubmitCandidate => report.not_submit_candidate_count += 1,
        CostPolicyReason::MissingUploadHandle => report.missing_upload_handle_count += 1,
        CostPolicyReason::BarrierRequired => report.barrier_required_count += 1,
        CostPolicyReason::ReadbackRisk => report.readback_risk_count += 1,
        CostPolicyReason::FallbackBridgeRequired => report.fallback_bridge_required_count += 1,
        CostPolicyReason::CostSubmit => report.cost_submit_count += 1,
        CostPolicyReason::CostContextRestart => report.cost_context_restart_count += 1,
        CostPolicyReason::CostTargetSwitch => report.cost_target_switch_count += 1,
        CostPolicyReason::CostResourceBind => report.cost_resource_bind_count += 1,
        CostPolicyReason::CostStateChange => report.cost_state_change_count += 1,
        CostPolicyReason::CostBarrierCacheOwnership => {
            report.cost_barrier_cache_ownership_count += 1
        }
        CostPolicyReason::CostFallbackAllocation => report.cost_fallback_allocation_count += 1,
        CostPolicyReason::CostFallbackComposite => report.cost_fallback_composite_count += 1,
        CostPolicyReason::CostCommandCapacity => report.cost_command_capacity_count += 1,
        CostPolicyReason::ReadinessOverflow => report.readiness_overflow_count += 1,
        CostPolicyReason::ResourceRequirementOverflow => {
            report.resource_requirement_overflow_count += 1
        }
        CostPolicyReason::ChainOverflow => report.chain_overflow_count += 1,
        CostPolicyReason::SourcePlanOverflow => report.source_plan_overflow_count += 1,
    }
}

pub(super) fn cost_policy_add_summary(
    report: &mut CostPolicyReport,
    decision: &CostPolicyDecision,
) {
    if decision.accepted {
        report.accepted_count += 1;
        return;
    }
    report.blocked_count += 1;
    for reason in COST_POLICY_REASONS {
        if decision.reason_mask & reason.bit() != 0 {
            cost_policy_add_reason_summary(report, reason);
        }
    }
}

pub(super) fn cost_policy_evaluate_pressure(
    decision: &mut CostPolicyDecision,
    policy: &CostPolicy,
) {
    let pressure = decision.cost_pressure;
    if pressure.submit > policy.max_submit {
        cost_policy_add_reason(decision, CostPolicyReason::CostSubmit);
    }
    if pressure.context_restart > policy.max_context_restart {
        cost_policy_add_reason(decision, CostPolicyReason::CostContextRestart);
    }
    if pressure.target_switch > policy.max_target_switch {
        cost_policy_add_reason(decision, CostPolicyReason::CostTargetSwitch);
    }
    if pressure.resource_bind > policy.max_resource_bind {
        cost_policy_add_reason(decision, CostPolicyReason::CostResourceBind);
    }
    if pressure.state_change > policy.max_state_change {
        cost_policy_add_reason(decision, CostPolicyReason::CostStateChange);
    }
    if pressure.barrier_cache_ownership > policy.max_barrier_cache_ownership {
        cost_policy_add_reason(decision, CostPolicyReason::CostBarrierCacheOwnership);
    }
    if pressure.fallback_allocation > policy.max_fallback_allocation {
        cost_policy_add_reason(decision, CostPolicyReason::CostFallbackAllocation);
    }
    if pressure.fallback_composite > policy.max_fallback_composite {
        cost_policy_add_reason(decision, CostPolicyReason::CostFallbackComposite);
    }
    if pressure.command_capacity > policy.max_command_capacity {
        cost_policy_add_reason(decision, CostPolicyReason::CostCommandCapacity);
    }
}

pub(super) fn evaluate_cost_policy_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirements: &ResourceRequirementManifest,
    policy: &CostPolicy,
    decision_capacity: usize,
) -> FgfxResult<CostPolicyReport> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared cost policy needs one readiness item per chain",
        ));
    }

    let mut report = CostPolicyReport::new(decision_capacity);
    report.readiness_overflow = readiness.readiness_overflow;
    report.requirement_overflow = requirements.requirement_overflow;
    report.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || readiness.chain_overflow
        || requirements.chain_overflow;
    report.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow
        || requirements.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        let ready = &readiness.items[chain_index];
        if ready.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared cost policy readiness index is invalid",
            ));
        }
        if report.decisions.len() == decision_capacity {
            report.decision_overflow = true;
            return Ok(report);
        }

        let mut decision = CostPolicyDecision {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            original_submit_candidate: ready.submit_candidate,
            accepted: false,
            primary_reason: CostPolicyReason::None,
            reason_mask: 0,
            needs_upload_handle: ready.needs_upload_handle,
            needs_barrier: ready.needs_barrier,
            has_readback_risk: ready.has_readback_risk,
            fallback_bridgeable: ready.fallback_bridgeable,
            resource_requirement_count: cost_policy_requirement_count(
                requirements,
                chain_index as u32,
            ),
            cost_pressure: ready.cost_pressure,
        };

        if !policy.hardware_candidate {
            cost_policy_add_reason(&mut decision, CostPolicyReason::RoleExcluded);
        }
        if chain.kind != CommandChainKind::NativeHardware {
            cost_policy_add_reason(&mut decision, CostPolicyReason::NotNative);
        }
        if !ready.submit_candidate {
            cost_policy_add_reason(&mut decision, CostPolicyReason::NotSubmitCandidate);
        }
        if ready.needs_upload_handle && !policy.allow_missing_upload_handle {
            cost_policy_add_reason(&mut decision, CostPolicyReason::MissingUploadHandle);
        }
        if ready.needs_barrier && !policy.allow_required_barrier {
            cost_policy_add_reason(&mut decision, CostPolicyReason::BarrierRequired);
        }
        if ready.has_readback_risk && !policy.allow_readback_risk {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ReadbackRisk);
        }
        if ready.fallback_bridgeable && !policy.allow_fallback_bridge_dependency {
            cost_policy_add_reason(&mut decision, CostPolicyReason::FallbackBridgeRequired);
        }
        if readiness.readiness_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ReadinessOverflow);
        }
        if requirements.requirement_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ResourceRequirementOverflow);
        }
        if report.chain_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ChainOverflow);
        }
        if report.source_plan_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::SourcePlanOverflow);
        }
        cost_policy_evaluate_pressure(&mut decision, policy);

        decision.accepted = decision.reason_mask == 0
            && policy.hardware_candidate
            && ready.submit_candidate
            && chain.kind == CommandChainKind::NativeHardware;
        cost_policy_add_summary(&mut report, &decision);
        report.decisions.push(decision);
    }

    Ok(report)
}
