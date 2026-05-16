/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral planner stage compiled as normal C.
 * 后端无关 planner 阶段，作为普通 C 编译单元构建。
 */

#include "fgfx_planner_capability_internal.h"

#include <limits.h>
#include <string.h>

static const fgfx_render_pass_t *fgfx_frame_plan_pass_for_op(
                                      const fgfx_frame_plan_t *plan,
                                      uint32_t op_index,
                                      uint32_t *pass_index)
{
  size_t i;

  if (pass_index != NULL)
    {
      *pass_index = UINT32_MAX;
    }
  if (plan == NULL || plan->passes == NULL)
    {
      return NULL;
    }

  for (i = 0; i < plan->passes->count; i++)
    {
      const fgfx_render_pass_t *pass = &plan->passes->passes[i];
      if (op_index >= pass->first_op &&
          op_index - pass->first_op < pass->op_count)
        {
          if (pass_index != NULL)
            {
              *pass_index = (uint32_t)i;
            }
          return pass;
        }
    }

  return NULL;
}

static fgfx_plan_outcome_t fgfx_capability_rule_outcome(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_render_pass_t *pass,
                                      const fgfx_capability_rule_t *rule)
{
  if (pass != NULL)
    {
      return pass->outcome;
    }
  if (rule->native_supported && plan != NULL &&
      plan->backend_kind != FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_NATIVE_HARDWARE;
    }
  if (rule->native_supported && plan != NULL &&
      plan->backend_kind == FGFX_PLAN_BACKEND_SOFT)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_OP;
    }
  if (!rule->native_supported && rule->soft_supported)
    {
      return FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK;
    }
  return FGFX_PLAN_OUTCOME_UNSUPPORTED;
}

static void fgfx_capability_rule_report_add_blocker_summary(
                                      fgfx_capability_rule_report_t *report,
                                      fgfx_capability_blocker_t blocker)
{
  switch (blocker)
    {
      case FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED:
        report->profile_disabled_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED:
        report->op_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED:
        report->source_format_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED:
        report->target_format_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED:
        report->blend_mode_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE:
        report->state_not_encodable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE:
        report->resource_not_encodable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED:
        report->three_d_state_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED:
        report->material_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED:
        report->vertex_layout_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED:
        report->validation_failed_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_TEXTURE_FEEDBACK_UNSUPPORTED:
        report->texture_feedback_unsupported_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE:
        report->command_list_unavailable_count++;
        break;
      case FGFX_CAPABILITY_BLOCKER_NONE:
      default:
        break;
    }
}

static void fgfx_capability_rule_report_add_summary(
                                      fgfx_capability_rule_report_t *report,
                                      const fgfx_capability_rule_t *rule)
{
  uint32_t blocker;

  if (report == NULL || rule == NULL)
    {
      return;
    }

  if (rule->native_supported)
    {
      report->native_supported_count++;
    }
  if (rule->soft_supported)
    {
      report->soft_supported_count++;
    }
  if (rule->state_command)
    {
      report->state_command_count++;
    }

  switch (rule->planned_outcome)
    {
      case FGFX_PLAN_OUTCOME_NATIVE_HARDWARE:
      case FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE:
      case FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE:
        report->planned_native_count++;
        break;
      case FGFX_PLAN_OUTCOME_SOFTWARE_OP:
      case FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK:
        report->planned_software_count++;
        break;
      case FGFX_PLAN_OUTCOME_UNSUPPORTED:
      default:
        report->planned_unsupported_count++;
        break;
    }

  if (rule->blocker_mask == 0u)
    {
      report->no_blocker_count++;
      return;
    }

  for (blocker = FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED;
       blocker <= FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE;
       blocker++)
    {
      if ((rule->blocker_mask & (1u << blocker)) != 0u)
        {
          fgfx_capability_rule_report_add_blocker_summary(
              report, (fgfx_capability_blocker_t)blocker);
        }
    }
}

fgfx_status_t fgfx_frame_plan_build_capability_rules_prepared(
                              fgfx_capability_rule_report_t *report,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              uint32_t graph_pass_index)
{
  const fgfx_command_t *commands;
  fgfx_caps_t soft_caps;
  fgfx_planner_state_t state;
  fgfx_planner_state_t state_stack[FGFX_STATE_STACK_MAX];
  size_t state_depth = 0u;
  size_t i;

  if (report == NULL || plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  fgfx_capability_rule_report_clear(report);
  report->source_pass_overflow = plan->passes->overflow;
  commands = (const fgfx_command_t *)list->commands;
  soft_caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_planner_state_init(&state, target);

  for (i = 0; i < list->count; i++)
    {
      fgfx_capability_rule_t rule;
      const fgfx_render_pass_t *pass;
      uint32_t pass_index;

      memset(&rule, 0, sizeof(rule));
      rule.graph_pass_index = graph_pass_index;
      rule.op_index = (uint32_t)i;
      rule.command_kind = (uint32_t)commands[i].kind;
      fgfx_capability_rule_evaluate_command(
          &rule, &commands[i], &plan->caps, &soft_caps, &state, target);
      pass = fgfx_frame_plan_pass_for_op(plan, (uint32_t)i, &pass_index);
      rule.pass_index = pass_index;
      rule.planned_outcome =
        fgfx_capability_rule_outcome(plan, pass, &rule);

      if (report->rules == NULL || report->count >= report->capacity)
        {
          report->rule_overflow = true;
          return FGFX_OK;
        }
      report->rules[report->count++] = rule;
      fgfx_capability_rule_report_add_summary(report, &rule);

      if (rule.state_command)
        {
          fgfx_status_t status =
            fgfx_planner_state_apply(&commands[i], target, &state,
                                     state_stack, &state_depth);
          if (status != FGFX_OK)
            {
              return status;
            }
        }
    }

  return FGFX_OK;
}
