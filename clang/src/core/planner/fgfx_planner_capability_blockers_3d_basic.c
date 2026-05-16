/*
 * FGFX source note / FGFX 源码说明:
 * Basic 3D draw capability blocker attribution rules.
 * 基础 3D draw capability blocker 归因规则。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_3d_basic_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (rule == NULL || cmd == NULL || caps == NULL)
    {
      return;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
        if (cmd->u.draw_vertices.texture != NULL && !caps->texture_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertices.state, caps);
        break;
      case FGFX_CMD_DRAW_MESH:
        if (cmd->u.draw_mesh.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (!caps->mesh_resource ||
            (cmd->u.draw_mesh.mesh != NULL &&
             !fgfx_index_buffer_supported_by_caps(
               cmd->u.draw_mesh.mesh->index_buffer, caps)) ||
            (cmd->u.draw_mesh.texture != NULL && !caps->texture_resource))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (!fgfx_mvp_is_identity(cmd->u.draw_mesh.mvp) && !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_mesh.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        if ((cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM &&
             cmd->u.draw_vertices_transform.transform.has_normal_matrix) ||
            (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM &&
             cmd->u.draw_mesh_transform.transform.has_normal_matrix))
          {
            if (!caps->normal_matrix_3d)
              {
                fgfx_capability_rule_add_blocker(
                    rule,
                    FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
              }
          }
        if (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM &&
            cmd->u.draw_mesh_transform.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (cmd->kind == FGFX_CMD_DRAW_MESH_TRANSFORM && !caps->mesh_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (cmd->kind == FGFX_CMD_DRAW_VERTICES_TRANSFORM)
          {
            if (cmd->u.draw_vertices_transform.texture != NULL &&
                !caps->texture_resource)
              {
                fgfx_capability_rule_add_blocker(
                    rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
              }
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_vertices_transform.state, caps);
          }
        else
          {
            if (cmd->u.draw_mesh_transform.texture != NULL &&
                !caps->texture_resource)
              {
                fgfx_capability_rule_add_blocker(
                    rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
              }
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_mesh_transform.state, caps);
          }
        break;
      default:
        break;
    }
}
