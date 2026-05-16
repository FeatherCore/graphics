/*
 * FGFX source note / FGFX 源码说明:
 * Private cost-policy and dry-run encode contracts.
 * cost-policy 与 dry-run encode 私有契约。
 */

#ifndef FGFX_PLANNER_POLICY_INTERNAL_H
#define FGFX_PLANNER_POLICY_INTERNAL_H

#include "../fgfx_planner_internal.h"

uint32_t fgfx_cost_policy_reason_bit(fgfx_cost_policy_reason_t reason);
uint32_t fgfx_dry_run_encode_blocker_bit(
                                      fgfx_dry_run_encode_blocker_t blocker);

#endif
