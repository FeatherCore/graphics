use super::*;

// Backend-neutral 2D command capability support predicates.

pub(super) fn command_2d_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::Clear { .. } => caps.profile_2d && caps.clear,
        Command::FillRect { .. } => caps.profile_2d && caps.fill_rect,
        Command::StrokeRect { .. } => caps.profile_2d && caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            caps.profile_2d
                && caps.stroke_rect
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillRoundedRect { .. } | Command::StrokeRoundedRect { .. } => {
            caps.profile_2d && caps.rounded_rect
        }
        Command::FillRoundedRectRadii { .. } => {
            caps.profile_2d && caps.rounded_rect && caps.corner_radii
        }
        Command::StrokeRoundedRectRadii { style, .. } => {
            caps.profile_2d
                && caps.rounded_rect
                && caps.corner_radii
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => {
            caps.profile_2d && caps.ellipse
        }
        Command::StrokeEllipseStyled { style, .. } => {
            caps.profile_2d
                && caps.ellipse
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Line { .. } => caps.profile_2d && caps.line,
        Command::LineStyled { style, .. } => {
            caps.profile_2d
                && caps.line
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Blit {
            src_rect,
            dst_rect,
            filter,
            ..
        } => {
            caps.profile_2d
                && caps.blit
                && (caps.blit_scale || (src_rect.w == dst_rect.w && src_rect.h == dst_rect.h))
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::BlitAffine { filter, .. } => {
            caps.profile_2d
                && caps.blit
                && caps.blit_affine
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::GradientRect { .. } => caps.profile_2d && caps.gradient,
        Command::MaskBlend { .. } => caps.profile_2d && caps.mask,
        Command::FillPath { .. } | Command::StrokePath { .. } => caps.profile_2d && caps.path,
        Command::StrokePathStyled { style, .. } => {
            caps.profile_2d
                && caps.path
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        _ => false,
    }
}
