/*
 * FGFX source note / FGFX 源码说明:
 * Private abstract command-list planner contracts.
 * abstract command-list planner 私有契约。
 */

#ifndef FGFX_PLANNER_ABSTRACT_INTERNAL_H
#define FGFX_PLANNER_ABSTRACT_INTERNAL_H

#include "fgfx_planner_policy_internal.h"

uint32_t fgfx_abstract_command_list_blocker_bit(
                              fgfx_abstract_command_list_blocker_t blocker);
void fgfx_abstract_command_list_add_blocker(
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_list_blocker_t blocker);
fgfx_abstract_command_packet_kind_t
fgfx_abstract_command_packet_kind_from_requirement(
                              fgfx_resource_requirement_kind_t kind);
bool fgfx_abstract_command_list_add_packet(
                              fgfx_abstract_command_list_manifest_t *manifest,
                              fgfx_abstract_command_list_t *list,
                              fgfx_abstract_command_packet_kind_t kind,
                              uint32_t island_index,
                              uint32_t chain_index,
                              uint32_t graph_pass_index,
                              uint32_t pass_index,
                              uint32_t op_index,
                              uint32_t command_kind,
                              uint32_t source_requirement_index,
                              uint64_t resource_id,
                              uint64_t generation,
                              bool anonymous,
                              uint32_t desired_access,
                              uint32_t completed_access);
void fgfx_abstract_command_list_add_contract_blockers(
                              fgfx_abstract_command_list_t *list,
                              uint32_t contract_blocker_mask);
void fgfx_abstract_command_list_add_dry_run_blockers(
                              fgfx_abstract_command_list_t *list,
                              const fgfx_dry_run_encode_item_t *dry_run);

#endif
