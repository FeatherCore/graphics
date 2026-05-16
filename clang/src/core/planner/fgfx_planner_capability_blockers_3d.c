/*
 * FGFX source note / FGFX 源码说明:
 * 3D capability blocker attribution dispatch.
 * 3D capability blocker 归因分发。
 */

#include "fgfx_planner_capability_internal.h"

void fgfx_capability_rule_add_3d_blockers(fgfx_capability_rule_t *rule,
                                      const fgfx_command_t *cmd,
                                      const fgfx_caps_t *caps)
{
  if (rule == NULL || cmd == NULL || caps == NULL)
    {
      return;
    }

  if (!caps->profile_3d)
    {
      fgfx_capability_rule_add_blocker(
          rule, FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED);
    }

  switch (cmd->kind)
    {
      case FGFX_CMD_DRAW_VERTICES:
      case FGFX_CMD_DRAW_MESH:
      case FGFX_CMD_DRAW_VERTICES_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_TRANSFORM:
        fgfx_capability_rule_add_3d_basic_blockers(rule, cmd, caps);
        break;

      case FGFX_CMD_DRAW_VERTICES_MATERIAL:
      case FGFX_CMD_DRAW_MESH_MATERIAL:
      case FGFX_CMD_DRAW_VERTICES_MATERIAL_TRANSFORM:
      case FGFX_CMD_DRAW_MESH_MATERIAL_TRANSFORM:
        fgfx_capability_rule_add_3d_material_blockers(rule, cmd, caps);
        break;

      case FGFX_CMD_DRAW_VERTEX_ARRAY:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_TRANSFORM:
      case FGFX_CMD_DRAW_VERTEX_ARRAY_MATERIAL_TRANSFORM:
        fgfx_capability_rule_add_3d_vertex_blockers(rule, cmd, caps);
        break;

      default:
        break;
    }
}
