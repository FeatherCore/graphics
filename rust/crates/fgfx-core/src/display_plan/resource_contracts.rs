use super::*;

pub(super) fn island_contract_add_blocker(
    contract: &mut CommandIslandResourceContract,
    blocker: CommandIslandContractBlocker,
) {
    if blocker != CommandIslandContractBlocker::None {
        contract.blocker_mask |= blocker.bit();
    }
}

pub(super) fn island_contract_add_requirement_summary(
    contract: &mut CommandIslandResourceContract,
    requirement: &ResourceRequirement,
) {
    match requirement.kind {
        ResourceRequirementKind::GpuReadResource => contract.gpu_read_resource_count += 1,
        ResourceRequirementKind::GpuWriteTarget => contract.gpu_write_target_count += 1,
        ResourceRequirementKind::UploadHandle => {
            contract.upload_handle_count += 1;
            island_contract_add_blocker(
                contract,
                CommandIslandContractBlocker::MissingUploadHandle,
            );
        }
        ResourceRequirementKind::Barrier => {
            contract.barrier_count += requirement.barrier_count.max(1);
            island_contract_add_blocker(contract, CommandIslandContractBlocker::BarrierRequired);
        }
        ResourceRequirementKind::FallbackSurface => {
            contract.fallback_surface_count += requirement.fallback_surface_count.max(1);
        }
        ResourceRequirementKind::SyntheticComposite => {
            contract.synthetic_composite_count += requirement.synthetic_composite_count.max(1);
        }
        ResourceRequirementKind::ReadbackRisk => {
            contract.readback_risk_count += 1;
            island_contract_add_blocker(contract, CommandIslandContractBlocker::ReadbackRisk);
        }
    }
    if requirement.anonymous {
        contract.anonymous_count += 1;
    }
}

pub(super) fn island_contract_copy_requirement(
    plan: &mut CommandIslandResourceContractPlan,
    contract: &mut CommandIslandResourceContract,
    source: &ResourceRequirement,
    source_index: u32,
) -> bool {
    if plan.requirements.len() >= plan.requirement_capacity {
        plan.requirement_overflow = true;
        island_contract_add_blocker(
            contract,
            CommandIslandContractBlocker::RequirementCapacityOverflow,
        );
        return false;
    }

    plan.requirements.push(CommandIslandResourceRequirement {
        source_requirement_index: source_index,
        island_index: source.island_index,
        chain_index: source.chain_index,
        graph_pass_index: source.graph_pass_index,
        pass_index: source.pass_index,
        op_index: source.op_index,
        command_kind: source.command_kind,
        kind: source.kind,
        resource_id: source.resource_id,
        generation: source.generation,
        anonymous: source.anonymous,
        desired_access: source.desired_access,
        completed_access: source.completed_access,
        barrier_count: source.barrier_count,
        fallback_surface_count: source.fallback_surface_count,
        synthetic_composite_count: source.synthetic_composite_count,
    });
    contract.requirement_count += 1;
    island_contract_add_requirement_summary(contract, source);
    true
}

pub(super) fn island_contract_add_source_blockers(
    plan: &CommandIslandResourceContractPlan,
    contract: &mut CommandIslandResourceContract,
) {
    if plan.source_requirement_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::RequirementOverflow);
    }
    if plan.island_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::IslandOverflow);
    }
    if plan.chain_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::ChainOverflow);
    }
    if plan.source_plan_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::SourcePlanOverflow);
    }
    if plan.fallback_bridge_overflow {
        island_contract_add_blocker(
            contract,
            CommandIslandContractBlocker::FallbackBridgeOverflow,
        );
    }
}

pub(super) fn island_contract_add_plan_summary(
    plan: &mut CommandIslandResourceContractPlan,
    contract: &CommandIslandResourceContract,
) {
    plan.gpu_read_resource_count += contract.gpu_read_resource_count;
    plan.gpu_write_target_count += contract.gpu_write_target_count;
    plan.upload_handle_count += contract.upload_handle_count;
    plan.barrier_count += contract.barrier_count;
    plan.fallback_surface_count += contract.fallback_surface_count;
    plan.synthetic_composite_count += contract.synthetic_composite_count;
    plan.readback_risk_count += contract.readback_risk_count;
    plan.anonymous_count += contract.anonymous_count;
    if contract.bridge_satisfied {
        plan.bridge_satisfied_count += 1;
    }
    if contract.submit_precondition_satisfied {
        plan.submit_precondition_satisfied_count += 1;
    }
}

pub(super) fn build_island_resource_contracts_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    requirements: &ResourceRequirementManifest,
    contract_capacity: usize,
    requirement_capacity: usize,
) -> FgfxResult<CommandIslandResourceContractPlan> {
    let mut plan = CommandIslandResourceContractPlan::new(contract_capacity, requirement_capacity);
    plan.source_requirement_overflow = requirements.requirement_overflow;
    plan.island_overflow = islands.island_overflow;
    plan.chain_overflow =
        chains.chain_overflow || islands.chain_overflow || requirements.chain_overflow;
    plan.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || requirements.source_plan_overflow;
    plan.fallback_bridge_overflow = islands.fallback_surface_overflow
        || islands.synthetic_composite_overflow
        || requirements.fallback_surface_overflow
        || requirements.synthetic_composite_overflow;

    for requirement in &requirements.items {
        if requirement.island_index == u32::MAX {
            plan.unassigned_requirement_count += 1;
        } else if requirement.island_index as usize >= islands.islands.len() {
            return Err(FgfxError::invalid(
                "prepared island resource contract requirement island index is invalid",
            ));
        }
    }

    for (island_index, island) in islands.islands.iter().enumerate() {
        if plan.contracts.len() >= plan.capacity {
            plan.contract_overflow = true;
            if let Some(last) = plan.contracts.last_mut() {
                island_contract_add_blocker(
                    last,
                    CommandIslandContractBlocker::ContractCapacityOverflow,
                );
            }
            return Ok(plan);
        }

        let mut contract = CommandIslandResourceContract {
            island_index: island_index as u32,
            graph_pass_index: island.graph_pass_index,
            first_chain: island.first_chain,
            chain_count: island.chain_count,
            first_pass: island.first_pass,
            pass_count: island.pass_count,
            first_op: island.first_op,
            op_count: island.op_count,
            first_requirement: plan.requirements.len() as u32,
            requirement_count: 0,
            gpu_read_resource_count: 0,
            gpu_write_target_count: 0,
            upload_handle_count: 0,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            readback_risk_count: 0,
            anonymous_count: 0,
            blocker_mask: 0,
            bridge_satisfied: false,
            submit_precondition_satisfied: false,
        };
        island_contract_add_source_blockers(&plan, &mut contract);

        for (source_index, requirement) in requirements.items.iter().enumerate() {
            if requirement.island_index != island_index as u32 {
                continue;
            }
            if !island_contract_copy_requirement(
                &mut plan,
                &mut contract,
                requirement,
                source_index as u32,
            ) {
                break;
            }
        }

        contract.bridge_satisfied = island.bridged_fallback_count == 0
            || (!plan.fallback_bridge_overflow
                && contract.fallback_surface_count >= island.fallback_surface_count
                && contract.synthetic_composite_count >= island.synthetic_composite_count);
        if !contract.bridge_satisfied {
            island_contract_add_blocker(
                &mut contract,
                CommandIslandContractBlocker::MissingFallbackBridge,
            );
        }
        contract.submit_precondition_satisfied = contract.blocker_mask == 0;
        island_contract_add_plan_summary(&mut plan, &contract);
        plan.contracts.push(contract);
    }

    Ok(plan)
}
