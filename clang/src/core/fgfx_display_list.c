/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#include "fgfx_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool fgfx_command_allocation_size(size_t capacity, size_t *bytes)
{
  if (bytes == NULL)
    {
      return false;
    }

  /*
   * Display lists are public inputs; growth math must fail closed instead of
   * wrapping around and allocating a smaller command buffer.
   *
   * display list 是公共输入；扩容计算必须在溢出时失败，而不是回绕后分配更小
   * 的 command buffer。
   */
  if (capacity > SIZE_MAX / sizeof(fgfx_command_t))
    {
      return false;
    }

  *bytes = capacity * sizeof(fgfx_command_t);
  return true;
}

fgfx_status_t fgfx_display_list_init(fgfx_display_list_t *list,
                                     size_t initial_capacity)
{
  size_t bytes;

  if (list == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(list, 0, sizeof(*list));

  if (initial_capacity == 0)
    {
      return FGFX_OK;
    }

  if (!fgfx_command_allocation_size(initial_capacity, &bytes))
    {
      return FGFX_ERR_NOMEM;
    }

  list->commands = calloc(1u, bytes);
  if (list->commands == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  list->capacity = initial_capacity;
  return FGFX_OK;
}

void fgfx_display_list_deinit(fgfx_display_list_t *list)
{
  if (list == NULL)
    {
      return;
    }

  free(list->commands);
  memset(list, 0, sizeof(*list));
}

void fgfx_display_list_clear(fgfx_display_list_t *list)
{
  if (list != NULL)
    {
      list->count = 0;
    }
}

size_t fgfx_display_list_count(const fgfx_display_list_t *list)
{
  return list == NULL ? 0 : list->count;
}

fgfx_command_t *fgfx_dl_push(fgfx_display_list_t *list, fgfx_cmd_kind_t kind)
{
  fgfx_command_t *commands;
  size_t capacity;
  size_t bytes;
  fgfx_command_t *cmd;

  if (list == NULL)
    {
      return NULL;
    }

  if (list->count == list->capacity)
    {
      if (list->capacity > SIZE_MAX / 2u)
        {
          return NULL;
        }

      capacity = list->capacity == 0 ? 16 : list->capacity * 2;
      if (!fgfx_command_allocation_size(capacity, &bytes))
        {
          return NULL;
        }

      commands = realloc(list->commands, bytes);
      if (commands == NULL)
        {
          return NULL;
        }

      list->commands = commands;
      list->capacity = capacity;
    }

  commands = (fgfx_command_t *)list->commands;
  cmd = &commands[list->count++];
  memset(cmd, 0, sizeof(*cmd));
  cmd->kind = kind;
  return cmd;
}
