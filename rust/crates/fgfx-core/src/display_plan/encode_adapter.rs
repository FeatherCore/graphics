use super::*;

pub(super) const ENCODE_ADAPTER_BLOCKERS: [EncodeAdapterBlocker; 8] = [
    EncodeAdapterBlocker::SourceBlocked,
    EncodeAdapterBlocker::SourceSkipped,
    EncodeAdapterBlocker::MissingCallback,
    EncodeAdapterBlocker::AdapterRejected,
    EncodeAdapterBlocker::UnsupportedPacket,
    EncodeAdapterBlocker::CommandListUnavailable,
    EncodeAdapterBlocker::SourceOverflow,
    EncodeAdapterBlocker::ReportCapacityOverflow,
];

pub(super) fn encode_adapter_add_blocker(
    item: &mut EncodeAdapterItem,
    blocker: EncodeAdapterBlocker,
) {
    if blocker == EncodeAdapterBlocker::None {
        return;
    }
    if item.primary_blocker == EncodeAdapterBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

pub(super) fn encode_adapter_item_from_segment(
    segment: &CommandListSplitSegment,
    segment_index: u32,
) -> EncodeAdapterItem {
    EncodeAdapterItem {
        source_list_index: segment.source_list_index,
        segment_index,
        island_index: segment.island_index,
        graph_pass_index: segment.graph_pass_index,
        first_chain: segment.first_chain,
        chain_count: segment.chain_count,
        first_pass: segment.first_pass,
        pass_count: segment.pass_count,
        first_op: segment.first_op,
        op_count: segment.op_count,
        first_packet: segment.first_packet,
        packet_count: segment.packet_count,
        status: EncodeAdapterStatus::Blocked,
        primary_blocker: EncodeAdapterBlocker::None,
        blocker_mask: 0,
        ready_for_future_submit: segment.ready_for_future_submit,
        continuation_index: segment.continuation_index,
        rebind_target_needed: segment.rebind_target_needed,
        rebind_resources_needed: segment.rebind_resources_needed,
        bind_target_count: segment.bind_target_count,
        bind_resource_count: segment.bind_resource_count,
        barrier_count: segment.barrier_count,
        command_count: segment.command_count,
        fallback_surface_count: segment.fallback_surface_count,
        fallback_composite_count: segment.fallback_composite_count,
        readback_blocker_count: segment.readback_blocker_count,
        estimated_packet_count: segment.estimated_packet_count,
        estimated_packet_bytes: segment.estimated_packet_bytes,
    }
}

pub(super) fn encode_adapter_result_blocker(result: AbstractEncodeResult) -> EncodeAdapterBlocker {
    match result {
        AbstractEncodeResult::Continue => EncodeAdapterBlocker::None,
        AbstractEncodeResult::Reject => EncodeAdapterBlocker::AdapterRejected,
        AbstractEncodeResult::Unsupported => EncodeAdapterBlocker::UnsupportedPacket,
    }
}

pub(super) fn encode_adapter_add_summary(
    report: &mut EncodeAdapterReport,
    item: &EncodeAdapterItem,
) {
    match item.status {
        EncodeAdapterStatus::Accepted => report.accepted_count += 1,
        EncodeAdapterStatus::Blocked => report.blocked_count += 1,
        EncodeAdapterStatus::Skipped => report.skipped_count += 1,
    }
    if item.status == EncodeAdapterStatus::Accepted && item.ready_for_future_submit {
        report.ready_for_future_submit_count += 1;
    }
    if item.continuation_index > 0 {
        report.continuation_count += 1;
    }
    if item.rebind_target_needed {
        report.rebind_target_count += 1;
    }
    if item.rebind_resources_needed {
        report.rebind_resources_count += 1;
    }

    report.bind_target_count += item.bind_target_count;
    report.bind_resource_count += item.bind_resource_count;
    report.barrier_count += item.barrier_count;
    report.command_count += item.command_count;
    report.fallback_surface_count += item.fallback_surface_count;
    report.fallback_composite_count += item.fallback_composite_count;
    report.readback_blocker_count += item.readback_blocker_count;
    report.estimated_packet_count += item.estimated_packet_count;
    report.estimated_packet_bytes += item.estimated_packet_bytes;

    for blocker in ENCODE_ADAPTER_BLOCKERS {
        if item.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            EncodeAdapterBlocker::None => {}
            EncodeAdapterBlocker::SourceBlocked => report.source_blocked_count += 1,
            EncodeAdapterBlocker::SourceSkipped => report.source_skipped_count += 1,
            EncodeAdapterBlocker::MissingCallback => report.missing_callback_count += 1,
            EncodeAdapterBlocker::AdapterRejected => report.adapter_rejected_count += 1,
            EncodeAdapterBlocker::UnsupportedPacket => report.unsupported_packet_count += 1,
            EncodeAdapterBlocker::CommandListUnavailable => {
                report.command_list_unavailable_count += 1
            }
            EncodeAdapterBlocker::SourceOverflow => report.source_overflow_count += 1,
            EncodeAdapterBlocker::ReportCapacityOverflow => {
                report.report_capacity_overflow_count += 1
            }
        }
    }
}

