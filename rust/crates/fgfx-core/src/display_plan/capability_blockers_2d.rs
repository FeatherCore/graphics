use super::*;

// 2D capability blocker attribution rules.

pub(super) fn capability_add_2d_blockers(
    rule: &mut CapabilityRule,
    command: &Command,
    caps: &Caps,
) {
    if !caps.profile_2d {
        capability_add_blocker(rule, CapabilityBlocker::ProfileDisabled);
    }

    let missing_op = match command {
        Command::Clear { .. } => !caps.clear,
        Command::FillRect { .. } => !caps.fill_rect,
        Command::StrokeRect { .. } => !caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            !caps.stroke_rect || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::FillRoundedRect { .. } | Command::StrokeRoundedRect { .. } => !caps.rounded_rect,
        Command::FillRoundedRectRadii { .. } => !caps.rounded_rect || !caps.corner_radii,
        Command::StrokeRoundedRectRadii { style, .. } => {
            !caps.rounded_rect
                || !caps.corner_radii
                || !caps.stroke_style
                || (style.has_dash() && !caps.dash_stroke)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => !caps.ellipse,
        Command::StrokeEllipseStyled { style, .. } => {
            !caps.ellipse || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::Line { .. } => !caps.line,
        Command::LineStyled { style, .. } => {
            !caps.line || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::Blit {
            src_rect,
            dst_rect,
            filter,
            ..
        } => {
            !caps.blit
                || (!caps.blit_scale && (src_rect.w != dst_rect.w || src_rect.h != dst_rect.h))
                || match filter {
                    Filter::Nearest => !caps.filter_nearest,
                    Filter::Bilinear => !caps.filter_bilinear,
                }
        }
        Command::BlitAffine { filter, .. } => {
            !caps.blit
                || !caps.blit_affine
                || match filter {
                    Filter::Nearest => !caps.filter_nearest,
                    Filter::Bilinear => !caps.filter_bilinear,
                }
        }
        Command::GradientRect { .. } => !caps.gradient,
        Command::MaskBlend { .. } => !caps.mask,
        Command::FillPath { .. } | Command::StrokePath { .. } => !caps.path,
        Command::StrokePathStyled { style, .. } => {
            !caps.path || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        _ => false,
    };
    if missing_op {
        capability_add_blocker(rule, CapabilityBlocker::OpUnsupported);
    }
}
