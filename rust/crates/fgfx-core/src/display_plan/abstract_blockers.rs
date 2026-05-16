use super::*;

pub(super) fn abstract_list_add_contract_blockers(list: &mut AbstractCommandList, mask: u32) {
    if mask == 0 {
        return;
    }

    abstract_list_add_blocker(list, AbstractCommandListBlocker::ResourceContractBlocker);
    if mask & CommandIslandContractBlocker::MissingUploadHandle.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::MissingUploadHandle);
    }
    if mask & CommandIslandContractBlocker::BarrierRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::BarrierRequired);
    }
    if mask & CommandIslandContractBlocker::ReadbackRisk.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ReadbackRisk);
    }
    if mask
        & (CommandIslandContractBlocker::MissingFallbackBridge.bit()
            | CommandIslandContractBlocker::FallbackBridgeOverflow.bit())
        != 0
    {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::FallbackBridgeRequired);
    }
    if mask
        & (CommandIslandContractBlocker::RequirementOverflow.bit()
            | CommandIslandContractBlocker::IslandOverflow.bit()
            | CommandIslandContractBlocker::ChainOverflow.bit()
            | CommandIslandContractBlocker::SourcePlanOverflow.bit()
            | CommandIslandContractBlocker::ContractCapacityOverflow.bit()
            | CommandIslandContractBlocker::RequirementCapacityOverflow.bit())
        != 0
    {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
    }
}

pub(super) fn abstract_list_add_dry_run_blockers(
    list: &mut AbstractCommandList,
    dry_run: Option<&DryRunEncodeItem>,
) {
    let Some(item) = dry_run else {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
        abstract_list_add_blocker(list, AbstractCommandListBlocker::DryRunNotEncoded);
        return;
    };

    if item.status != DryRunEncodeStatus::Encoded {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::DryRunNotEncoded);
    }
    if item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::RoleExcluded);
    }
    if item.blocker_mask & DryRunEncodeBlocker::MissingUploadHandle.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::MissingUploadHandle);
    }
    if item.blocker_mask & DryRunEncodeBlocker::BarrierRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::BarrierRequired);
    }
    if item.blocker_mask & DryRunEncodeBlocker::ReadbackRisk.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ReadbackRisk);
    }
    if item.blocker_mask & DryRunEncodeBlocker::FallbackBridgeRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::FallbackBridgeRequired);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CapabilityBlocker.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CapabilityBlocker);
    }
    if item.blocker_mask & DryRunEncodeBlocker::ResourceRequirementBlocker.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ResourceContractBlocker);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CommandListUnavailable.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CommandListUnavailable);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CommandCapacity.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CommandCapacity);
    }
    if item.blocker_mask & DryRunEncodeBlocker::SourceOverflow.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
    }
}
