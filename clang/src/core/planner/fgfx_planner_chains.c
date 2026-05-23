/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral planner stage compiled as normal C.
 * 后端无关 planner 阶段，作为普通 C 编译单元构建。
 */

#include "fgfx_planner_chain_internal.h"

#include <limits.h>
#include <string.h>

static fgfx_command_chain_kind_t
fgfx_command_chain_kind_from_outcome(fgfx_plan_outcome_t outcome)
{
  switch (outcome)
    {
      case FGFX_PLAN_OUTCOME_NATIVE_HARDWARE:
      case FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE:
      case FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE:
        return FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;

      case FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK:
        return FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK;

      case FGFX_PLAN_OUTCOME_SOFTWARE_OP:
        return FGFX_COMMAND_CHAIN_SOFTWARE_OP;

      case FGFX_PLAN_OUTCOME_UNSUPPORTED:
      default:
        return FGFX_COMMAND_CHAIN_UNSUPPORTED;
    }
}

bool fgfx_command_chain_native(const fgfx_command_chain_t *chain)
{
  return chain != NULL &&
         chain->kind == FGFX_COMMAND_CHAIN_NATIVE_HARDWARE;
}

bool fgfx_command_chain_fallback(const fgfx_command_chain_t *chain)
{
  return chain != NULL &&
         chain->kind == FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK;
}

void fgfx_cost_add(fgfx_cost_t *dst, const fgfx_cost_t *src)
{
  if (dst == NULL || src == NULL)
    {
      return;
    }

  dst->cpu_cycles += src->cpu_cycles;
  dst->gpu_cycles += src->gpu_cycles;
  dst->bus_bytes_read += src->bus_bytes_read;
  dst->bus_bytes_written += src->bus_bytes_written;
  dst->submit_count += src->submit_count;
  dst->barrier_count += src->barrier_count;
  dst->temporary_bytes += src->temporary_bytes;
  dst->command_bytes += src->command_bytes;
  dst->cache_flush_bytes += src->cache_flush_bytes;
  dst->cache_invalidate_bytes += src->cache_invalidate_bytes;
  dst->quality_loss += src->quality_loss;
}

static bool fgfx_transform2d_is_identity(fgfx_transform2d_t transform)
{
  fgfx_transform2d_t identity = fgfx_transform2d_identity();

  return memcmp(&transform, &identity, sizeof(transform)) == 0;
}

static bool fgfx_state_command_encodable(const fgfx_command_t *cmd,
                                         const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_PUSH_STATE:
      case FGFX_CMD_POP_STATE:
      case FGFX_CMD_RESET_TRANSFORM:
        return true;

      case FGFX_CMD_CLIP_RECT:
        return caps->clip;

      case FGFX_CMD_SET_TRANSFORM:
      case FGFX_CMD_CONCAT_TRANSFORM:
        return fgfx_transform2d_is_identity(cmd->u.transform.transform) ||
               caps->transform_2d || caps->fill_rect_transform ||
               caps->stroke_rect_transform || caps->line_transform ||
               caps->blit_transform || caps->mask_transform ||
               caps->gradient_transform;

      case FGFX_CMD_SET_OPACITY:
        return cmd->u.set_opacity.opacity == 255u ||
               caps->opacity || caps->texture_opacity;

      case FGFX_CMD_BEGIN_LAYER:
      case FGFX_CMD_END_LAYER:
        return caps->layer;

      default:
        return false;
    }
}

static bool fgfx_command_gap_encodable(const fgfx_display_list_t *list,
                                       const fgfx_caps_t *caps,
                                       uint32_t begin,
                                       uint32_t end)
{
  const fgfx_command_t *commands;
  uint32_t i;

  if (begin >= end)
    {
      return true;
    }

  if (list == NULL || caps == NULL || end > list->count)
    {
      return false;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = begin; i < end; i++)
    {
      if (!fgfx_cmd_is_state(&commands[i]) ||
          !fgfx_state_command_encodable(&commands[i], caps))
        {
          return false;
        }
    }

  return true;
}