pub(super) fn encode_adapter_push(
    report: &mut EncodeAdapterReport,
    item: EncodeAdapterItem,
) -> bool {
    if report.items.len() >= report.capacity {
        report.report_overflow = true;
        report.report_capacity_overflow_count += 1;
        return false;
    }
    encode_adapter_add_summary(report, &item);
    report.items.push(item);
    true
}

pub(super) fn encode_adapter_source_overflow(splits: &CommandListSplitPlan) -> bool {
    splits.segment_overflow
        || splits.source_list_overflow
        || splits.source_packet_overflow
        || splits.source_contract_overflow
        || splits.source_dry_run_overflow
        || splits.source_chain_overflow
        || splits.source_plan_overflow
}

pub(super) fn build_encode_adapter_report_prepared<A: AbstractEncodeAdapter + ?Sized>(
    manifest: &AbstractCommandListManifest,
    splits: &CommandListSplitPlan,
    adapter: &mut A,
    item_capacity: usize,
) -> FgfxResult<EncodeAdapterReport> {
    let mut report = EncodeAdapterReport::new(item_capacity);
    report.source_list_overflow = splits.source_list_overflow;
    report.source_packet_overflow = splits.source_packet_overflow;
    report.source_contract_overflow = splits.source_contract_overflow;
    report.source_dry_run_overflow = splits.source_dry_run_overflow;
    report.source_chain_overflow = splits.source_chain_overflow;
    report.source_plan_overflow = splits.source_plan_overflow;
    report.source_split_overflow = splits.segment_overflow;

    let source_overflow = encode_adapter_source_overflow(splits);
    // The adapter walk is a dry contract check. Only ready split segments invoke
    // callbacks; blocked/skipped segments are recorded without backend side
    // effects.
    //
    // adapter walk 是 dry contract check。只有 ready split segment 会触发回调；
    // blocked/skipped segment 只记录到报告中，不产生后端副作用。
    for (segment_index, segment) in splits.segments.iter().enumerate() {
        if segment.source_list_index as usize >= manifest.lists.len() {
            return Err(FgfxError::invalid(
                "prepared encode-adapter source list index is invalid",
            ));
        }
        let packet_start = segment.first_packet as usize;
        let packet_end = packet_start + segment.packet_count as usize;
        if packet_end > manifest.packets.len() {
            return Err(FgfxError::invalid(
                "prepared encode-adapter packet range is invalid",
            ));
        }

        let mut item = encode_adapter_item_from_segment(segment, segment_index as u32);
        if source_overflow {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceOverflow);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if segment.status == CommandListSplitStatus::Skipped {
            item.status = EncodeAdapterStatus::Skipped;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceSkipped);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if segment.status == CommandListSplitStatus::Blocked {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceBlocked);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if !adapter.command_list_available() {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::CommandListUnavailable);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if !adapter.has_segment_begin() || !adapter.has_packet() || !adapter.has_segment_end() {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::MissingCallback);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }

        let mut blocked = false;
        let begin = adapter.segment_begin(manifest, splits, segment_index as u32, segment);
        let blocker = encode_adapter_result_blocker(begin);
        if blocker != EncodeAdapterBlocker::None {
            blocked = true;
            encode_adapter_add_blocker(&mut item, blocker);
        }

        for packet_index in packet_start..packet_end {
            if blocked {
                break;
            }
            let packet = &manifest.packets[packet_index];
            if packet.list_index != segment.source_list_index {
                return Err(FgfxError::invalid(
                    "prepared encode-adapter packet list index is invalid",
                ));
            }
            let result = adapter.packet(
                manifest,
                splits,
                segment_index as u32,
                segment,
                packet_index as u32,
                packet,
            );
            let blocker = encode_adapter_result_blocker(result);
            if blocker != EncodeAdapterBlocker::None {
                blocked = true;
                encode_adapter_add_blocker(&mut item, blocker);
            }
        }

        if !blocked {
            let end = adapter.segment_end(manifest, splits, segment_index as u32, segment);
            let blocker = encode_adapter_result_blocker(end);
            if blocker != EncodeAdapterBlocker::None {
                blocked = true;
                encode_adapter_add_blocker(&mut item, blocker);
            }
        }

        item.status = if blocked {
            EncodeAdapterStatus::Blocked
        } else {
            EncodeAdapterStatus::Accepted
        };
        if !encode_adapter_push(&mut report, item) {
            return Ok(report);
        }
    }

    Ok(report)
}
