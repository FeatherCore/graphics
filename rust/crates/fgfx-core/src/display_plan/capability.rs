use super::*;

pub(super) fn capability_rule_for_command(
    command: &Command,
    caps: &Caps,
    soft_caps: &Caps,
    state: &PlannerState,
    target: &Surface,
) -> CapabilityRule {
    let state_command = command_is_state(command);
    let mut rule = CapabilityRule {
        graph_pass_index: 0,
        pass_index: u32::MAX,
        op_index: 0,
        command_kind: command_kind_id(command),
        planned_outcome: PlanOutcome::Unsupported,
        native_supported: false,
        soft_supported: false,
        state_command,
        primary_blocker: CapabilityBlocker::None,
        blocker_mask: 0,
    };

    if state_command {
        rule.native_supported = state_command_encodable_for_rules(command, caps);
        rule.soft_supported = state_command_encodable_for_rules(command, soft_caps);
        if !rule.native_supported {
            capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
        }
        return rule;
    }

    rule.native_supported = command_supported_by_caps_state(command, caps, state, target);
    rule.soft_supported = command_supported_by_caps_state(command, soft_caps, state, target);
    if rule.native_supported {
        return rule;
    }

    if !command_source_formats_supported_by_caps(command, caps) {
        capability_add_blocker(&mut rule, CapabilityBlocker::SourceFormatUnsupported);
    }
    if !caps.supports_surface_format(target.format) {
        capability_add_blocker(&mut rule, CapabilityBlocker::TargetFormatUnsupported);
    }
    if !caps.supports_blend(command_blend(command)) {
        capability_add_blocker(&mut rule, CapabilityBlocker::BlendModeUnsupported);
    }
    if state.layer_depth > 0 && !caps.layer {
        capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
    }
    if !matches!(command, Command::Clear { .. }) {
        if state.state.clip != target.bounds() && !caps.clip {
            capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
        }
        if command_is_2d_draw(command) {
            if state.state.transform != Transform2d::identity()
                && !command_transform_supported_by_caps(command, caps)
            {
                capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
            }
            if state.state.opacity != 255 && !command_opacity_supported_by_caps(command, caps) {
                capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
            }
        }
    }
    if command_is_2d_draw(command) || matches!(command, Command::Clear { .. }) {
        capability_add_2d_blockers(&mut rule, command, caps);
    } else if command_is_3d_draw(command) {
        capability_add_3d_blockers(&mut rule, command, caps);
    }
    if rule.blocker_mask == 0 {
        capability_add_blocker(&mut rule, CapabilityBlocker::OpUnsupported);
    }
    rule
}

pub(super) fn pass_for_op(plan: &FramePlan, op_index: u32) -> Option<(usize, &RenderPass)> {
    plan.passes
        .iter()
        .enumerate()
        .find(|(_, pass)| op_index >= pass.first_op && op_index - pass.first_op < pass.op_count)
}

pub(super) fn capability_rule_outcome(
    plan: &FramePlan,
    pass: Option<&RenderPass>,
    rule: &CapabilityRule,
) -> PlanOutcome {
    if let Some(pass) = pass {
        return pass.outcome;
    }
    if rule.native_supported && plan.backend_kind != PlannedBackend::Soft {
        PlanOutcome::NativeHardware
    } else if rule.native_supported {
        PlanOutcome::SoftwareOp
    } else if rule.soft_supported {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::Unsupported
    }
}

