use super::*;

pub(super) const FALLBACK_WORKSPACE_BUDGET_BLOCKERS: [FallbackWorkspaceBudgetBlocker; 13] = [
    FallbackWorkspaceBudgetBlocker::OrderedDirect,
    FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate,
    FallbackWorkspaceBudgetBlocker::PlacementBlocked,
    FallbackWorkspaceBudgetBlocker::TemporaryBytes,
    FallbackWorkspaceBudgetBlocker::SyntheticComposites,
    FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow,
    FallbackWorkspaceBudgetBlocker::SourcePlanOverflow,
    FallbackWorkspaceBudgetBlocker::ChainOverflow,
    FallbackWorkspaceBudgetBlocker::IslandOverflow,
    FallbackWorkspaceBudgetBlocker::RequirementOverflow,
    FallbackWorkspaceBudgetBlocker::ContractOverflow,
    FallbackWorkspaceBudgetBlocker::AbstractListOverflow,
    FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow,
];

pub(super) fn fallback_workspace_budget_add_blocker(
    item: &mut FallbackWorkspaceBudgetItem,
    blocker: FallbackWorkspaceBudgetBlocker,
) {
    if blocker == FallbackWorkspaceBudgetBlocker::None {
        return;
    }
    if item.primary_blocker == FallbackWorkspaceBudgetBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

pub(super) fn fallback_workspace_budget_add_summary(
    report: &mut FallbackWorkspaceBudgetReport,
    item: &FallbackWorkspaceBudgetItem,
) {
    match item.status {
        FallbackWorkspaceBudgetStatus::Fit => report.fit_count += 1,
        FallbackWorkspaceBudgetStatus::Blocked => report.blocked_count += 1,
        FallbackWorkspaceBudgetStatus::OverBudget => report.over_budget_count += 1,
        FallbackWorkspaceBudgetStatus::Skipped => report.skipped_count += 1,
    }
    if item.bridgeable {
        report.bridgeable_count += 1;
    }
    if item.pre_renderable {
        report.pre_renderable_count += 1;
    }
    if item.cacheable {
        report.cacheable_count += 1;
    }
    if item.preserves_island {
        report.preserves_island_count += 1;
    }
    report.estimated_temporary_bytes = report
        .estimated_temporary_bytes
        .saturating_add(item.estimated_temporary_bytes);
    report.synthetic_composite_count = report
        .synthetic_composite_count
        .saturating_add(item.synthetic_composite_count);

    for blocker in FALLBACK_WORKSPACE_BUDGET_BLOCKERS {
        if item.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            FallbackWorkspaceBudgetBlocker::None => {}
            FallbackWorkspaceBudgetBlocker::OrderedDirect => report.ordered_direct_count += 1,
            FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate => {
                report.not_workspace_candidate_count += 1
            }
            FallbackWorkspaceBudgetBlocker::PlacementBlocked => report.placement_blocked_count += 1,
            FallbackWorkspaceBudgetBlocker::TemporaryBytes => {
                report.temporary_bytes_over_budget_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SyntheticComposites => {
                report.synthetic_composite_over_budget_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow => {
                report.source_placement_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SourcePlanOverflow => {
                report.source_plan_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ChainOverflow => report.chain_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::IslandOverflow => report.island_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::RequirementOverflow => {
                report.requirement_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ContractOverflow => report.contract_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::AbstractListOverflow => {
                report.abstract_list_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow => {
                report.report_capacity_overflow_count += 1
            }
        }
    }
}

pub(super) fn fallback_workspace_budget_push(
    report: &mut FallbackWorkspaceBudgetReport,
    item: FallbackWorkspaceBudgetItem,
) -> bool {
    if report.items.len() >= report.capacity {
        report.report_overflow = true;
        report.report_capacity_overflow_count += 1;
        return false;
    }
    fallback_workspace_budget_add_summary(report, &item);
    report.items.push(item);
    true
}

pub(super) fn build_fallback_workspace_budget_prepared(
    placements: &FallbackPlacementPlan,
    policy: &FallbackWorkspaceBudgetPolicy,
    item_capacity: usize,
) -> FgfxResult<FallbackWorkspaceBudgetReport> {
    let mut report = FallbackWorkspaceBudgetReport::new(item_capacity);
    report.source_placement_overflow = placements.placement_overflow;
    report.source_plan_overflow = placements.source_plan_overflow;
    report.chain_overflow = placements.chain_overflow;
    report.island_overflow = placements.island_overflow;
    report.requirement_overflow = placements.requirement_overflow;
    report.contract_overflow = placements.contract_overflow;
    report.abstract_list_overflow = placements.abstract_list_overflow;

    // Workspace budget is pressure accounting over placement rows only. It does
    // not allocate fallback surfaces or change cache state.
    //
    // workspace budget 只对 placement row 做压力统计，不分配 fallback surface，
    // 也不改变 cache 状态。
    for (index, placement) in placements.placements.iter().enumerate() {
        let mut item = FallbackWorkspaceBudgetItem {
            source_placement_index: index as u32,
            chain_index: placement.chain_index,
            island_index: placement.island_index,
            graph_pass_index: placement.graph_pass_index,
            first_pass: placement.first_pass,
            pass_count: placement.pass_count,
            first_op: placement.first_op,
            op_count: placement.op_count,
            fallback: placement.fallback,
            placement_kind: placement.kind,
            placement_primary_blocker: placement.primary_blocker,
            placement_blocker_mask: placement.blocker_mask,
            fallback_surface_index: placement.fallback_surface_index,
            synthetic_composite_index: placement.synthetic_composite_index,
            cache_hint: placement.cache_hint,
            cache_key_stable: placement.cache_key_stable,
            bridgeable: placement.bridgeable,
            pre_renderable: placement.pre_renderable,
            cacheable: placement.cacheable,
            preserves_island: placement.preserves_island,
            estimated_temporary_bytes: placement.estimated_temporary_bytes,
            synthetic_composite_count: placement.synthetic_composite_count,
            status: FallbackWorkspaceBudgetStatus::Skipped,
            primary_blocker: FallbackWorkspaceBudgetBlocker::None,
            blocker_mask: 0,
        };

        if report.source_placement_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow,
            );
        }
        if report.source_plan_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SourcePlanOverflow,
            );
        }
        if report.chain_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::ChainOverflow,
            );
        }
        if report.island_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::IslandOverflow,
            );
        }
        if report.requirement_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::RequirementOverflow,
            );
        }
        if report.contract_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::ContractOverflow,
            );
        }
        if report.abstract_list_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::AbstractListOverflow,
            );
        }

        let workspace_candidate = matches!(
            placement.kind,
            FallbackPlacementKind::BridgedPrerender
                | FallbackPlacementKind::IndependentPrerender
                | FallbackPlacementKind::CacheReuseCandidate
        );
        if placement.kind == FallbackPlacementKind::OrderedDirect {
            item.status = FallbackWorkspaceBudgetStatus::Skipped;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::OrderedDirect,
            );
        } else if placement.kind == FallbackPlacementKind::Blocked || placement.blocker_mask != 0 {
            item.status = FallbackWorkspaceBudgetStatus::Blocked;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::PlacementBlocked,
            );
        } else if !workspace_candidate {
            item.status = FallbackWorkspaceBudgetStatus::Skipped;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate,
            );
        } else if placement.estimated_temporary_bytes > policy.max_temporary_bytes {
            item.status = FallbackWorkspaceBudgetStatus::OverBudget;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::TemporaryBytes,
            );
        } else if placement.synthetic_composite_count > policy.max_synthetic_composites {
            item.status = FallbackWorkspaceBudgetStatus::OverBudget;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SyntheticComposites,
            );
        } else {
            item.status = FallbackWorkspaceBudgetStatus::Fit;
        }

        if !fallback_workspace_budget_push(&mut report, item) {
            if let Some(last) = report.items.last_mut() {
                fallback_workspace_budget_add_blocker(
                    last,
                    FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow,
                );
            }
            return Ok(report);
        }
    }

    Ok(report)
}
