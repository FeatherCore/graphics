/*
 * FGFX source note / FGFX 源码说明:
 * Vertex-array 3D draw capability blocker attribution rules.
 * Vertex-array 3D draw capability blocker 归因规则。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_vertex_array_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_vertex_array_t *array,
                                      const fgfx_caps_t *caps)
{
  if (array == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (!caps->vertex_layout || !caps->vertex_streams ||
      array->stream_count > caps->max_vertex_streams ||
      array->attribute_count > caps->max_vertex_attributes ||
      !fgfx_index_buffer_supported_by_caps(array->index_buffer, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED);
    }
}

void fgfx_capability_rule_add_3d_vertex_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (rule == NULL || cmd == NULL || caps == NULL)
    {
      return;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array.array, caps);
        if (cmd->u.draw_vertex_array.texture != NULL &&
            !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_material.array, caps);
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertex_array_material.material,
            &cmd->u.draw_vertex_array_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_material.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_transform.array, caps);
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
            (cmd->u.draw_vertex_array_transform.transform.has_normal_matrix &&
             !caps->normal_matrix_3d))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        if (cmd->u.draw_vertex_array_transform.texture != NULL &&
            !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_transform.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        fgfx_capability_rule_add_vertex_array_blockers(
            rule, cmd->u.draw_vertex_array_material_transform.array, caps);
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertex_array_material_transform.material,
            &cmd->u.draw_vertex_array_material_transform.state, caps);
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
            (((cmd->u.draw_vertex_array_material_transform.material != NULL &&
               cmd->u.draw_vertex_array_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT) ||
              cmd->u.draw_vertex_array_material_transform.transform
                .has_normal_matrix) && !caps->normal_matrix_3d))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertex_array_material_transform.state, caps);
        break;
      default:
        break;
    }
}