pub(super) fn capability_add_summary(report: &mut CapabilityRuleReport, rule: &CapabilityRule) {
    if rule.native_supported {
        report.native_supported_count += 1;
    }
    if rule.soft_supported {
        report.soft_supported_count += 1;
    }
    if rule.state_command {
        report.state_command_count += 1;
    }
    match rule.planned_outcome {
        PlanOutcome::NativeHardware
        | PlanOutcome::DecomposedHardware
        | PlanOutcome::ConvertThenHardware => report.planned_native_count += 1,
        PlanOutcome::SoftwareOp | PlanOutcome::SoftwareFallback => {
            report.planned_software_count += 1
        }
        PlanOutcome::Unsupported => report.planned_unsupported_count += 1,
    }
    if rule.blocker_mask == 0 {
        report.no_blocker_count += 1;
        return;
    }
    for blocker in [
        CapabilityBlocker::ProfileDisabled,
        CapabilityBlocker::OpUnsupported,
        CapabilityBlocker::SourceFormatUnsupported,
        CapabilityBlocker::TargetFormatUnsupported,
        CapabilityBlocker::BlendModeUnsupported,
        CapabilityBlocker::StateNotEncodable,
        CapabilityBlocker::ResourceNotEncodable,
        CapabilityBlocker::ThreeDStateUnsupported,
        CapabilityBlocker::MaterialUnsupported,
        CapabilityBlocker::VertexLayoutUnsupported,
        CapabilityBlocker::ValidationFailed,
        CapabilityBlocker::TextureFeedbackUnsupported,
        CapabilityBlocker::CommandListUnavailable,
    ] {
        if rule.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            CapabilityBlocker::ProfileDisabled => report.profile_disabled_count += 1,
            CapabilityBlocker::OpUnsupported => report.op_unsupported_count += 1,
            CapabilityBlocker::SourceFormatUnsupported => {
                report.source_format_unsupported_count += 1
            }
            CapabilityBlocker::TargetFormatUnsupported => {
                report.target_format_unsupported_count += 1
            }
            CapabilityBlocker::BlendModeUnsupported => report.blend_mode_unsupported_count += 1,
            CapabilityBlocker::StateNotEncodable => report.state_not_encodable_count += 1,
            CapabilityBlocker::ResourceNotEncodable => report.resource_not_encodable_count += 1,
            CapabilityBlocker::ThreeDStateUnsupported => {
                report.three_d_state_unsupported_count += 1
            }
            CapabilityBlocker::MaterialUnsupported => report.material_unsupported_count += 1,
            CapabilityBlocker::VertexLayoutUnsupported => {
                report.vertex_layout_unsupported_count += 1
            }
            CapabilityBlocker::ValidationFailed => report.validation_failed_count += 1,
            CapabilityBlocker::TextureFeedbackUnsupported => {
                report.texture_feedback_unsupported_count += 1
            }
            CapabilityBlocker::CommandListUnavailable => report.command_list_unavailable_count += 1,
            CapabilityBlocker::None => {}
        }
    }
}

pub(super) fn build_capability_rules_prepared(
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    capacity: usize,
) -> FgfxResult<CapabilityRuleReport> {
    let mut report = CapabilityRuleReport::new(capacity);
    report.source_pass_overflow = plan.stats.pass_overflow;
    let soft_caps = Caps::soft_reference();
    let mut state = PlannerState::new(target);
    let mut state_stack = Vec::new();

    for (op_index, command) in list.commands.iter().enumerate() {
        let mut rule = capability_rule_for_command(command, &plan.caps, &soft_caps, &state, target);
        rule.graph_pass_index = graph_pass_index;
        rule.op_index = op_index as u32;
        rule.command_kind = command_kind_id(command);
        if let Some((pass_index, pass)) = pass_for_op(plan, op_index as u32) {
            rule.pass_index = pass_index as u32;
            rule.planned_outcome = capability_rule_outcome(plan, Some(pass), &rule);
        } else {
            rule.pass_index = u32::MAX;
            rule.planned_outcome = capability_rule_outcome(plan, None, &rule);
        }

        if report.rules.len() == report.capacity {
            report.rule_overflow = true;
            return Ok(report);
        }
        capability_add_summary(&mut report, &rule);
        report.rules.push(rule);

        if command_is_state(command) {
            state.apply(command, target, &mut state_stack)?;
        }
    }
    Ok(report)
}
