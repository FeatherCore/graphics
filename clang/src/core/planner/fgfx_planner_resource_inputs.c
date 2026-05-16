/*
 * FGFX source note / FGFX 源码说明:
 * Resource requirement command input collection.
 * resource requirement 命令输入收集。
 */

#include "fgfx_planner_resource_internal.h"

static uint32_t fgfx_command_chain_pass_for_op(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_command_chain_t *chain,
                                      uint32_t op_index)
{
  uint32_t end;
  uint32_t pass_index;

  if (plan == NULL || chain == NULL || plan->passes == NULL ||
      chain->pass_count == 0)
    {
      return chain != NULL ? chain->first_pass : 0u;
    }

  end = chain->first_pass + chain->pass_count;
  for (pass_index = chain->first_pass; pass_index < end; pass_index++)
    {
      const fgfx_render_pass_t *pass = &plan->passes->passes[pass_index];
      if (op_index >= pass->first_op &&
          op_index - pass->first_op < pass->op_count)
        {
          return pass_index;
        }
    }

  return chain->first_pass;
}

bool fgfx_resource_requirement_add_command_inputs(
                              fgfx_resource_requirement_manifest_t *manifest,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_command_chain_t *chain,
                              uint32_t chain_index,
                              uint32_t island_index,
                              uint32_t op_index,
                              const fgfx_command_t *cmd)
{
  uint32_t pass_index;
  uint32_t command_kind;

  if (cmd == NULL)
    {
      return true;
    }

  pass_index = fgfx_command_chain_pass_for_op(plan, chain, op_index);
  command_kind = (uint32_t)cmd->kind;
  switch (cmd->kind)
    {
      case FGFX_CMD_BLIT:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.blit.src);
      case FGFX_CMD_BLIT_AFFINE:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.blit_affine.src);
      case FGFX_CMD_MASK_BLEND:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.mask_blend.mask);

      case FGFX_CMD_DRAW_VERTICES:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertices.texture);
      case FGFX_CMD_DRAW_MESH:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh.mesh) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh.texture);
      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
        return fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_material.material);
      case FGFX_CMD_DRAW_MESH_MATERIAL:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh_material.mesh) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material.material);

      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
        return fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_transform.texture);
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_mesh_transform.mesh) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_transform.texture);
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertices_material_transform.material);
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_mesh(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material_transform.mesh) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_mesh_material_transform.material);

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertex_array.array) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind, cmd->u.draw_vertex_array.texture);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material.array) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material.material);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_transform.array) &&
               fgfx_resource_requirement_add_surface(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_transform.texture);
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return fgfx_resource_requirement_add_vertex_array(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material_transform.array) &&
               fgfx_resource_requirement_add_material(
                 manifest, chain_index, island_index, chain, pass_index,
                 op_index, command_kind,
                 cmd->u.draw_vertex_array_material_transform.material);

      default:
        return true;
    }
}
