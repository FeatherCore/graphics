/*
 * FGFX source note / FGFX 源码说明:
 * Material 3D draw capability blocker attribution rules.
 * Material 3D draw capability blocker 归因规则。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_material_blockers(
                                      fgfx_capability_rule_t *rule,
                                      const fgfx_material_t *material,
                                      const fgfx_3d_state_t *state,
                                      const fgfx_caps_t *caps)
{
  if (material == NULL)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
      return;
    }

  if (!caps->material_resource ||
      (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
       !caps->material_solid_color) ||
      ((material->mode == FGFX_MATERIAL_TEXTURED ||
        material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
       (!caps->texture_resource || !caps->material_textured)) ||
      (!fgfx_sampler_is_default(&material->sampler) &&
       !caps->sampler_state_3d) ||
      !fgfx_material_lighting_supported_by_caps(material, state, caps))
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED);
    }
}

void fgfx_capability_rule_add_3d_material_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (rule == NULL || cmd == NULL || caps == NULL)
    {
      return;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_vertices_material.material,
            &cmd->u.draw_vertices_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_vertices_material.state, caps);
        break;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        if (cmd->u.draw_mesh_material.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (!caps->mesh_resource ||
            (cmd->u.draw_mesh_material.mesh != NULL &&
             !fgfx_index_buffer_supported_by_caps(
               cmd->u.draw_mesh_material.mesh->index_buffer, caps)))
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        fgfx_capability_rule_add_material_blockers(
            rule, cmd->u.draw_mesh_material.material,
            &cmd->u.draw_mesh_material.state, caps);
        if (!fgfx_mvp_is_identity(cmd->u.draw_mesh_material.mvp) &&
            !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        fgfx_capability_rule_add_3d_state_blockers(
            rule, &cmd->u.draw_mesh_material.state, caps);
        break;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        if (!caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
          }
        if ((cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM &&
             (cmd->u.draw_vertices_material_transform.transform
                .has_normal_matrix ||
              (cmd->u.draw_vertices_material_transform.material != NULL &&
               cmd->u.draw_vertices_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT))) ||
            (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM &&
             (cmd->u.draw_mesh_material_transform.transform
                .has_normal_matrix ||
              (cmd->u.draw_mesh_material_transform.material != NULL &&
               cmd->u.draw_mesh_material_transform.material->shading ==
                 FGFX_MATERIAL_SHADING_LAMBERT))))
          {
            if (!caps->normal_matrix_3d)
              {
                fgfx_capability_rule_add_blocker(
                    rule,
                    FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED);
              }
          }
        if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM &&
            cmd->u.draw_mesh_material_transform.mesh == NULL)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED);
          }
        if (cmd->kind == FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM &&
            !caps->mesh_resource)
          {
            fgfx_capability_rule_add_blocker(
                rule, FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE);
          }
        if (cmd->kind == FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM)
          {
            fgfx_capability_rule_add_material_blockers(
                rule, cmd->u.draw_vertices_material_transform.material,
                &cmd->u.draw_vertices_material_transform.state, caps);
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_vertices_material_transform.state, caps);
          }
        else
          {
            fgfx_capability_rule_add_material_blockers(
                rule, cmd->u.draw_mesh_material_transform.material,
                &cmd->u.draw_mesh_material_transform.state, caps);
            fgfx_capability_rule_add_3d_state_blockers(
                rule, &cmd->u.draw_mesh_material_transform.state, caps);
          }
        break;
      default:
        break;
    }
}
