use super::*;

pub(super) fn dry_run_add_blocker(item: &mut DryRunEncodeItem, blocker: DryRunEncodeBlocker) {
    if blocker == DryRunEncodeBlocker::None {
        return;
    }
    if item.primary_blocker == DryRunEncodeBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

pub(super) fn dry_run_add_blocker_summary(
    report: &mut DryRunEncodeReport,
    blocker: DryRunEncodeBlocker,
) {
    match blocker {
        DryRunEncodeBlocker::None => {}
        DryRunEncodeBlocker::RoleExcluded => report.role_excluded_count += 1,
        DryRunEncodeBlocker::NotNative => report.not_native_count += 1,
        DryRunEncodeBlocker::CostPolicyBlocked => report.cost_policy_blocked_count += 1,
        DryRunEncodeBlocker::MissingUploadHandle => report.missing_upload_handle_count += 1,
        DryRunEncodeBlocker::BarrierRequired => report.barrier_required_count += 1,
        DryRunEncodeBlocker::ReadbackRisk => report.readback_risk_count += 1,
        DryRunEncodeBlocker::FallbackBridgeRequired => report.fallback_bridge_required_count += 1,
        DryRunEncodeBlocker::CapabilityBlocker => report.capability_blocker_count += 1,
        DryRunEncodeBlocker::ResourceRequirementBlocker => {
            report.resource_requirement_blocker_count += 1
        }
        DryRunEncodeBlocker::CommandListUnavailable => report.command_list_unavailable_count += 1,
        DryRunEncodeBlocker::CommandCapacity => report.command_capacity_count += 1,
        DryRunEncodeBlocker::StateNotEncodable => report.state_not_encodable_count += 1,
        DryRunEncodeBlocker::UnsupportedOp => report.unsupported_op_count += 1,
        DryRunEncodeBlocker::ValidationFailed => report.validation_failed_count += 1,
        DryRunEncodeBlocker::SourceOverflow => report.source_overflow_count += 1,
        DryRunEncodeBlocker::ReportOverflow => report.report_overflow_count += 1,
    }
}

pub(super) fn dry_run_add_cost_reason(item: &mut DryRunEncodeItem, reason: CostPolicyReason) {
    match reason {
        CostPolicyReason::None => {}
        CostPolicyReason::RoleExcluded => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::RoleExcluded)
        }
        CostPolicyReason::NotNative => dry_run_add_blocker(item, DryRunEncodeBlocker::NotNative),
        CostPolicyReason::MissingUploadHandle => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::MissingUploadHandle)
        }
        CostPolicyReason::BarrierRequired => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::BarrierRequired)
        }
        CostPolicyReason::ReadbackRisk => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::ReadbackRisk)
        }
        CostPolicyReason::FallbackBridgeRequired => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::FallbackBridgeRequired)
        }
        CostPolicyReason::CostCommandCapacity => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CommandCapacity)
        }
        CostPolicyReason::ReadinessOverflow
        | CostPolicyReason::ResourceRequirementOverflow
        | CostPolicyReason::ChainOverflow
        | CostPolicyReason::SourcePlanOverflow => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::SourceOverflow)
        }
        CostPolicyReason::NotSubmitCandidate
        | CostPolicyReason::CostSubmit
        | CostPolicyReason::CostContextRestart
        | CostPolicyReason::CostTargetSwitch
        | CostPolicyReason::CostResourceBind
        | CostPolicyReason::CostStateChange
        | CostPolicyReason::CostBarrierCacheOwnership
        | CostPolicyReason::CostFallbackAllocation
        | CostPolicyReason::CostFallbackComposite => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CostPolicyBlocked)
        }
    }
}