static uint32_t fgfx_count_fallback_surfaces_for_pass(
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t pass_index)
{
  uint32_t count = 0;
  size_t i;

  if (plan == NULL || plan->fallback_surfaces == NULL)
    {
      return 0;
    }

  for (i = 0; i < plan->fallback_surfaces->count; i++)
    {
      if (plan->fallback_surfaces->surfaces[i].producer_pass_index ==
          pass_index)
        {
          count++;
        }
    }

  return count;
}

static uint32_t fgfx_count_composites_for_pass(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_render_pass_t *pass)
{
  uint32_t first_op;
  uint32_t end_op;
  uint32_t count = 0;
  size_t i;

  if (plan == NULL || pass == NULL || plan->composites == NULL)
    {
      return 0;
    }

  first_op = pass->first_op;
  end_op = pass->first_op + pass->op_count;
  for (i = 0; i < plan->composites->count; i++)
    {
      uint32_t op = plan->composites->composites[i].insert_after_op;
      if (op >= first_op && op < end_op)
        {
          count++;
        }
    }

  return count;
}

static fgfx_command_chain_break_reason_t
fgfx_chain_break_reason(const fgfx_command_chain_t *chain,
                        const fgfx_render_pass_t *pass,
                        bool gap_encodable)
{
  if (!gap_encodable)
    {
      return FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE;
    }

  if (pass->outcome == FGFX_PLAN_OUTCOME_UNSUPPORTED ||
      pass->kind == FGFX_RENDER_PASS_UNSUPPORTED)
    {
      return FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED;
    }

  if (pass->outcome == FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK)
    {
      return pass->fallback == FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE ?
             FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE :
             FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK;
    }

  if (pass->barrier_count > 0)
    {
      return FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED;
    }

  if (chain != NULL &&
      chain->kind != fgfx_command_chain_kind_from_outcome(pass->outcome))
    {
      return FGFX_COMMAND_CHAIN_BREAK_OUTCOME_CHANGE;
    }

  if (chain != NULL && chain->fallback != pass->fallback)
    {
      return FGFX_COMMAND_CHAIN_BREAK_FALLBACK_KIND_CHANGE;
    }

  return FGFX_COMMAND_CHAIN_BREAK_NONE;
}

static void fgfx_command_chain_plan_count_kind(
                                      fgfx_command_chain_plan_t *plan,
                                      fgfx_command_chain_kind_t kind)
{
  switch (kind)
    {
      case FGFX_COMMAND_CHAIN_NATIVE_HARDWARE:
        plan->native_hardware_count++;
        break;
      case FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK:
        plan->software_fallback_count++;
        break;
      case FGFX_COMMAND_CHAIN_SOFTWARE_OP:
        plan->software_op_count++;
        break;
      case FGFX_COMMAND_CHAIN_UNSUPPORTED:
        plan->unsupported_count++;
        break;
    }
}

static void fgfx_command_chain_add_pass(fgfx_command_chain_plan_t *chains,
                                        fgfx_command_chain_t *chain,
                                        const fgfx_frame_plan_t *plan,
                                        const fgfx_render_pass_t *pass,
                                        uint32_t pass_index)
{
  uint32_t end_op = pass->first_op + pass->op_count;
  uint32_t surface_count = fgfx_count_fallback_surfaces_for_pass(plan,
                                                                 pass_index);
  uint32_t composite_count = fgfx_count_composites_for_pass(plan, pass);

  chain->pass_count++;
  if (end_op > chain->first_op)
    {
      chain->op_count = end_op - chain->first_op;
    }
  chain->barrier_count += pass->barrier_count;
  chain->fallback_surface_count += surface_count;
  chain->synthetic_composite_count += composite_count;
  chain->estimated_submit_count += pass->cost.submit_count;
  fgfx_cost_add(&chain->cost, &pass->cost);

  chains->fallback_surface_count += surface_count;
  chains->synthetic_composite_count += composite_count;
  chains->estimated_submit_count += pass->cost.submit_count;
}

