/*
 * FGFX source note / FGFX 源码说明:
 * Host/test NEMAP platform that never touches hardware.
 * host/test NEMAP 平台，不访问真实硬件。
 */

#include "fgfx_nemap_platform.h"

#include <stdint.h>

static fgfx_status_t null_reg_read(void *userdata, uint32_t offset,
                                   uint32_t *value)
{
  (void)userdata;
  (void)offset;
  if (value == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  *value = 0;
  return FGFX_OK;
}

static fgfx_status_t null_reg_write(void *userdata, uint32_t offset,
                                    uint32_t value)
{
  (void)userdata;
  (void)offset;
  (void)value;
  return FGFX_OK;
}

static fgfx_status_t null_ok(void *userdata)
{
  (void)userdata;
  return FGFX_OK;
}

static fgfx_status_t null_cache_clean(void *userdata, const void *ptr,
                                      size_t len)
{
  (void)userdata;
  (void)ptr;
  (void)len;
  return FGFX_OK;
}

static fgfx_status_t null_cache_invalidate(void *userdata, void *ptr,
                                           size_t len)
{
  (void)userdata;
  (void)ptr;
  (void)len;
  return FGFX_OK;
}

static fgfx_status_t null_addr_to_bus(void *userdata, const void *ptr,
                                      uintptr_t *bus_addr)
{
  (void)userdata;
  if (ptr == NULL || bus_addr == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  *bus_addr = (uintptr_t)ptr;
  return FGFX_OK;
}

static fgfx_status_t null_cmd_alloc(void *userdata, size_t bytes, void **cpu,
                                    uintptr_t *bus)
{
  (void)userdata;
  (void)bytes;
  if (cpu == NULL || bus == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  *cpu = NULL;
  *bus = 0;
  return FGFX_ERR_UNSUPPORTED;
}

static void null_cmd_free(void *userdata, void *cpu, size_t bytes)
{
  (void)userdata;
  (void)cpu;
  (void)bytes;
}

static fgfx_status_t null_submit(void *userdata, uintptr_t cmd_bus,
                                 size_t cmd_bytes)
{
  (void)userdata;
  (void)cmd_bus;
  (void)cmd_bytes;
  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t null_wait(void *userdata, uint32_t timeout_ms)
{
  (void)userdata;
  (void)timeout_ms;
  return FGFX_OK;
}

static const fgfx_nemap_platform_ops_t g_null_platform =
{
  NULL,
  null_reg_read,
  null_reg_write,
  null_ok,
  null_ok,
  null_cache_clean,
  null_cache_invalidate,
  null_addr_to_bus,
  null_cmd_alloc,
  null_cmd_free,
  null_submit,
  null_wait
};

const fgfx_nemap_platform_ops_t *fgfx_nemap_platform_null(void)
{
  return &g_null_platform;
}
