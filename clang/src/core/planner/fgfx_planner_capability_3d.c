/*
 * FGFX source note / FGFX 源码说明:
 * Backend-neutral 3D command capability dispatch.
 * backend-neutral 3D 命令 capability 分发。
 */

#include "fgfx_planner_capability_internal.h"

bool fgfx_command_3d_supported_by_caps(const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (cmd == NULL || caps == NULL)
    {
      return false;
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        return fgfx_command_3d_basic_supported_by_caps(cmd, caps);

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        return fgfx_command_3d_material_supported_by_caps(cmd, caps);

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        return fgfx_command_3d_vertex_supported_by_caps(cmd, caps);

      default:
        return false;
    }
}
