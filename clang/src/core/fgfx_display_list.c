#include "fgfx_internal.h"

#include <stdlib.h>
#include <string.h>

fgfx_status_t fgfx_display_list_init(fgfx_display_list_t *list,
                                     size_t initial_capacity)
{
  if (list == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(list, 0, sizeof(*list));

  if (initial_capacity == 0)
    {
      return FGFX_OK;
    }

  list->commands = calloc(initial_capacity, sizeof(fgfx_command_t));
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
  fgfx_command_t *cmd;

  if (list == NULL)
    {
      return NULL;
    }

  if (list->count == list->capacity)
    {
      capacity = list->capacity == 0 ? 16 : list->capacity * 2;
      commands = realloc(list->commands, capacity * sizeof(fgfx_command_t));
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

