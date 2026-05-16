use super::*;

impl CommandChainPlan {
    pub fn build_islands_prepared(&self, plan: &FramePlan) -> FgfxResult<CommandIslandPlan> {
        self.build_islands_prepared_limited(plan, usize::MAX)
    }

    pub fn build_islands_prepared_limited(
        &self,
        plan: &FramePlan,
        island_capacity: usize,
    ) -> FgfxResult<CommandIslandPlan> {
        build_command_islands_prepared(plan, self, island_capacity)
    }

    pub fn build_readiness_prepared(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
    ) -> FgfxResult<CommandChainReadinessPlan> {
        self.build_readiness_prepared_limited(plan, list, islands, usize::MAX)
    }

    pub fn build_readiness_prepared_limited(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness_capacity: usize,
    ) -> FgfxResult<CommandChainReadinessPlan> {
        build_command_chain_readiness_prepared(plan, list, self, islands, readiness_capacity)
    }

    pub fn build_resource_requirements_prepared(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
    ) -> FgfxResult<ResourceRequirementManifest> {
        self.build_resource_requirements_prepared_limited(
            plan,
            list,
            islands,
            readiness,
            usize::MAX,
        )
    }

    pub fn build_resource_requirements_prepared_limited(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirement_capacity: usize,
    ) -> FgfxResult<ResourceRequirementManifest> {
        build_resource_requirements_prepared(
            plan,
            list,
            self,
            islands,
            readiness,
            requirement_capacity,
        )
    }

    pub fn evaluate_cost_policy_prepared(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        policy: &CostPolicy,
    ) -> FgfxResult<CostPolicyReport> {
        self.evaluate_cost_policy_prepared_limited(
            islands,
            readiness,
            requirements,
            policy,
            usize::MAX,
        )
    }

    pub fn evaluate_cost_policy_prepared_limited(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        policy: &CostPolicy,
        decision_capacity: usize,
    ) -> FgfxResult<CostPolicyReport> {
        evaluate_cost_policy_prepared(
            self,
            islands,
            readiness,
            requirements,
            policy,
            decision_capacity,
        )
    }

    pub fn dry_run_encode_prepared(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        capability_rules: &CapabilityRuleReport,
        cost_policy: &CostPolicyReport,
    ) -> FgfxResult<DryRunEncodeReport> {
        self.dry_run_encode_prepared_limited(
            islands,
            readiness,
            requirements,
            capability_rules,
            cost_policy,
            usize::MAX,
        )
    }

    pub fn dry_run_encode_prepared_limited(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        capability_rules: &CapabilityRuleReport,
        cost_policy: &CostPolicyReport,
        item_capacity: usize,
    ) -> FgfxResult<DryRunEncodeReport> {
        dry_run_encode_prepared(
            self,
            islands,
            readiness,
            requirements,
            capability_rules,
            cost_policy,
            item_capacity,
        )
    }

    pub fn build_fallback_placements_prepared(
        &self,
        plan: &FramePlan,
        islands: &CommandIslandPlan,
        requirements: &ResourceRequirementManifest,
        contracts: &CommandIslandResourceContractPlan,
        abstract_lists: &AbstractCommandListManifest,
    ) -> FgfxResult<FallbackPlacementPlan> {
        self.build_fallback_placements_prepared_limited(
            plan,
            islands,
            requirements,
            contracts,
            abstract_lists,
            usize::MAX,
        )
    }

    pub fn build_fallback_placements_prepared_limited(
        &self,
        plan: &FramePlan,
        islands: &CommandIslandPlan,
        requirements: &ResourceRequirementManifest,
        contracts: &CommandIslandResourceContractPlan,
        abstract_lists: &AbstractCommandListManifest,
        placement_capacity: usize,
    ) -> FgfxResult<FallbackPlacementPlan> {
        build_fallback_placements_prepared(
            plan,
            self,
            islands,
            requirements,
            contracts,
            abstract_lists,
            placement_capacity,
        )
    }
}

impl FallbackPlacementPlan {
    pub fn build_workspace_budget_prepared(
        &self,
        policy: &FallbackWorkspaceBudgetPolicy,
    ) -> FgfxResult<FallbackWorkspaceBudgetReport> {
        self.build_workspace_budget_prepared_limited(policy, usize::MAX)
    }

    pub fn build_workspace_budget_prepared_limited(
        &self,
        policy: &FallbackWorkspaceBudgetPolicy,
        item_capacity: usize,
    ) -> FgfxResult<FallbackWorkspaceBudgetReport> {
        build_fallback_workspace_budget_prepared(self, policy, item_capacity)
    }
}

