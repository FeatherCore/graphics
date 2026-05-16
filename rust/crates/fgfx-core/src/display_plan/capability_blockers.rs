use super::*;

// Shared capability blocker attribution helpers.

pub(super) fn capability_add_blocker(rule: &mut CapabilityRule, blocker: CapabilityBlocker) {
    if blocker == CapabilityBlocker::None {
        return;
    }
    if rule.primary_blocker == CapabilityBlocker::None {
        rule.primary_blocker = blocker;
    }
    rule.blocker_mask |= blocker.bit();
}

pub(super) fn state_command_encodable_for_rules(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::PushState | Command::PopState | Command::ResetTransform => true,
        Command::ClipRect { .. } => caps.clip,
        Command::SetTransform { transform } | Command::ConcatTransform { transform } => {
            *transform == Transform2d::identity() || caps.transform_2d
        }
        Command::SetOpacity { opacity } => *opacity == 255 || caps.opacity,
        Command::BeginLayer { .. } | Command::EndLayer => caps.layer,
        _ => false,
    }
}
