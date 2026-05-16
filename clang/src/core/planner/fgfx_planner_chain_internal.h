/*
 * FGFX source note / FGFX 源码说明:
 * Private command-chain and island planner contracts.
 * command-chain 与 island planner 私有契约。
 */

#ifndef FGFX_PLANNER_CHAIN_INTERNAL_H
#define FGFX_PLANNER_CHAIN_INTERNAL_H

#include "../fgfx_planner_internal.h"

bool fgfx_command_chain_native(const fgfx_command_chain_t *chain);
bool fgfx_command_chain_fallback(const fgfx_command_chain_t *chain);
fgfx_command_island_break_reason_t fgfx_command_island_bridge_reason(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_command_chain_t *fallback,
                                      const fgfx_command_chain_t *next_native);
uint32_t fgfx_command_chain_resource_bind_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain);
uint32_t fgfx_command_chain_state_change_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain);

#endif