pub(super) fn dry_run_add_capability_blocker(
    item: &mut DryRunEncodeItem,
    blocker: CapabilityBlocker,
) {
    if blocker == CapabilityBlocker::None {
        return;
    }
    dry_run_add_blocker(item, DryRunEncodeBlocker::CapabilityBlocker);
    match blocker {
        CapabilityBlocker::None => {}
        CapabilityBlocker::CommandListUnavailable => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CommandListUnavailable)
        }
        CapabilityBlocker::StateNotEncodable => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::StateNotEncodable)
        }
        CapabilityBlocker::ValidationFailed => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::ValidationFailed)
        }
        CapabilityBlocker::ProfileDisabled
        | CapabilityBlocker::OpUnsupported
        | CapabilityBlocker::SourceFormatUnsupported
        | CapabilityBlocker::TargetFormatUnsupported
        | CapabilityBlocker::BlendModeUnsupported
        | CapabilityBlocker::ResourceNotEncodable
        | CapabilityBlocker::ThreeDStateUnsupported
        | CapabilityBlocker::MaterialUnsupported
        | CapabilityBlocker::VertexLayoutUnsupported
        | CapabilityBlocker::TextureFeedbackUnsupported => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::UnsupportedOp)
        }
    }
}

pub(super) fn dry_run_add_cost_policy_blockers(
    item: &mut DryRunEncodeItem,
    decision: &CostPolicyDecision,
) {
    if !decision.accepted {
        dry_run_add_blocker(item, DryRunEncodeBlocker::CostPolicyBlocked);
    }
    for reason in COST_POLICY_REASONS {
        if decision.reason_mask & reason.bit() != 0 {
            dry_run_add_cost_reason(item, reason);
        }
    }
}

pub(super) fn dry_run_requirement_count(
    requirements: &ResourceRequirementManifest,
    chain_index: u32,
) -> u32 {
    requirements
        .items
        .iter()
        .filter(|item| item.chain_index == chain_index)
        .count() as u32
}

pub(super) fn dry_run_add_requirement_blockers(
    item: &mut DryRunEncodeItem,
    requirements: &ResourceRequirementManifest,
    chain_index: u32,
) {
    for requirement in requirements
        .items
        .iter()
        .filter(|requirement| requirement.chain_index == chain_index)
    {
        match requirement.kind {
            ResourceRequirementKind::UploadHandle => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::MissingUploadHandle);
            }
            ResourceRequirementKind::Barrier => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::BarrierRequired);
            }
            ResourceRequirementKind::ReadbackRisk => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::ReadbackRisk);
            }
            ResourceRequirementKind::FallbackSurface
            | ResourceRequirementKind::SyntheticComposite => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::FallbackBridgeRequired);
            }
            ResourceRequirementKind::GpuReadResource | ResourceRequirementKind::GpuWriteTarget => {}
        }
    }
}

pub(super) fn dry_run_rule_in_chain(rule: &CapabilityRule, chain: &CommandChain) -> bool {
    rule.graph_pass_index == chain.graph_pass_index
        && rule.op_index >= chain.first_op
        && rule.op_index - chain.first_op < chain.op_count
}

pub(super) fn dry_run_add_capability_blockers(
    item: &mut DryRunEncodeItem,
    rules: &CapabilityRuleReport,
    chain: &CommandChain,
) {
    for rule in rules
        .rules
        .iter()
        .filter(|rule| dry_run_rule_in_chain(rule, chain))
    {
        item.capability_blocker_mask |= rule.blocker_mask;
        if !rule.native_supported {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CapabilityBlocker);
        }
        dry_run_add_capability_blocker(item, rule.primary_blocker);
    }
}

pub(super) fn dry_run_add_overflow_blockers(
    item: &mut DryRunEncodeItem,
    report: &DryRunEncodeReport,
) {
    if report.readiness_overflow
        || report.requirement_overflow
        || report.capability_rule_overflow
        || report.cost_policy_overflow
        || report.chain_overflow
        || report.source_plan_overflow
    {
        dry_run_add_blocker(item, DryRunEncodeBlocker::SourceOverflow);
    }
}

