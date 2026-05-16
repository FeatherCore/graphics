/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral basic 3D draw capability support predicates.
 * backend-neutral 基础 3D draw capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_command_3d_basic_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
        if (!caps->profile_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (!fgfx_mvp_is_identity(cmd->u.draw_vertices.mvp) &&
            !caps->mvp_matrix)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(&cmd->u.draw_vertices.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(&cmd->u.draw_vertices.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices.state.stencil.enabled ||
            cmd->u.draw_vertices.state.depth_write ||
            cmd->u.draw_vertices.state.depth_func != FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh.mesh;
          if (!caps->profile_3d || !caps->mesh_resource || mesh == NULL)
            {
              return false;
            }

          if (cmd->u.draw_mesh.texture != NULL && !caps->texture_resource)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(&cmd->u.draw_mesh.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&cmd->u.draw_mesh.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh.state.stencil.enabled ||
              cmd->u.draw_mesh.state.depth_write ||
              cmd->u.draw_mesh.state.depth_func != FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        if (!caps->profile_3d || !caps->transform_3d || !caps->camera_3d ||
            !caps->mvp_matrix)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.texture != NULL &&
            !caps->texture_resource)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.transform.has_normal_matrix &&
            !caps->normal_matrix_3d)
          {
            return false;
          }

        if (!fgfx_viewport_state_is_default(
                &cmd->u.draw_vertices_transform.state) &&
            !caps->viewport_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.depth_clip_mode !=
                FGFX_DEPTH_CLIP_MODE_CANONICAL &&
            !caps->depth_clip_mode_3d)
          {
            return false;
          }

        if (!fgfx_sampler_is_default(
                &cmd->u.draw_vertices_transform.state.sampler) &&
            !caps->sampler_state_3d)
          {
            return false;
          }

        if (cmd->u.draw_vertices_transform.state.stencil.enabled ||
            cmd->u.draw_vertices_transform.state.depth_write ||
            cmd->u.draw_vertices_transform.state.depth_func !=
              FGFX_DEPTH_ALWAYS)
          {
            return caps->depth_stencil;
          }

        return true;

      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_transform.mesh;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              mesh == NULL)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.texture != NULL &&
              !caps->texture_resource)
            {
              return false;
            }

          if (mesh->index_buffer != NULL)
            {
              if (mesh->index_buffer->index_type == FGFX_INDEX_U16 &&
                  !caps->index_u16)
                {
                  return false;
                }

              if (mesh->index_buffer->index_type == FGFX_INDEX_U32 &&
                  !caps->index_u32)
                {
                  return false;
                }
            }

          if (cmd->u.draw_mesh_transform.transform.has_normal_matrix &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(
                  &cmd->u.draw_mesh_transform.state.sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_transform.state.depth_write ||
              cmd->u.draw_mesh_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      default:
        return false;
    }
}
