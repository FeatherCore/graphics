/*
 * FGFX source note / FGFX 源码说明:
 * Command-chain resource and state pressure accounting.
 * command chain 资源与状态压力统计。
 */

#include "fgfx_planner_chain_internal.h"

static bool fgfx_texture_reads_resource(const fgfx_texture_t *texture)
{
  if (texture == NULL)
    {
      return false;
    }

  return fgfx_texture_has_resource_identity(texture) ||
         fgfx_surface_has_resource_identity(texture->surface);
}

static bool fgfx_material_reads_resource(const fgfx_material_t *material)
{
  if (material == NULL)
    {
      return false;
    }

  return fgfx_material_has_resource_identity(material) ||
         fgfx_texture_reads_resource(material->texture);
}

static uint32_t fgfx_mesh_resource_bind_count(const fgfx_mesh_t *mesh)
{
  uint32_t count = 0;

  if (mesh == NULL)
    {
      return 0;
    }

  if (fgfx_mesh_has_resource_identity(mesh))
    {
      count++;
    }
  if (fgfx_vertex_buffer_has_resource_identity(&mesh->vertex_buffer))
    {
      count++;
    }
  if (mesh->index_buffer != NULL &&
      fgfx_index_buffer_has_resource_identity(mesh->index_buffer))
    {
      count++;
    }

  return count;
}

static uint32_t fgfx_vertex_array_resource_bind_count(
                                      const fgfx_vertex_array_t *array)
{
  if (array == NULL || array->index_buffer == NULL)
    {
      return 0;
    }

  return fgfx_index_buffer_has_resource_identity(array->index_buffer) ? 1u : 0u;
}

static uint32_t fgfx_command_resource_bind_count(const fgfx_command_t *cmd)
{
  uint32_t count = 0;

  if (cmd == NULL)
    {
      return 0;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
        return fgfx_surface_has_resource_identity(cmd->u.blit.src) ? 1u : 0u;
      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_surface_has_resource_identity(cmd->u.blit_affine.src) ?
               1u : 0u;
      case FGFX_CMD_MASK_BLEND:
        return fgfx_surface_has_resource_identity(cmd->u.mask_blend.mask) ?
               1u : 0u;

      case FGFX_CMD_DRAW_VERTICES:
        return fgfx_surface_has_resource_identity(
                 cmd->u.draw_vertices.texture) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH:
        count += fgfx_mesh_resource_bind_count(cmd->u.draw_mesh.mesh);
        if (fgfx_surface_has_resource_identity(cmd->u.draw_mesh.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return fgfx_material_reads_resource(
                 cmd->u.draw_vertices_material.material) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        count += fgfx_mesh_resource_bind_count(cmd->u.draw_mesh_material.mesh);
        if (fgfx_material_reads_resource(
              cmd->u.draw_mesh_material.material))
          {
            count++;
          }
        return count;

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return fgfx_surface_has_resource_identity(
                 cmd->u.draw_vertices_transform.texture) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        count += fgfx_mesh_resource_bind_count(
                   cmd->u.draw_mesh_transform.mesh);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_mesh_transform.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return fgfx_material_reads_resource(
                 cmd->u.draw_vertices_material_transform.material) ? 1u : 0u;
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        count += fgfx_mesh_resource_bind_count(
                   cmd->u.draw_mesh_material_transform.mesh);
        if (fgfx_material_reads_resource(
              cmd->u.draw_mesh_material_transform.material))
          {
            count++;
          }
        return count;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array.array);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_vertex_array.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_material.array);
        if (fgfx_material_reads_resource(
              cmd->u.draw_vertex_array_material.material))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_transform.array);
        if (fgfx_surface_has_resource_identity(
              cmd->u.draw_vertex_array_transform.texture))
          {
            count++;
          }
        return count;
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        count += fgfx_vertex_array_resource_bind_count(
                   cmd->u.draw_vertex_array_material_transform.array);
        if (fgfx_material_reads_resource(
              cmd->u.draw_vertex_array_material_transform.material))
          {
            count++;
          }
        return count;

      default:
        return 0;
    }
}

uint32_t fgfx_command_chain_resource_bind_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain)
{
  const fgfx_command_t *commands;
  uint32_t end;
  uint32_t count = 0;
  uint32_t i;

  if (list == NULL || chain == NULL || chain->op_count == 0)
    {
      return 0;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = chain->first_op + chain->op_count;
  for (i = chain->first_op; i < end; i++)
    {
      count += fgfx_command_resource_bind_count(&commands[i]);
    }

  return count;
}

uint32_t fgfx_command_chain_state_change_count(
                                      const fgfx_display_list_t *list,
                                      const fgfx_command_chain_t *chain)
{
  const fgfx_command_t *commands;
  uint32_t end;
  uint32_t count = 0;
  uint32_t i;

  if (list == NULL || chain == NULL || chain->op_count == 0)
    {
      return 0;
    }

  commands = (const fgfx_command_t *)list->commands;
  end = chain->first_op + chain->op_count;
  for (i = chain->first_op; i < end; i++)
    {
      if (fgfx_cmd_is_state(&commands[i]))
        {
          count++;
        }
    }

  return count;
}