impl CommandIslandPlan {
    pub fn build_resource_contracts_prepared(
        &self,
        chains: &CommandChainPlan,
        requirements: &ResourceRequirementManifest,
    ) -> FgfxResult<CommandIslandResourceContractPlan> {
        self.build_resource_contracts_prepared_limited(chains, requirements, usize::MAX, usize::MAX)
    }

    pub fn build_resource_contracts_prepared_limited(
        &self,
        chains: &CommandChainPlan,
        requirements: &ResourceRequirementManifest,
        contract_capacity: usize,
        requirement_capacity: usize,
    ) -> FgfxResult<CommandIslandResourceContractPlan> {
        build_island_resource_contracts_prepared(
            chains,
            self,
            requirements,
            contract_capacity,
            requirement_capacity,
        )
    }

    pub fn build_abstract_command_lists_prepared(
        &self,
        list: &DisplayList,
        chains: &CommandChainPlan,
        contracts: &CommandIslandResourceContractPlan,
        dry_run: &DryRunEncodeReport,
    ) -> FgfxResult<AbstractCommandListManifest> {
        self.build_abstract_command_lists_prepared_limited(
            list,
            chains,
            contracts,
            dry_run,
            usize::MAX,
            usize::MAX,
        )
    }

    pub fn build_abstract_command_lists_prepared_limited(
        &self,
        list: &DisplayList,
        chains: &CommandChainPlan,
        contracts: &CommandIslandResourceContractPlan,
        dry_run: &DryRunEncodeReport,
        list_capacity: usize,
        packet_capacity: usize,
    ) -> FgfxResult<AbstractCommandListManifest> {
        build_abstract_command_lists_prepared(
            list,
            chains,
            self,
            contracts,
            dry_run,
            list_capacity,
            packet_capacity,
        )
    }
}

impl AbstractCommandListManifest {
    pub fn build_capacity_splits_prepared(
        &self,
        policy: &CommandListCapacityPolicy,
    ) -> FgfxResult<CommandListSplitPlan> {
        self.build_capacity_splits_prepared_limited(policy, usize::MAX)
    }

    pub fn build_capacity_splits_prepared_limited(
        &self,
        policy: &CommandListCapacityPolicy,
        segment_capacity: usize,
    ) -> FgfxResult<CommandListSplitPlan> {
        build_command_list_capacity_splits_prepared(self, policy, segment_capacity)
    }

    pub fn encode_adapter_prepared<A: AbstractEncodeAdapter + ?Sized>(
        &self,
        splits: &CommandListSplitPlan,
        adapter: &mut A,
    ) -> FgfxResult<EncodeAdapterReport> {
        self.encode_adapter_prepared_limited(splits, adapter, usize::MAX)
    }

    pub fn encode_adapter_prepared_limited<A: AbstractEncodeAdapter + ?Sized>(
        &self,
        splits: &CommandListSplitPlan,
        adapter: &mut A,
        item_capacity: usize,
    ) -> FgfxResult<EncodeAdapterReport> {
        build_encode_adapter_report_prepared(self, splits, adapter, item_capacity)
    }
}

pub trait AbstractEncodeAdapter {
    fn command_list_available(&self) -> bool {
        true
    }

    fn has_segment_begin(&self) -> bool {
        true
    }

    fn has_packet(&self) -> bool {
        true
    }

    fn has_segment_end(&self) -> bool {
        true
    }

    fn segment_begin(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
        AbstractEncodeResult::Continue
    }

    fn packet(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
        _packet_index: u32,
        _packet: &AbstractCommandPacket,
    ) -> AbstractEncodeResult {
        AbstractEncodeResult::Continue
    }

    fn segment_end(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
        AbstractEncodeResult::Continue
    }
}

pub(super) fn command_chain_island_index(islands: &CommandIslandPlan, chain_index: u32) -> u32 {
    islands
        .islands
        .iter()
        .position(|island| {
            chain_index >= island.first_chain
                && chain_index - island.first_chain < island.chain_count
        })
        .map(|index| index as u32)
        .unwrap_or(u32::MAX)
}

pub(super) fn command_chain_pass_for_op(
    plan: &FramePlan,
    chain: &CommandChain,
    op_index: u32,
) -> u32 {
    plan.passes
        .iter()
        .enumerate()
        .skip(chain.first_pass as usize)
        .take(chain.pass_count as usize)
        .find(|(_, pass)| op_index >= pass.first_op && op_index - pass.first_op < pass.op_count)
        .map(|(index, _)| index as u32)
        .unwrap_or(chain.first_pass)
}