fgfx_status_t fgfx_frame_plan_build_command_chains_prepared(
                                    fgfx_command_chain_plan_t *chains,
                                    const fgfx_frame_plan_t *plan,
                                    const fgfx_display_list_t *list,
                                    uint32_t graph_pass_index)
{
  const fgfx_render_pass_plan_t *passes;
  size_t i;

  if (chains == NULL || plan == NULL || list == NULL || plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_command_chain_plan_clear(chains);
  passes = plan->passes;
  chains->source_pass_overflow = passes->overflow;

  /*
   * Chain building consumes the prepared render-pass sequence exactly as-is.
   * It may merge adjacent compatible native spans, but it never reorders passes
   * or asks the planner to classify commands again.
   *
   * chain 构建严格消费已经准备好的 render-pass 顺序。它可以合并相邻且兼容的
   * native 片段，但不会重排 pass，也不会重新调用 planner 对 command 分类。
   */
  for (i = 0; i < passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &passes->passes[i];
      fgfx_command_chain_kind_t kind =
        fgfx_command_chain_kind_from_outcome(pass->outcome);
      uint32_t pass_end_op;
      bool gap_encodable = true;
      bool merge = false;

      if (pass->op_count > 0 &&
          (pass->first_op >= list->count ||
           pass->op_count > list->count - pass->first_op))
        {
          return FGFX_ERR_INVALID;
        }

      pass_end_op = pass->first_op + pass->op_count;
      if (chains->count > 0)
        {
          fgfx_command_chain_t *last = &chains->chains[chains->count - 1];
          uint32_t last_end = last->first_op + last->op_count;
          fgfx_command_chain_break_reason_t reason;

          gap_encodable = fgfx_command_gap_encodable(list, &plan->caps,
                                                     last_end,
                                                     pass->first_op);
          reason = fgfx_chain_break_reason(last, pass, gap_encodable);
          merge = reason == FGFX_COMMAND_CHAIN_BREAK_NONE &&
                  last->kind == kind &&
                  last->fallback == pass->fallback &&
                  pass->barrier_count == 0 &&
                  pass->first_op >= last_end;

          if (merge)
            {
              fgfx_command_chain_add_pass(chains, last, plan, pass,
                                          (uint32_t)i);
              continue;
            }

          if (last->break_reason == FGFX_COMMAND_CHAIN_BREAK_NONE)
            {
              last->break_reason = reason;
            }
        }

      if (chains->chains == NULL || chains->count >= chains->capacity)
        {
          chains->chain_overflow = true;
          if (chains->count > 0)
            {
              chains->chains[chains->count - 1].break_reason =
                FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW;
            }
          return FGFX_OK;
        }

      memset(&chains->chains[chains->count], 0,
             sizeof(chains->chains[chains->count]));
      chains->chains[chains->count].graph_pass_index = graph_pass_index;
      chains->chains[chains->count].first_pass = (uint32_t)i;
      chains->chains[chains->count].first_op = pass->first_op;
      chains->chains[chains->count].op_count = pass_end_op - pass->first_op;
      chains->chains[chains->count].kind = kind;
      chains->chains[chains->count].fallback = pass->fallback;
      chains->chains[chains->count].estimated_context_restart_count =
        chains->count == 0 ? 0u : 1u;
      chains->estimated_context_restart_count +=
        chains->chains[chains->count].estimated_context_restart_count;
      fgfx_command_chain_add_pass(chains, &chains->chains[chains->count],
                                  plan, pass, (uint32_t)i);
      fgfx_command_chain_plan_count_kind(chains, kind);
      chains->count++;
    }

  if (chains->source_pass_overflow && chains->count > 0 &&
      chains->chains[chains->count - 1].break_reason ==
        FGFX_COMMAND_CHAIN_BREAK_NONE)
    {
      chains->chains[chains->count - 1].break_reason =
        FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW;
    }

  return FGFX_OK;
}
