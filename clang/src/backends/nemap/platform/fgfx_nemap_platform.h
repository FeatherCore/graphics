/*
 * FGFX source note / FGFX 源码说明:
 * Private include for NEMAP platform integrations.
 * NEMAP 平台集成私有入口。
 */

#ifndef FGFX_NEMAP_PLATFORM_H
#define FGFX_NEMAP_PLATFORM_H

#include "../fgfx_nemap_internal.h"

static inline bool fgfx_nemap_platform_can_submit(
                               const fgfx_nemap_platform_ops_t *platform)
{
  return platform != NULL &&
         platform->cmd_alloc != NULL &&
         platform->cmd_free != NULL &&
         platform->submit != NULL;
}

#endif
