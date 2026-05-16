use super::*;

pub(super) fn abstract_list_add_manifest_summary(
    manifest: &mut AbstractCommandListManifest,
    list: &AbstractCommandList,
) {
    match list.status {
        AbstractCommandListStatus::Ready => manifest.ready_count += 1,
        AbstractCommandListStatus::Blocked => manifest.blocked_count += 1,
        AbstractCommandListStatus::Skipped => manifest.skipped_count += 1,
    }
    if list.ready_for_future_submit {
        manifest.ready_for_future_submit_count += 1;
    }

    for blocker in ABSTRACT_COMMAND_LIST_BLOCKERS {
        if list.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            AbstractCommandListBlocker::None => {}
            AbstractCommandListBlocker::RoleExcluded => manifest.role_excluded_count += 1,
            AbstractCommandListBlocker::DryRunNotEncoded => manifest.dry_run_not_encoded_count += 1,
            AbstractCommandListBlocker::MissingUploadHandle => {
                manifest.missing_upload_handle_count += 1
            }
            AbstractCommandListBlocker::BarrierRequired => manifest.barrier_required_count += 1,
            AbstractCommandListBlocker::ReadbackRisk => manifest.readback_risk_count += 1,
            AbstractCommandListBlocker::FallbackBridgeRequired => {
                manifest.fallback_bridge_required_count += 1
            }
            AbstractCommandListBlocker::CapabilityBlocker => manifest.capability_blocker_count += 1,
            AbstractCommandListBlocker::ResourceContractBlocker => {
                manifest.resource_contract_blocker_count += 1
            }
            AbstractCommandListBlocker::CommandListUnavailable => {
                manifest.command_list_unavailable_count += 1
            }
            AbstractCommandListBlocker::CommandCapacity => manifest.command_capacity_count += 1,
            AbstractCommandListBlocker::SourceOverflow => manifest.source_overflow_count += 1,
            AbstractCommandListBlocker::ListCapacityOverflow => {
                manifest.list_capacity_overflow_count += 1
            }
            AbstractCommandListBlocker::PacketCapacityOverflow => {
                manifest.packet_capacity_overflow_count += 1
            }
        }
    }
}

