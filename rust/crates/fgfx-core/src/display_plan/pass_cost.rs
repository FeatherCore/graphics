use super::*;

pub(super) fn rect_area(rect: Rect) -> u64 {
    let rect = rect.normalize();
    if rect.is_empty() {
        0
    } else {
        rect.w as u64 * rect.h as u64
    }
}

pub(super) fn estimate_pass_cost(
    outcome: PlanOutcome,
    op_count: u32,
    bounds: Rect,
    target: &Surface,
    barrier_count: u32,
    fallback: FallbackKind,
) -> CostEstimate {
    let area = rect_area(bounds);
    let bytes = area * target.format.bytes_per_pixel() as u64;
    let mut cost = CostEstimate {
        bus_bytes_read: bytes,
        bus_bytes_written: bytes,
        barrier_count,
        temporary_bytes: if fallback == FallbackKind::IndependentPrerender {
            bytes as u32
        } else {
            0
        },
        command_bytes: op_count * 32,
        ..CostEstimate::default()
    };

    match outcome {
        PlanOutcome::NativeHardware => {
            cost.cpu_cycles = op_count as u64 * 24;
            cost.gpu_cycles = op_count as u64 * 96 + area * 4;
            cost.submit_count = u32::from(op_count > 0);
        }
        PlanOutcome::Unsupported => {
            cost.quality_loss = 1;
        }
        _ => {
            cost.cpu_cycles = op_count as u64 * 96 + area * 10 + barrier_count as u64 * 64;
        }
    }

    cost
}

pub(super) fn cost_add(dst: &mut CostEstimate, src: &CostEstimate) {
    dst.cpu_cycles += src.cpu_cycles;
    dst.gpu_cycles += src.gpu_cycles;
    dst.bus_bytes_read += src.bus_bytes_read;
    dst.bus_bytes_written += src.bus_bytes_written;
    dst.submit_count += src.submit_count;
    dst.barrier_count += src.barrier_count;
    dst.temporary_bytes += src.temporary_bytes;
    dst.command_bytes += src.command_bytes;
    dst.cache_flush_bytes += src.cache_flush_bytes;
    dst.cache_invalidate_bytes += src.cache_invalidate_bytes;
    dst.quality_loss += src.quality_loss;
}
