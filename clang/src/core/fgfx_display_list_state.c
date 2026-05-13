/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_internal.h"

static fgfx_status_t fgfx_dl_state_depth(const fgfx_display_list_t *list,
                                         size_t *depth)
{
  const fgfx_command_t *commands;
  size_t d = 0;
  size_t i;

  if (list == NULL || depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_PUSH_STATE)
        {
          if (d >= FGFX_STATE_STACK_MAX)
            {
              return FGFX_ERR_OVERFLOW;
            }
          d++;
        }
      else if (commands[i].kind == FGFX_CMD_POP_STATE)
        {
          if (d == 0)
            {
              return FGFX_ERR_INVALID;
            }
          d--;
        }
    }

  *depth = d;
  return FGFX_OK;
}

static fgfx_status_t fgfx_dl_layer_depth(const fgfx_display_list_t *list,
                                         size_t *depth)
{
  const fgfx_command_t *commands;
  size_t d = 0;
  size_t i;

  if (list == NULL || depth == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  commands = (const fgfx_command_t *)list->commands;
  for (i = 0; i < list->count; i++)
    {
      if (commands[i].kind == FGFX_CMD_BEGIN_LAYER)
        {
          if (d >= FGFX_LAYER_STACK_MAX)
            {
              return FGFX_ERR_OVERFLOW;
            }

          d++;
        }
      else if (commands[i].kind == FGFX_CMD_END_LAYER)
        {
          if (d == 0)
            {
              return FGFX_ERR_INVALID;
            }

          d--;
        }
    }

  *depth = d;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_push_state(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_state_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth >= FGFX_STATE_STACK_MAX)
    {
      return FGFX_ERR_OVERFLOW;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_PUSH_STATE);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_pop_state(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_state_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth == 0)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_POP_STATE);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_clip_rect(fgfx_display_list_t *list,
                                fgfx_rect_t rect)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_CLIP_RECT);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.clip_rect.rect = rect;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_set_transform(fgfx_display_list_t *list,
                                    fgfx_transform2d_t transform)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_SET_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.transform.transform = transform;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_concat_transform(fgfx_display_list_t *list,
                                       fgfx_transform2d_t transform)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_CONCAT_TRANSFORM);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.transform.transform = transform;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_reset_transform(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_RESET_TRANSFORM);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

fgfx_status_t fgfx_dl_set_opacity(fgfx_display_list_t *list,
                                  uint8_t opacity)
{
  fgfx_command_t *cmd = fgfx_dl_push(list, FGFX_CMD_SET_OPACITY);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.set_opacity.opacity = opacity;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_begin_layer(fgfx_display_list_t *list,
                                  fgfx_rect_t bounds,
                                  uint8_t opacity,
                                  fgfx_blend_t blend)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_layer_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth >= FGFX_LAYER_STACK_MAX)
    {
      return FGFX_ERR_OVERFLOW;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_BEGIN_LAYER);
  if (cmd == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  cmd->u.begin_layer.bounds = bounds;
  cmd->u.begin_layer.opacity = opacity;
  cmd->u.begin_layer.blend = blend;
  return FGFX_OK;
}

fgfx_status_t fgfx_dl_end_layer(fgfx_display_list_t *list)
{
  fgfx_command_t *cmd;
  size_t depth = 0;
  fgfx_status_t status = fgfx_dl_layer_depth(list, &depth);

  if (status != FGFX_OK)
    {
      return status;
    }

  if (depth == 0)
    {
      return FGFX_ERR_INVALID;
    }

  cmd = fgfx_dl_push(list, FGFX_CMD_END_LAYER);
  return cmd == NULL ? FGFX_ERR_NOMEM : FGFX_OK;
}

