use super::*;

pub(super) const COMMAND_LIST_SPLIT_BLOCKERS: [CommandListSplitBlocker; 5] = [
    CommandListSplitBlocker::SourceBlocked,
    CommandListSplitBlocker::SourceSkipped,
    CommandListSplitBlocker::InvalidPolicy,
    CommandListSplitBlocker::SourceOverflow,
    CommandListSplitBlocker::SegmentCapacityOverflow,
];

pub(super) fn command_list_split_add_blocker(
    segment: &mut CommandListSplitSegment,
    blocker: CommandListSplitBlocker,
) {
    if blocker == CommandListSplitBlocker::None {
        return;
    }
    if segment.primary_blocker == CommandListSplitBlocker::None {
        segment.primary_blocker = blocker;
    }
    segment.blocker_mask |= blocker.bit();
}

pub(super) fn command_list_split_policy_valid(policy: &CommandListCapacityPolicy) -> bool {
    policy.max_packets > 0
        && policy.max_command_packets > 0
        && policy.max_barrier_packets > 0
        && policy.max_bind_packets > 0
        && policy.max_fallback_bridge_packets > 0
        && policy.max_estimated_bytes > 0
}

pub(super) fn command_list_split_packet_counts(
    segment: &mut CommandListSplitSegment,
    kind: AbstractCommandPacketKind,
) {
    match kind {
        AbstractCommandPacketKind::BindTarget => segment.bind_target_count += 1,
        AbstractCommandPacketKind::BindResource => segment.bind_resource_count += 1,
        AbstractCommandPacketKind::Barrier => segment.barrier_count += 1,
        AbstractCommandPacketKind::Command => segment.command_count += 1,
        AbstractCommandPacketKind::FallbackSurface => segment.fallback_surface_count += 1,
        AbstractCommandPacketKind::FallbackComposite => segment.fallback_composite_count += 1,
        AbstractCommandPacketKind::ReadbackBlocker => segment.readback_blocker_count += 1,
    }
    segment.packet_count += 1;
    segment.estimated_packet_count += 1;
    segment.estimated_packet_bytes += 16;
}

pub(super) fn command_list_split_would_exceed(
    segment: &CommandListSplitSegment,
    kind: AbstractCommandPacketKind,
    policy: &CommandListCapacityPolicy,
) -> Option<CommandListSplitReason> {
    let bind_count = segment.bind_target_count
        + segment.bind_resource_count
        + matches!(
            kind,
            AbstractCommandPacketKind::BindTarget | AbstractCommandPacketKind::BindResource
        ) as u32;
    let fallback_bridge_count = segment.fallback_surface_count
        + segment.fallback_composite_count
        + matches!(
            kind,
            AbstractCommandPacketKind::FallbackSurface
                | AbstractCommandPacketKind::FallbackComposite
        ) as u32;
    let command_count = segment.command_count + (kind == AbstractCommandPacketKind::Command) as u32;
    let barrier_count = segment.barrier_count + (kind == AbstractCommandPacketKind::Barrier) as u32;

    if segment.packet_count + 1 > policy.max_packets {
        return Some(CommandListSplitReason::PacketCapacity);
    }
    if command_count > policy.max_command_packets {
        return Some(CommandListSplitReason::CommandCapacity);
    }
    if barrier_count > policy.max_barrier_packets {
        return Some(CommandListSplitReason::BarrierCapacity);
    }
    if bind_count > policy.max_bind_packets {
        return Some(CommandListSplitReason::BindCapacity);
    }
    if fallback_bridge_count > policy.max_fallback_bridge_packets {
        return Some(CommandListSplitReason::FallbackBridgeCapacity);
    }
    if segment.estimated_packet_bytes + 16 > policy.max_estimated_bytes {
        return Some(CommandListSplitReason::ByteCapacity);
    }
    None
}

