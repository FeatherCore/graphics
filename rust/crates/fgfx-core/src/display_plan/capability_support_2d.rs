use super::*;

// Backend-neutral 2D command capability support predicates.

pub(super) fn line_stroke_style_supported_by_caps(style: StrokeStyle, caps: &Caps) -> bool {
    if caps.stroke_style && (!style.has_dash() || caps.dash_stroke) {
        return true;
    }

    if !style.has_dash() {
        return caps.line_stroke_style
            && matches!(
                style.cap,
                StrokeCap::Butt | StrokeCap::Square | StrokeCap::Round
            );
    }

    caps.line_dash_stroke && style.thickness > 0 && style.cap == StrokeCap::Butt
}

pub(super) fn rect_stroke_style_supported_by_caps(style: StrokeStyle, caps: &Caps) -> bool {
    if caps.stroke_style && (!style.has_dash() || caps.dash_stroke) {
        return true;
    }

    if !style.has_dash() {
        return caps.rect_stroke_style
            && style.thickness > 0
            && style.join == StrokeJoin::Bevel
            && matches!(style.cap, StrokeCap::Butt | StrokeCap::Square);
    }

    caps.rect_dash_stroke
        && style.thickness > 0
        && style.join == StrokeJoin::Bevel
        && style.cap == StrokeCap::Butt
}

pub(super) fn rounded_rect_radii_stroke_supported_by_caps(style: StrokeStyle, caps: &Caps) -> bool {
    if caps.stroke_style && (!style.has_dash() || caps.dash_stroke) {
        return true;
    }

    if style.thickness <= 0 || style.cap != StrokeCap::Butt || style.join != StrokeJoin::Bevel {
        return false;
    }

    if style.has_dash() {
        return caps.rounded_rect_radii_dash_stroke;
    }

    caps.rounded_rect_radii_stroke
}

pub(super) fn ellipse_stroke_style_supported_by_caps(style: StrokeStyle, caps: &Caps) -> bool {
    if caps.stroke_style && (!style.has_dash() || caps.dash_stroke) {
        return true;
    }

    if style.thickness <= 0 || style.cap != StrokeCap::Butt || style.join != StrokeJoin::Bevel {
        return false;
    }

    if style.has_dash() {
        return caps.ellipse_dash_stroke;
    }

    caps.ellipse_stroke_style
}

pub(super) fn command_2d_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::Clear { .. } => caps.profile_2d && caps.clear,
        Command::FillRect { .. } => caps.profile_2d && caps.fill_rect,
        Command::StrokeRect { .. } => caps.profile_2d && caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            caps.profile_2d && caps.stroke_rect && rect_stroke_style_supported_by_caps(*style, caps)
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
                && rounded_rect_radii_stroke_supported_by_caps(*style, caps)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => {
            caps.profile_2d && caps.ellipse
        }
        Command::StrokeEllipseStyled { style, .. } => {
            caps.profile_2d && caps.ellipse && ellipse_stroke_style_supported_by_caps(*style, caps)
        }
        Command::Line { .. } => caps.profile_2d && caps.line,
        Command::LineStyled { style, .. } => {
            caps.profile_2d && caps.line && line_stroke_style_supported_by_caps(*style, caps)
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