pub(super) fn dry_run_add_item_summary(report: &mut DryRunEncodeReport, item: &DryRunEncodeItem) {
    match item.status {
        DryRunEncodeStatus::Encoded => report.encoded_count += 1,
        DryRunEncodeStatus::Blocked => report.blocked_count += 1,
        DryRunEncodeStatus::Skipped => report.skipped_count += 1,
    }
    for blocker in [
        DryRunEncodeBlocker::RoleExcluded,
        DryRunEncodeBlocker::NotNative,
        DryRunEncodeBlocker::CostPolicyBlocked,
        DryRunEncodeBlocker::MissingUploadHandle,
        DryRunEncodeBlocker::BarrierRequired,
        DryRunEncodeBlocker::ReadbackRisk,
        DryRunEncodeBlocker::FallbackBridgeRequired,
        DryRunEncodeBlocker::CapabilityBlocker,
        DryRunEncodeBlocker::ResourceRequirementBlocker,
        DryRunEncodeBlocker::CommandListUnavailable,
        DryRunEncodeBlocker::CommandCapacity,
        DryRunEncodeBlocker::StateNotEncodable,
        DryRunEncodeBlocker::UnsupportedOp,
        DryRunEncodeBlocker::ValidationFailed,
        DryRunEncodeBlocker::SourceOverflow,
        DryRunEncodeBlocker::ReportOverflow,
    ] {
        if item.blocker_mask & blocker.bit() != 0 {
            dry_run_add_blocker_summary(report, blocker);
        }
    }
    report.estimated_command_count += item.estimated_command_count;
    report.estimated_command_bytes += item.estimated_command_bytes;
}

pub(super) fn dry_run_encode_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirements: &ResourceRequirementManifest,
    capability_rules: &CapabilityRuleReport,
    cost_policy: &CostPolicyReport,
    item_capacity: usize,
) -> FgfxResult<DryRunEncodeReport> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared dry-run encode needs one readiness item per chain",
        ));
    }
    if cost_policy.decisions.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared dry-run encode needs one cost-policy decision per chain",
        ));
    }

    let mut report = DryRunEncodeReport::new(item_capacity);
    report.readiness_overflow = readiness.readiness_overflow;
    report.requirement_overflow = requirements.requirement_overflow;
    report.capability_rule_overflow = capability_rules.rule_overflow;
    report.cost_policy_overflow = cost_policy.decision_overflow;
    report.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || readiness.chain_overflow
        || requirements.chain_overflow
        || cost_policy.chain_overflow;
    report.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow
        || requirements.source_plan_overflow
        || capability_rules.source_pass_overflow
        || cost_policy.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        let ready = &readiness.items[chain_index];
        let decision = &cost_policy.decisions[chain_index];
        if ready.chain_index != chain_index as u32 || decision.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared dry-run encode chain indexes are invalid",
            ));
        }
        if report.items.len() == item_capacity {
            report.item_overflow = true;
            report.report_overflow_count += 1;
            return Ok(report);
        }

        let mut item = DryRunEncodeItem {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            status: DryRunEncodeStatus::Skipped,
            primary_blocker: DryRunEncodeBlocker::None,
            blocker_mask: 0,
            cost_policy_accepted: decision.accepted,
            cost_policy_reason_mask: decision.reason_mask,
            capability_blocker_mask: 0,
            resource_requirement_count: dry_run_requirement_count(requirements, chain_index as u32),
            estimated_command_count: chain.op_count
                + chain.barrier_count
                + chain.fallback_surface_count
                + chain.synthetic_composite_count
                + decision.cost_pressure.resource_bind
                + decision.cost_pressure.state_change,
            estimated_command_bytes: 0,
            cost_pressure: decision.cost_pressure,
        };
        item.estimated_command_bytes = item.estimated_command_count * 16;

        dry_run_add_cost_policy_blockers(&mut item, decision);
        dry_run_add_requirement_blockers(&mut item, requirements, chain_index as u32);
        dry_run_add_capability_blockers(&mut item, capability_rules, chain);
        dry_run_add_overflow_blockers(&mut item, &report);

        let role_excluded = item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0;
        let not_native = chain.kind != CommandChainKind::NativeHardware
            || item.blocker_mask & DryRunEncodeBlocker::NotNative.bit() != 0;
        item.status = if item.blocker_mask == 0
            && decision.accepted
            && chain.kind == CommandChainKind::NativeHardware
        {
            DryRunEncodeStatus::Encoded
        } else if role_excluded || not_native {
            DryRunEncodeStatus::Skipped
        } else {
            DryRunEncodeStatus::Blocked
        };

        dry_run_add_item_summary(&mut report, &item);
        report.items.push(item);
    }

    Ok(report)
}
