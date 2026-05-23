/*
 * FGFX source note / FGFX 源码说明:
 * Capability blocker attribution and rule evaluation.
 * capability blocker 归因与规则评估。
 */

#include "fgfx_planner_capability_internal.h"

static bool fgfx_capability_state_command_encodable(
                                      const fgfx_command_t *cmd,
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
        return fgfx_planner_pass_transform2d_is_identity(cmd->u.transform.transform) ||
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

static bool fgfx_command_is_3d_draw(const fgfx_command_t *cmd)
{
  if (cmd == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return true;
      default:
        return false;
    }
}

void fgfx_capability_rule_evaluate_command(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps,
                                      const fgfx_caps_t *soft_caps,
                                      const fgfx_planner_state_t *state,
                                      const fgfx_surface_t *target)
{
  bool supported;

  if (rule == NULL)
    {
      return;
    }

  rule->native_supported = false;
  rule->soft_supported = false;
  rule->state_command = fgfx_cmd_is_state(cmd);
  rule->primary_blocker = FGFX_CAPABILITY_BLOCKER_NONE;
  rule->blocker_mask = 0u;

  if (cmd == NULL || caps == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (rule->state_command)
    {
      rule->native_supported =
        fgfx_capability_state_command_encodable(cmd, caps);
      rule->soft_supported =
        soft_caps == NULL ||
        fgfx_capability_state_command_encodable(cmd, soft_caps);
      if (!rule->native_supported)
        {
          fgfx_capability_rule_add_blocker(
              rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
        }
      return;
    }

  supported = fgfx_command_supported_by_caps_state(cmd, caps, state, target);
  rule->native_supported = supported;
  rule->soft_supported = soft_caps == NULL ? false :
      fgfx_command_supported_by_caps_state(cmd, soft_caps, state, target);
  if (supported)
    {
      return;
    }

  if (!fgfx_command_source_formats_supported_by_caps(cmd, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED);
    }
  if (target != NULL &&
      !fgfx_caps_support_format(caps->surface_formats, target->format))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED);
    }
  if (!fgfx_caps_support_blend(caps, fgfx_command_blend(cmd)))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED);
    }
  if (state != NULL && state->layer_depth > 0 && !caps->layer)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
    }
  if (state != NULL && cmd->kind != FGFX_CMD_CLEAR)
    {
      bool needs_clip =
        !fgfx_rect_equal(state->state.clip, fgfx_target_bounds(target));
      if (needs_clip && !caps->clip)
        {
          fgfx_capability_rule_add_blocker(
              rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
        }
      if (fgfx_command_is_2d_draw(cmd))
        {
          if (!fgfx_planner_pass_transform2d_is_identity(state->state.transform) &&
              !fgfx_command_transform_supported_by_caps(cmd, caps))
            {
              fgfx_capability_rule_add_blocker(
                  rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
            }
          if (state->state.opacity != 255u &&
              !fgfx_command_opacity_supported_by_caps(cmd, caps))
            {
              fgfx_capability_rule_add_blocker(
                  rule, FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE);
            }
        }
    }

  if (fgfx_command_is_2d_draw(cmd) || cmd->kind == FGFX_CMD_CLEAR)
    {
      fgfx_capability_rule_add_2d_blockers(rule, cmd, caps);
    }
  else if (fgfx_command_is_3d_draw(cmd))
    {
      fgfx_capability_rule_add_3d_blockers(rule, cmd, caps);
    }

  if (rule->blocker_mask == 0u)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED);
    }
}
