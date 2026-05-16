use super::*;

pub(super) const ABSTRACT_COMMAND_LIST_BLOCKERS: [AbstractCommandListBlocker; 13] = [
    AbstractCommandListBlocker::RoleExcluded,
    AbstractCommandListBlocker::DryRunNotEncoded,
    AbstractCommandListBlocker::MissingUploadHandle,
    AbstractCommandListBlocker::BarrierRequired,
    AbstractCommandListBlocker::ReadbackRisk,
    AbstractCommandListBlocker::FallbackBridgeRequired,
    AbstractCommandListBlocker::CapabilityBlocker,
    AbstractCommandListBlocker::ResourceContractBlocker,
    AbstractCommandListBlocker::CommandListUnavailable,
    AbstractCommandListBlocker::CommandCapacity,
    AbstractCommandListBlocker::SourceOverflow,
    AbstractCommandListBlocker::ListCapacityOverflow,
    AbstractCommandListBlocker::PacketCapacityOverflow,
];

pub(super) fn abstract_list_add_blocker(
    list: &mut AbstractCommandList,
    blocker: AbstractCommandListBlocker,
) {
    if blocker == AbstractCommandListBlocker::None {
        return;
    }
    if list.primary_blocker == AbstractCommandListBlocker::None {
        list.primary_blocker = blocker;
    }
    list.blocker_mask |= blocker.bit();
}

pub(super) fn abstract_packet_kind_from_requirement(
    kind: ResourceRequirementKind,
) -> AbstractCommandPacketKind {
    match kind {
        ResourceRequirementKind::GpuWriteTarget => AbstractCommandPacketKind::BindTarget,
        ResourceRequirementKind::GpuReadResource | ResourceRequirementKind::UploadHandle => {
            AbstractCommandPacketKind::BindResource
        }
        ResourceRequirementKind::Barrier => AbstractCommandPacketKind::Barrier,
        ResourceRequirementKind::FallbackSurface => AbstractCommandPacketKind::FallbackSurface,
        ResourceRequirementKind::SyntheticComposite => AbstractCommandPacketKind::FallbackComposite,
        ResourceRequirementKind::ReadbackRisk => AbstractCommandPacketKind::ReadbackBlocker,
    }
}

pub(super) fn abstract_list_add_packet_summary(
    manifest: &mut AbstractCommandListManifest,
    list: &mut AbstractCommandList,
    kind: AbstractCommandPacketKind,
) {
    match kind {
        AbstractCommandPacketKind::BindTarget => {
            list.bind_target_count += 1;
            manifest.bind_target_count += 1;
        }
        AbstractCommandPacketKind::BindResource => {
            list.bind_resource_count += 1;
            manifest.bind_resource_count += 1;
        }
        AbstractCommandPacketKind::Barrier => {
            list.barrier_count += 1;
            manifest.barrier_count += 1;
        }
        AbstractCommandPacketKind::Command => {
            list.command_count += 1;
            manifest.command_count += 1;
        }
        AbstractCommandPacketKind::FallbackSurface => {
            list.fallback_surface_count += 1;
            manifest.fallback_surface_count += 1;
        }
        AbstractCommandPacketKind::FallbackComposite => {
            list.fallback_composite_count += 1;
            manifest.fallback_composite_count += 1;
        }
        AbstractCommandPacketKind::ReadbackBlocker => {
            list.readback_blocker_count += 1;
            manifest.readback_blocker_count += 1;
        }
    }
    list.packet_count += 1;
    list.estimated_packet_count += 1;
    list.estimated_packet_bytes += 16;
    manifest.estimated_packet_count += 1;
    manifest.estimated_packet_bytes += 16;
}

#[allow(clippy::too_many_arguments)]
pub(super) fn abstract_list_add_packet(
    manifest: &mut AbstractCommandListManifest,
    list: &mut AbstractCommandList,
    kind: AbstractCommandPacketKind,
    island_index: u32,
    chain_index: u32,
    graph_pass_index: u32,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    source_requirement_index: u32,
    resource_id: u64,
    generation: u64,
    anonymous: bool,
    desired_access: SurfaceState,
    completed_access: SurfaceState,
) -> bool {
    if manifest.packets.len() >= manifest.packet_capacity {
        manifest.packet_overflow = true;
        abstract_list_add_blocker(list, AbstractCommandListBlocker::PacketCapacityOverflow);
        return false;
    }

    let packet = AbstractCommandPacket {
        list_index: manifest.lists.len() as u32,
        island_index,
        chain_index,
        graph_pass_index,
        pass_index,
        op_index,
        command_kind,
        source_requirement_index,
        kind,
        resource_id,
        generation,
        anonymous,
        desired_access,
        completed_access,
    };
    manifest.packets.push(packet);
    abstract_list_add_packet_summary(manifest, list, kind);
    true
}
