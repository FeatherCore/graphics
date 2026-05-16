/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral vertex-array 3D draw capability support predicates.
 * backend-neutral vertex-array 3D draw capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_command_3d_vertex_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array.array == NULL)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array.array->index_buffer, caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams ||
            cmd->u.draw_vertex_array_material.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material.material,
                &cmd->u.draw_vertex_array_material.state, caps))
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material.array->index_buffer,
                caps))
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertex_array_material.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_transform.array == NULL)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array_transform.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (cmd->u.draw_vertex_array_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_transform.array->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_transform.state, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        if (!caps->profile_3d || !caps->vertex_layout ||
            !caps->vertex_streams || !caps->transform_3d ||
            !caps->camera_3d || !caps->mvp_matrix ||
            cmd->u.draw_vertex_array_material_transform.array == NULL ||
            !fgfx_material_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.material,
                &cmd->u.draw_vertex_array_material_transform.state, caps))
          {
            return false;
          }

        if ((cmd->u.draw_vertex_array_material_transform.material->shading ==
               FGFX_MATERIAL_SHADING_LAMBERT ||
             cmd->u.draw_vertex_array_material_transform.transform
               .has_normal_matrix) &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_index_buffer_supported_by_caps(
                cmd->u.draw_vertex_array_material_transform.array
                  ->index_buffer,
                caps))
          {
            return false;
          }

        return fgfx_3d_state_supported_by_caps(
            &cmd->u.draw_vertex_array_material_transform.state, caps);
      default:
        return false;
    }
}