pub(super) fn build_abstract_command_lists_prepared(
    display_list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    contracts: &CommandIslandResourceContractPlan,
    dry_run: &DryRunEncodeReport,
    list_capacity: usize,
    packet_capacity: usize,
) -> FgfxResult<AbstractCommandListManifest> {
    let mut manifest = AbstractCommandListManifest::new(list_capacity, packet_capacity);
    manifest.contract_overflow = contracts.contract_overflow
        || contracts.requirement_overflow
        || contracts.source_requirement_overflow
        || contracts.island_overflow
        || contracts.fallback_bridge_overflow;
    manifest.dry_run_overflow = dry_run.item_overflow
        || dry_run.readiness_overflow
        || dry_run.requirement_overflow
        || dry_run.capability_rule_overflow
        || dry_run.cost_policy_overflow;
    manifest.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || contracts.chain_overflow
        || dry_run.chain_overflow;
    manifest.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || contracts.source_plan_overflow
        || dry_run.source_plan_overflow;

    for contract in &contracts.contracts {
        if contract.island_index as usize >= islands.islands.len() {
            return Err(FgfxError::invalid(
                "prepared abstract command list contract island index is invalid",
            ));
        }
        if contract.first_requirement as usize + contract.requirement_count as usize
            > contracts.requirements.len()
        {
            return Err(FgfxError::invalid(
                "prepared abstract command list requirement range is invalid",
            ));
        }
        if contract.first_chain as usize + contract.chain_count as usize > chains.chains.len() {
            return Err(FgfxError::invalid(
                "prepared abstract command list chain range is invalid",
            ));
        }
    }

    for contract in &contracts.contracts {
        if manifest.lists.len() >= manifest.list_capacity {
            manifest.list_overflow = true;
            if let Some(last) = manifest.lists.last_mut() {
                abstract_list_add_blocker(last, AbstractCommandListBlocker::ListCapacityOverflow);
            }
            return Ok(manifest);
        }

        let mut list = AbstractCommandList {
            island_index: contract.island_index,
            graph_pass_index: contract.graph_pass_index,
            first_chain: contract.first_chain,
            chain_count: contract.chain_count,
            first_pass: contract.first_pass,
            pass_count: contract.pass_count,
            first_op: contract.first_op,
            op_count: contract.op_count,
            first_packet: manifest.packets.len() as u32,
            packet_count: 0,
            status: AbstractCommandListStatus::Skipped,
            primary_blocker: AbstractCommandListBlocker::None,
            blocker_mask: 0,
            ready_for_future_submit: false,
            bind_target_count: 0,
            bind_resource_count: 0,
            barrier_count: 0,
            command_count: 0,
            fallback_surface_count: 0,
            fallback_composite_count: 0,
            readback_blocker_count: 0,
            estimated_packet_count: 0,
            estimated_packet_bytes: 0,
        };

        abstract_list_add_contract_blockers(&mut list, contract.blocker_mask);
        if manifest.contract_overflow
            || manifest.chain_overflow
            || manifest.source_plan_overflow
            || manifest.dry_run_overflow
        {
            abstract_list_add_blocker(&mut list, AbstractCommandListBlocker::SourceOverflow);
        }

        for offset in 0..contract.requirement_count as usize {
            let requirement = &contracts.requirements[contract.first_requirement as usize + offset];
            if requirement.island_index != contract.island_index {
                return Err(FgfxError::invalid(
                    "prepared abstract command list requirement island index is invalid",
                ));
            }
            let kind = abstract_packet_kind_from_requirement(requirement.kind);
            if !abstract_list_add_packet(
                &mut manifest,
                &mut list,
                kind,
                contract.island_index,
                requirement.chain_index,
                requirement.graph_pass_index,
                requirement.pass_index,
                requirement.op_index,
                requirement.command_kind,
                requirement.source_requirement_index,
                requirement.resource_id,
                requirement.generation,
                requirement.anonymous,
                requirement.desired_access,
                requirement.completed_access,
            ) {
                break;
            }
        }

        let mut role_excluded = false;
        let mut all_native_encoded = true;
        let mut any_native = false;
        for offset in 0..contract.chain_count as usize {
            let chain_index = contract.first_chain as usize + offset;
            let chain = &chains.chains[chain_index];
            if chain.kind != CommandChainKind::NativeHardware {
                continue;
            }

            any_native = true;
            let dry = dry_run.items.get(chain_index);
            if !dry
                .map(|item| {
                    item.chain_index == chain_index as u32
                        && item.status == DryRunEncodeStatus::Encoded
                })
                .unwrap_or(false)
            {
                all_native_encoded = false;
            }
            if dry
                .map(|item| item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0)
                .unwrap_or(false)
            {
                role_excluded = true;
            }
            abstract_list_add_dry_run_blockers(&mut list, dry);

            for op_offset in 0..chain.op_count as usize {
                let op_index = chain.first_op as usize + op_offset;
                let command = display_list.commands.get(op_index).ok_or_else(|| {
                    FgfxError::invalid("prepared abstract command list command range is invalid")
                })?;
                if !abstract_list_add_packet(
                    &mut manifest,
                    &mut list,
                    AbstractCommandPacketKind::Command,
                    contract.island_index,
                    chain_index as u32,
                    chain.graph_pass_index,
                    chain.first_pass,
                    op_index as u32,
                    command_kind_id(command),
                    u32::MAX,
                    0,
                    0,
                    true,
                    SurfaceState::empty(),
                    SurfaceState::empty(),
                ) {
                    break;
                }
            }
        }

        list.ready_for_future_submit = any_native
            && all_native_encoded
            && contract.submit_precondition_satisfied
            && list.blocker_mask == 0;
        list.status = if list.ready_for_future_submit {
            AbstractCommandListStatus::Ready
        } else if role_excluded || !any_native {
            AbstractCommandListStatus::Skipped
        } else {
            AbstractCommandListStatus::Blocked
        };

        abstract_list_add_manifest_summary(&mut manifest, &list);
        manifest.lists.push(list);
    }

    Ok(manifest)
}