pub(super) fn command_list_split_new_segment(
    source_list: &AbstractCommandList,
    source_list_index: u32,
    first_packet: u32,
    continuation_index: u32,
    reason: CommandListSplitReason,
) -> CommandListSplitSegment {
    CommandListSplitSegment {
        source_list_index,
        island_index: source_list.island_index,
        graph_pass_index: source_list.graph_pass_index,
        first_chain: source_list.first_chain,
        chain_count: source_list.chain_count,
        first_pass: source_list.first_pass,
        pass_count: source_list.pass_count,
        first_op: source_list.first_op,
        op_count: source_list.op_count,
        first_packet,
        packet_count: 0,
        status: CommandListSplitStatus::Blocked,
        split_reason: reason,
        primary_blocker: CommandListSplitBlocker::None,
        blocker_mask: 0,
        ready_for_future_submit: false,
        continuation_index,
        rebind_target_needed: continuation_index > 0 && source_list.bind_target_count > 0,
        rebind_resources_needed: continuation_index > 0 && source_list.bind_resource_count > 0,
        bind_target_count: 0,
        bind_resource_count: 0,
        barrier_count: 0,
        command_count: 0,
        fallback_surface_count: 0,
        fallback_composite_count: 0,
        readback_blocker_count: 0,
        estimated_packet_count: 0,
        estimated_packet_bytes: 0,
    }
}

pub(super) fn command_list_split_add_summary(
    plan: &mut CommandListSplitPlan,
    segment: &CommandListSplitSegment,
) {
    match segment.status {
        CommandListSplitStatus::Ready => plan.ready_count += 1,
        CommandListSplitStatus::Blocked => plan.blocked_count += 1,
        CommandListSplitStatus::Skipped => plan.skipped_count += 1,
    }
    if segment.ready_for_future_submit {
        plan.ready_for_future_submit_count += 1;
    }
    if segment.continuation_index > 0 {
        plan.continuation_count += 1;
    }
    if segment.rebind_target_needed {
        plan.rebind_target_count += 1;
    }
    if segment.rebind_resources_needed {
        plan.rebind_resources_count += 1;
    }
    plan.bind_target_count += segment.bind_target_count;
    plan.bind_resource_count += segment.bind_resource_count;
    plan.barrier_count += segment.barrier_count;
    plan.command_count += segment.command_count;
    plan.fallback_surface_count += segment.fallback_surface_count;
    plan.fallback_composite_count += segment.fallback_composite_count;
    plan.readback_blocker_count += segment.readback_blocker_count;
    plan.estimated_packet_count += segment.estimated_packet_count;
    plan.estimated_packet_bytes += segment.estimated_packet_bytes;

    match segment.split_reason {
        CommandListSplitReason::PacketCapacity => {
            plan.split_count += 1;
            plan.packet_capacity_split_count += 1;
        }
        CommandListSplitReason::CommandCapacity => {
            plan.split_count += 1;
            plan.command_capacity_split_count += 1;
        }
        CommandListSplitReason::BarrierCapacity => {
            plan.split_count += 1;
            plan.barrier_capacity_split_count += 1;
        }
        CommandListSplitReason::BindCapacity => {
            plan.split_count += 1;
            plan.bind_capacity_split_count += 1;
        }
        CommandListSplitReason::FallbackBridgeCapacity => {
            plan.split_count += 1;
            plan.fallback_bridge_capacity_split_count += 1
        }
        CommandListSplitReason::ByteCapacity => {
            plan.split_count += 1;
            plan.byte_capacity_split_count += 1;
        }
        _ => {}
    }

    for blocker in COMMAND_LIST_SPLIT_BLOCKERS {
        if segment.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            CommandListSplitBlocker::None => {}
            CommandListSplitBlocker::SourceBlocked => plan.source_blocked_count += 1,
            CommandListSplitBlocker::SourceSkipped => plan.source_skipped_count += 1,
            CommandListSplitBlocker::InvalidPolicy => plan.invalid_policy_count += 1,
            CommandListSplitBlocker::SourceOverflow => plan.source_overflow_count += 1,
            CommandListSplitBlocker::SegmentCapacityOverflow => {
                plan.segment_capacity_overflow_count += 1
            }
        }
    }
}

pub(super) fn command_list_split_push(
    plan: &mut CommandListSplitPlan,
    segment: CommandListSplitSegment,
) -> bool {
    if plan.segments.len() >= plan.capacity {
        plan.segment_overflow = true;
        plan.segment_capacity_overflow_count += 1;
        return false;
    }
    command_list_split_add_summary(plan, &segment);
    plan.segments.push(segment);
    true
}

pub(super) fn command_list_split_source_overflow(manifest: &AbstractCommandListManifest) -> bool {
    manifest.list_overflow
        || manifest.packet_overflow
        || manifest.contract_overflow
        || manifest.dry_run_overflow
        || manifest.chain_overflow
        || manifest.source_plan_overflow
}

