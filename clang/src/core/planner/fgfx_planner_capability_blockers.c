/*
 * FGFX source note / FGFX 源码说明:
 * Shared capability blocker attribution helpers.
 * 共享 capability blocker 归因 helper。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_blocker(fgfx_capability_rule_t *rule,
                                             fgfx_capability_blocker_t blocker)
{
  if (rule == NULL || blocker == FGFX_CAPABILITY_BLOCKER_NONE)
    {
      return;
    }

  if (rule->primary_blocker == FGFX_CAPABILITY_BLOCKER_NONE)
    {
      rule->primary_blocker = blocker;
    }
  rule->blocker_mask |= 1u << (uint32_t)blocker;
}
