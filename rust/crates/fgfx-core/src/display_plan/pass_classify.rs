use super::*;

pub(super) fn outcome_for_command(
    command: &Command,
    caps: &Caps,
    backend_kind: PlannedBackend,
    state: &PlannerState,
    target: &Surface,
) -> PlanOutcome {
    let backend_supported = command_supported_by_caps_state(command, caps, state, target);
    let soft_supported =
        command_supported_by_caps_state(command, &Caps::soft_reference(), state, target);

    if backend_supported && backend_kind == PlannedBackend::Native {
        PlanOutcome::NativeHardware
    } else if backend_supported && backend_kind == PlannedBackend::Soft {
        PlanOutcome::SoftwareOp
    } else if !backend_supported && soft_supported {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::Unsupported
    }
}

pub(super) fn pass_kind_from_outcome(outcome: PlanOutcome) -> RenderPassKind {
    match outcome {
        PlanOutcome::NativeHardware => RenderPassKind::Native,
        PlanOutcome::Unsupported => RenderPassKind::Unsupported,
        _ => RenderPassKind::Software,
    }
}

pub(super) fn command_has_bounded_fallback(command: &Command, bounds: Rect) -> bool {
    if bounds.is_empty() {
        return false;
    }

    match command {
        Command::GradientRect { .. }
        | Command::MaskBlend { .. }
        | Command::FillPath { .. }
        | Command::StrokePath { .. } => true,
        Command::BlitAffine { blend, .. } => matches!(blend, Blend::SrcOver | Blend::Add),
        _ => false,
    }
}

pub(super) fn bounded_fallback_uses_non_default_state(
    command: &Command,
    bounds: Rect,
    state: &PlannerState,
    target: &Surface,
) -> bool {
    command_has_bounded_fallback(command, bounds)
        && (state.state.clip != target.bounds()
            || state.state.transform != Transform2d::identity()
            || state.state.opacity != 255)
}

pub(super) fn fallback_from_outcome(
    command: Option<&Command>,
    caps: &Caps,
    outcome: PlanOutcome,
    bounds: Rect,
    state: &PlannerState,
    target: &Surface,
) -> FallbackKind {
    if outcome != PlanOutcome::SoftwareFallback {
        return FallbackKind::None;
    }

    let Some(command) = command else {
        return FallbackKind::OrderedDirectSoftware;
    };

    if bounded_fallback_uses_non_default_state(command, bounds, state, target) {
        return FallbackKind::OrderedDirectSoftware;
    }

    if !caps.supports_surface_format(target.format)
        || !caps.supports_texture_format(target.format)
        || !caps.supports_blend(command_blend(command))
    {
        return FallbackKind::OrderedDirectSoftware;
    }

    if caps.profile_2d
        && caps.blit
        && caps.filter_nearest
        && command_has_bounded_fallback(command, bounds)
    {
        FallbackKind::IndependentPrerender
    } else {
        FallbackKind::OrderedDirectSoftware
    }
}

pub(super) fn access_for_pass_kind(kind: RenderPassKind) -> SurfaceState {
    match kind {
        RenderPassKind::Native => SurfaceState::GPU_WRITE,
        RenderPassKind::Software => SurfaceState::CPU_WRITE,
        RenderPassKind::Unsupported => SurfaceState::empty(),
    }
}