pub(super) fn command_list_split_blocked_segment(
    source_list: &AbstractCommandList,
    source_list_index: u32,
    reason: CommandListSplitReason,
    blocker: CommandListSplitBlocker,
) -> CommandListSplitSegment {
    let mut segment = command_list_split_new_segment(
        source_list,
        source_list_index,
        source_list.first_packet,
        0,
        reason,
    );
    segment.packet_count = source_list.packet_count;
    segment.estimated_packet_count = source_list.estimated_packet_count;
    segment.estimated_packet_bytes = source_list.estimated_packet_bytes;
    segment.bind_target_count = source_list.bind_target_count;
    segment.bind_resource_count = source_list.bind_resource_count;
    segment.barrier_count = source_list.barrier_count;
    segment.command_count = source_list.command_count;
    segment.fallback_surface_count = source_list.fallback_surface_count;
    segment.fallback_composite_count = source_list.fallback_composite_count;
    segment.readback_blocker_count = source_list.readback_blocker_count;
    segment.ready_for_future_submit = false;
    segment.status = match blocker {
        CommandListSplitBlocker::SourceSkipped => CommandListSplitStatus::Skipped,
        _ => CommandListSplitStatus::Blocked,
    };
    command_list_split_add_blocker(&mut segment, blocker);
    segment
}

pub(super) fn build_command_list_capacity_splits_prepared(
    manifest: &AbstractCommandListManifest,
    policy: &CommandListCapacityPolicy,
    segment_capacity: usize,
) -> FgfxResult<CommandListSplitPlan> {
    let mut plan = CommandListSplitPlan::new(segment_capacity);
    plan.source_list_overflow = manifest.list_overflow;
    plan.source_packet_overflow = manifest.packet_overflow;
    plan.source_contract_overflow = manifest.contract_overflow;
    plan.source_dry_run_overflow = manifest.dry_run_overflow;
    plan.source_chain_overflow = manifest.chain_overflow;
    plan.source_plan_overflow = manifest.source_plan_overflow;

    let valid_policy = command_list_split_policy_valid(policy);
    let source_overflow = command_list_split_source_overflow(manifest);

    for (source_list_index, source_list) in manifest.lists.iter().enumerate() {
        let packet_start = source_list.first_packet as usize;
        let packet_end = packet_start + source_list.packet_count as usize;
        if packet_end > manifest.packets.len() {
            return Err(FgfxError::invalid(
                "prepared command-list split packet range is invalid",
            ));
        }

        if !valid_policy {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::InvalidPolicy,
                CommandListSplitBlocker::InvalidPolicy,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_overflow {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceOverflow,
                CommandListSplitBlocker::SourceOverflow,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_list.status == AbstractCommandListStatus::Blocked {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceBlocked,
                CommandListSplitBlocker::SourceBlocked,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_list.status == AbstractCommandListStatus::Skipped {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceSkipped,
                CommandListSplitBlocker::SourceSkipped,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        let mut continuation_index = 0u32;
        let mut split_reason = CommandListSplitReason::None;
        let mut segment = command_list_split_new_segment(
            source_list,
            source_list_index as u32,
            source_list.first_packet,
            continuation_index,
            split_reason,
        );

        for packet_index in packet_start..packet_end {
            let packet = &manifest.packets[packet_index];
            if packet.list_index != source_list_index as u32 {
                return Err(FgfxError::invalid(
                    "prepared command-list split packet list index is invalid",
                ));
            }

            if segment.packet_count > 0 {
                if let Some(reason) = command_list_split_would_exceed(&segment, packet.kind, policy)
                {
                    segment.status = CommandListSplitStatus::Ready;
                    segment.ready_for_future_submit = source_list.ready_for_future_submit;
                    if !command_list_split_push(&mut plan, segment) {
                        return Ok(plan);
                    }
                    continuation_index += 1;
                    split_reason = reason;
                    segment = command_list_split_new_segment(
                        source_list,
                        source_list_index as u32,
                        packet_index as u32,
                        continuation_index,
                        split_reason,
                    );
                }
            }

            command_list_split_packet_counts(&mut segment, packet.kind);
        }

        segment.status = CommandListSplitStatus::Ready;
        segment.ready_for_future_submit = source_list.ready_for_future_submit;
        if !command_list_split_push(&mut plan, segment) {
            return Ok(plan);
        }
    }

    Ok(plan)
}
