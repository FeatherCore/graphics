use super::*;

pub(super) const FNV64_OFFSET: u64 = 14_695_981_039_346_656_037;
pub(super) const FNV64_PRIME: u64 = 1_099_511_628_211;

pub(super) fn hash_byte(hash: u64, value: u8) -> u64 {
    (hash ^ value as u64).wrapping_mul(FNV64_PRIME)
}

pub(super) fn hash_u32(mut hash: u64, value: u32) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

pub(super) fn hash_u64(mut hash: u64, value: u64) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

pub(super) fn hash_i32(hash: u64, value: i32) -> u64 {
    hash_u32(hash, value as u32)
}

pub(super) fn hash_bool(hash: u64, value: bool) -> u64 {
    hash_byte(hash, u8::from(value))
}

pub(super) fn hash_rect(mut hash: u64, rect: Rect) -> u64 {
    hash = hash_i32(hash, rect.x);
    hash = hash_i32(hash, rect.y);
    hash = hash_i32(hash, rect.w);
    hash_i32(hash, rect.h)
}

pub(super) fn hash_color(mut hash: u64, color: Color) -> u64 {
    hash = hash_byte(hash, color.r);
    hash = hash_byte(hash, color.g);
    hash = hash_byte(hash, color.b);
    hash_byte(hash, color.a)
}

pub(super) fn hash_points(mut hash: u64, points: &[Point]) -> u64 {
    hash = hash_u32(hash, points.len() as u32);
    for point in points {
        hash = hash_i32(hash, point.x);
        hash = hash_i32(hash, point.y);
    }
    hash
}

pub(super) fn command_cache_hint(command: Option<&Command>) -> FallbackCacheHint {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => FallbackCacheHint::StaticCommand,
        Some(Command::MaskBlend { .. }) | Some(Command::BlitAffine { .. }) => {
            FallbackCacheHint::ExternalResourceDependent
        }
        _ => FallbackCacheHint::None,
    }
}

pub(super) fn command_cache_key(command: Option<&Command>, bounds: Rect) -> u64 {
    let Some(command) = command else {
        return 0;
    };

    let mut hash = FNV64_OFFSET;
    hash = hash_u32(hash, command_kind_id(command));
    hash = hash_rect(hash, bounds);
    hash = hash_u32(hash, command_blend(command) as u32);

    match command {
        Command::GradientRect {
            rect,
            c0,
            c1,
            vertical,
            ..
        } => {
            hash = hash_rect(hash, *rect);
            hash = hash_color(hash, *c0);
            hash = hash_color(hash, *c1);
            hash = hash_bool(hash, *vertical);
        }
        Command::MaskBlend {
            mask,
            mask_rect,
            dst_rect,
            color,
            ..
        } => {
            if mask.has_resource_identity() {
                hash = hash_u64(hash, mask.resource_id);
                hash = hash_u64(hash, mask.generation);
            } else {
                hash = hash_u64(hash, mask.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, mask.width);
            hash = hash_u32(hash, mask.height);
            hash = hash_u32(hash, mask.stride);
            hash = hash_u32(hash, mask.format as u32);
            hash = hash_rect(hash, *mask_rect);
            hash = hash_rect(hash, *dst_rect);
            hash = hash_color(hash, *color);
        }
        Command::BlitAffine {
            src,
            src_rect,
            dst_bounds,
            dst_to_src,
            filter,
            alpha_mode,
            ..
        } => {
            if src.has_resource_identity() {
                hash = hash_u64(hash, src.resource_id);
                hash = hash_u64(hash, src.generation);
            } else {
                hash = hash_u64(hash, src.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, src.width);
            hash = hash_u32(hash, src.height);
            hash = hash_u32(hash, src.stride);
            hash = hash_u32(hash, src.format as u32);
            hash = hash_rect(hash, *src_rect);
            hash = hash_rect(hash, *dst_bounds);
            hash = hash_i32(hash, dst_to_src.m00);
            hash = hash_i32(hash, dst_to_src.m01);
            hash = hash_i32(hash, dst_to_src.m02);
            hash = hash_i32(hash, dst_to_src.m10);
            hash = hash_i32(hash, dst_to_src.m11);
            hash = hash_i32(hash, dst_to_src.m12);
            hash = hash_u32(hash, *filter as u32);
            hash = hash_u32(hash, *alpha_mode as u32);
        }
        Command::FillPath { points, color, .. } => {
            hash = hash_points(hash, points);
            hash = hash_color(hash, *color);
        }
        Command::StrokePath {
            points,
            closed,
            color,
            ..
        } => {
            hash = hash_points(hash, points);
            hash = hash_bool(hash, *closed);
            hash = hash_color(hash, *color);
        }
        _ => {}
    }

    if hash == 0 {
        1
    } else {
        hash
    }
}

pub(super) fn command_cache_key_stable(command: Option<&Command>) -> bool {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => true,
        Some(Command::MaskBlend { mask, .. }) => mask.has_resource_identity(),
        Some(Command::BlitAffine { src, .. }) => src.has_resource_identity(),
        _ => false,
    }
}

pub(super) fn command_dependent_resource_id(command: Option<&Command>) -> u64 {
    match command {
        Some(Command::MaskBlend { mask, .. }) if mask.has_resource_identity() => mask.resource_id,
        Some(Command::BlitAffine { src, .. }) if src.has_resource_identity() => src.resource_id,
        _ => 0,
    }
}
