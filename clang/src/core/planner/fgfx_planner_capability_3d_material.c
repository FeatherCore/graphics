/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral material 3D draw capability support predicates.
 * backend-neutral material 3D draw capability 支持谓词。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_material_supported_by_caps(const fgfx_material_t *material,
                                            const fgfx_3d_state_t *state,
                                            const fgfx_caps_t *caps)
{
  if (!caps->material_resource || material == NULL)
    {
      return false;
    }

  if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
      !caps->material_solid_color)
    {
      return false;
    }

  if ((material->mode == FGFX_MATERIAL_TEXTURED ||
       material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
      (!caps->texture_resource || !caps->material_textured))
    {
      return false;
    }

  if (!fgfx_sampler_is_default(&material->sampler) &&
      !caps->sampler_state_3d)
    {
      return false;
    }

  return fgfx_material_lighting_supported_by_caps(material, state, caps);
}

bool fgfx_command_3d_material_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material.material;
          if (!caps->profile_3d || !caps->material_resource ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_vertices_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_vertices_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material.state.stencil.enabled ||
              cmd->u.draw_vertices_material.state.depth_write ||
              cmd->u.draw_vertices_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL:
        {
          const fgfx_mesh_t *mesh = cmd->u.draw_mesh_material.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || mesh == NULL ||
              material == NULL)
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

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if (!fgfx_mvp_is_identity(cmd->u.draw_mesh_material.mvp) &&
              !caps->mvp_matrix)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material, &cmd->u.draw_mesh_material.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material.state.stencil.enabled ||
              cmd->u.draw_mesh_material.state.depth_write ||
              cmd->u.draw_mesh_material.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        {
          const fgfx_material_t *material =
            cmd->u.draw_vertices_material_transform.material;
          if (!caps->profile_3d || !caps->material_resource ||
              !caps->transform_3d || !caps->camera_3d || !caps->mvp_matrix ||
              material == NULL)
            {
              return false;
            }

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_vertices_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_vertices_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_vertices_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_vertices_material_transform.state.stencil.enabled ||
              cmd->u.draw_vertices_material_transform.state.depth_write ||
              cmd->u.draw_vertices_material_transform.state.depth_func !=
                FGFX_DEPTH_ALWAYS)
            {
              return caps->depth_stencil;
            }

          return true;
        }

      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        {
          const fgfx_mesh_t *mesh =
            cmd->u.draw_mesh_material_transform.mesh;
          const fgfx_material_t *material =
            cmd->u.draw_mesh_material_transform.material;
          if (!caps->profile_3d || !caps->mesh_resource ||
              !caps->material_resource || !caps->transform_3d ||
              !caps->camera_3d || !caps->mvp_matrix || mesh == NULL ||
              material == NULL)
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

          if (material->mode == FGFX_MATERIAL_SOLID_COLOR &&
              !caps->material_solid_color)
            {
              return false;
            }

          if ((material->mode == FGFX_MATERIAL_TEXTURED ||
               material->mode == FGFX_MATERIAL_TEXTURED_VERTEX_COLOR) &&
              (!caps->texture_resource || !caps->material_textured))
            {
              return false;
            }

          if ((material->shading == FGFX_MATERIAL_SHADING_LAMBERT ||
               cmd->u.draw_mesh_material_transform.transform
                 .has_normal_matrix) &&
              !caps->normal_matrix_3d)
            {
              return false;
            }

          if (!fgfx_viewport_state_is_default(
                  &cmd->u.draw_mesh_material_transform.state) &&
              !caps->viewport_3d)
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.depth_clip_mode !=
                  FGFX_DEPTH_CLIP_MODE_CANONICAL &&
              !caps->depth_clip_mode_3d)
            {
              return false;
            }

          if (!fgfx_sampler_is_default(&material->sampler) &&
              !caps->sampler_state_3d)
            {
              return false;
            }

          if (!fgfx_material_lighting_supported_by_caps(
                  material,
                  &cmd->u.draw_mesh_material_transform.state, caps))
            {
              return false;
            }

          if (cmd->u.draw_mesh_material_transform.state.stencil.enabled ||
              cmd->u.draw_mesh_material_transform.state.depth_write ||
              cmd->u.draw_mesh_material_transform.state.depth_func !=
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
