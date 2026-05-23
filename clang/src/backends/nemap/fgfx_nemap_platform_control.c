/*
 * FGFX source note / FGFX 源码说明:
 * NEMAP IP-level platform control helpers.
 * NEMAP IP 级平台控制辅助实现。
 */

#include "platform/fgfx_nemap_platform.h"

static fgfx_status_t nemap_optional_call(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      fgfx_status_t (*fn)(void *))
{
  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return fn == NULL ? FGFX_OK : fn(platform->userdata);
}

static fgfx_status_t nemap_write_reg(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      uint32_t offset,
                                      uint32_t value)
{
  if (platform == NULL || platform->reg_write == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return platform->reg_write(platform->userdata, offset, value);
}

static fgfx_status_t nemap_read_reg(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      uint32_t offset,
                                      uint32_t *value)
{
  if (platform == NULL || platform->reg_read == NULL || value == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return platform->reg_read(platform->userdata, offset, value);
}

fgfx_status_t fgfx_nemap_platform_clear_status(
                                      const fgfx_nemap_platform_ops_t *platform)
{
  fgfx_status_t status;

  status = nemap_write_reg(platform, FGFX_NEMAP_REG_CMDSTATUS, 0u);
  if (status != FGFX_OK)
    {
      return status;
    }

  return nemap_write_reg(platform, FGFX_NEMAP_REG_STATUS, 0u);
}

fgfx_status_t fgfx_nemap_platform_disable_interrupts(
                                      const fgfx_nemap_platform_ops_t *platform)
{
  return nemap_write_reg(platform, FGFX_NEMAP_REG_INTERRUPT, 0u);
}

fgfx_status_t fgfx_nemap_platform_configure_bus_error_mask(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      uint32_t mask)
{
  if ((mask & ~FGFX_NEMAP_BUSERROR_MASK_ALL) != 0u)
    {
      return FGFX_ERR_INVALID;
    }

  return nemap_write_reg(platform, FGFX_NEMAP_REG_BUSERROR_MASK, mask);
}

fgfx_status_t fgfx_nemap_platform_read_system_interrupt(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      uint32_t *status)
{
  return nemap_read_reg(platform, FGFX_NEMAP_REG_SYS_INTERRUPT, status);
}

fgfx_status_t fgfx_nemap_platform_ack_system_interrupt(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      uint32_t *status)
{
  uint32_t value;
  fgfx_status_t rc;

  rc = fgfx_nemap_platform_read_system_interrupt(platform, &value);
  if (rc != FGFX_OK)
    {
      return rc;
    }

  rc = nemap_write_reg(platform, FGFX_NEMAP_REG_SYS_INTERRUPT, value);
  if (rc != FGFX_OK)
    {
      return rc;
    }

  if (status != NULL)
    {
      *status = value;
    }

  return FGFX_OK;
}

fgfx_status_t fgfx_nemap_platform_prepare(
                                      const fgfx_nemap_platform_ops_t *platform)
{
  fgfx_status_t status;

  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  status = nemap_optional_call(platform, platform->clock_enable);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = nemap_optional_call(platform, platform->reset);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_platform_clear_status(platform);
  if (status != FGFX_OK)
    {
      return status;
    }

  return fgfx_nemap_platform_disable_interrupts(platform);
}

fgfx_status_t fgfx_nemap_platform_submit_preflight(
                                      const fgfx_nemap_platform_ops_t *platform,
                                      const fgfx_nemap_ip_profile_t *profile)
{
  fgfx_status_t status;

  status = fgfx_nemap_platform_clear_status(platform);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_nemap_platform_disable_interrupts(platform);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (profile != NULL &&
      (profile->feature_flags & FGFX_NEMAP_FEATURE_BUS_ERROR_MASK) != 0u)
    {
      return fgfx_nemap_platform_configure_bus_error_mask(
        platform, FGFX_NEMAP_BUSERROR_MASK_ALL);
    }

  return FGFX_OK;
}
