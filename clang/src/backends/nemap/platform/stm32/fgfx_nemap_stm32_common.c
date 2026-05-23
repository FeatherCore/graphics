/*
 * FGFX source note / FGFX 源码说明:
 * Shared STM32 GPU2D/NEMAP profile helpers.
 * STM32 GPU2D/NEMAP profile 共享辅助实现。
 */

#include "fgfx_nemap_stm32_common.h"

#include <stdint.h>
#include <string.h>

static fgfx_nemap_stm32_platform_t *stm32_platform(void *userdata)
{
  return (fgfx_nemap_stm32_platform_t *)userdata;
}

static bool stm32_valid_reg_offset(uint32_t offset)
{
  return (offset & 3u) == 0u && offset <= FGFX_NEMAP_REG_OFFSET_MASK;
}

static fgfx_status_t stm32_reg_read(void *userdata, uint32_t offset,
                                    uint32_t *value)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  if (platform == NULL || platform->config.regs == NULL ||
      value == NULL || !stm32_valid_reg_offset(offset))
    {
      return FGFX_ERR_INVALID;
    }

  *value = platform->config.regs[offset / sizeof(uint32_t)];
  return FGFX_OK;
}

static fgfx_status_t stm32_reg_write(void *userdata, uint32_t offset,
                                     uint32_t value)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  if (platform == NULL || platform->config.regs == NULL ||
      !stm32_valid_reg_offset(offset))
    {
      return FGFX_ERR_INVALID;
    }

  platform->config.regs[offset / sizeof(uint32_t)] = value;
  return FGFX_OK;
}

static fgfx_status_t stm32_optional_ok(fgfx_status_t (*fn)(void *),
                                       void *userdata)
{
  return fn == NULL ? FGFX_OK : fn(userdata);
}

static fgfx_status_t stm32_clock_enable(void *userdata)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  return platform == NULL ? FGFX_ERR_INVALID :
    stm32_optional_ok(platform->config.clock_enable,
                      platform->config.userdata);
}

static fgfx_status_t stm32_reset(void *userdata)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  return platform == NULL ? FGFX_ERR_INVALID :
    stm32_optional_ok(platform->config.reset, platform->config.userdata);
}

static fgfx_status_t stm32_cache_clean(void *userdata, const void *ptr,
                                       size_t len)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return platform->config.cache_clean == NULL ? FGFX_OK :
    platform->config.cache_clean(platform->config.userdata, ptr, len);
}

static fgfx_status_t stm32_cache_invalidate(void *userdata, void *ptr,
                                            size_t len)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return platform->config.cache_invalidate == NULL ? FGFX_OK :
    platform->config.cache_invalidate(platform->config.userdata, ptr, len);
}

static bool stm32_translate_range(const fgfx_nemap_memory_range_t *range,
                                  const void *ptr,
                                  uintptr_t *bus_addr)
{
  uintptr_t base;
  uintptr_t addr;
  uintptr_t delta;

  if (range == NULL || range->cpu_base == NULL ||
      range->bytes == 0u || ptr == NULL || bus_addr == NULL)
    {
      return false;
    }

  base = (uintptr_t)range->cpu_base;
  addr = (uintptr_t)ptr;
  if (addr < base)
    {
      return false;
    }

  delta = addr - base;
  if (delta >= range->bytes)
    {
      return false;
    }

  *bus_addr = range->bus_base + delta;
  return true;
}

static fgfx_status_t stm32_addr_to_bus(void *userdata, const void *ptr,
                                       uintptr_t *bus_addr)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  size_t i;

  if (platform == NULL || ptr == NULL || bus_addr == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (stm32_translate_range(&(fgfx_nemap_memory_range_t)
      {
        platform->config.cmd_cpu,
        platform->config.cmd_bus,
        platform->config.cmd_bytes
      }, ptr, bus_addr))
    {
      return FGFX_OK;
    }

  for (i = 0u; i < platform->config.memory_range_count; i++)
    {
      if (stm32_translate_range(&platform->config.memory_ranges[i],
                                ptr, bus_addr))
        {
          return FGFX_OK;
        }
    }

  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t stm32_align_size(size_t bytes, size_t alignment,
                                      size_t *aligned)
{
  size_t rem;

  if (aligned == NULL || alignment == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  rem = bytes % alignment;
  if (rem == 0u)
    {
      *aligned = bytes;
      return FGFX_OK;
    }

  if (bytes > SIZE_MAX - (alignment - rem))
    {
      return FGFX_ERR_OVERFLOW;
    }

  *aligned = bytes + (alignment - rem);
  return FGFX_OK;
}

static fgfx_status_t stm32_cmd_alloc(void *userdata, size_t bytes, void **cpu,
                                     uintptr_t *bus)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  size_t alignment;
  size_t aligned;
  fgfx_status_t status;

  if (platform == NULL || cpu == NULL || bus == NULL || bytes == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  if (platform->config.cmd_cpu == NULL || platform->config.cmd_bytes == 0u)
    {
      return FGFX_ERR_UNSUPPORTED;
    }

  if (platform->cmd_in_use)
    {
      return FGFX_ERR_OVERFLOW;
    }

  alignment = platform->config.command_alignment == 0u ?
    16u : platform->config.command_alignment;
  status = stm32_align_size(bytes, alignment, &aligned);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (aligned > platform->config.cmd_bytes)
    {
      return FGFX_ERR_OVERFLOW;
    }

  platform->cmd_in_use = true;
  platform->cmd_alloc_bytes = aligned;
  *cpu = platform->config.cmd_cpu;
  *bus = platform->config.cmd_bus;
  return FGFX_OK;
}

static void stm32_cmd_free(void *userdata, void *cpu, size_t bytes)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  (void)bytes;
  if (platform == NULL)
    {
      return;
    }

  if (cpu == platform->config.cmd_cpu || cpu == NULL)
    {
      platform->cmd_in_use = false;
      platform->cmd_alloc_bytes = 0u;
    }
}

static bool stm32_ring_configured(const fgfx_nemap_stm32_platform_t *platform)
{
  return platform != NULL && platform->config.ring_cpu != NULL &&
         platform->config.ring_bytes != 0u;
}

static fgfx_status_t stm32_ring_layout(
                                      fgfx_nemap_stm32_platform_t *platform,
                                      size_t *word_count,
                                      size_t *tail_words)
{
  uint32_t high;

  if (!stm32_ring_configured(platform) ||
      word_count == NULL || tail_words == NULL ||
      (platform->config.ring_bytes & (sizeof(uint32_t) - 1u)) != 0u)
    {
      return FGFX_ERR_INVALID;
    }

  *word_count = platform->config.ring_bytes / sizeof(uint32_t);
  high = (uint32_t)(((uint64_t)platform->config.ring_bus) >> 32);
  *tail_words = high == 0u ? 4u : 6u;
  return *word_count > *tail_words ? FGFX_OK : FGFX_ERR_OVERFLOW;
}

static void stm32_ring_write_word(fgfx_nemap_stm32_platform_t *platform,
                                  size_t index,
                                  uint32_t value)
{
  uint32_t *ring_words = (uint32_t *)platform->config.ring_cpu;
  ring_words[index] = value;
}

static fgfx_status_t stm32_ring_single_write(
                                      fgfx_nemap_stm32_platform_t *platform,
                                      uint32_t value)
{
  if (platform == NULL || !platform->ring_ready ||
      platform->ring_limit_words == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  stm32_ring_write_word(platform, platform->ring_offset_words, value);
  platform->ring_offset_words++;
  if (platform->ring_offset_words >= platform->ring_limit_words)
    {
      platform->ring_offset_words = 0u;
    }

  return FGFX_OK;
}

static fgfx_status_t stm32_ring_pad_to_start(
                                      fgfx_nemap_stm32_platform_t *platform)
{
  fgfx_status_t status;

  while (platform->ring_offset_words != 0u)
    {
      status = stm32_ring_single_write(platform, FGFX_NEMAP_CL_NOP);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

static fgfx_status_t stm32_ring_pad_to_submit_alignment(
                                      fgfx_nemap_stm32_platform_t *platform)
{
  fgfx_status_t status;

  while ((platform->ring_offset_words % 4u) != 0u)
    {
      status = stm32_ring_single_write(platform, FGFX_NEMAP_CL_NOP);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return FGFX_OK;
}

static fgfx_status_t stm32_ring_update_stop(
                                      fgfx_nemap_stm32_platform_t *platform)
{
  uintptr_t stop_bus;
  uint32_t high;
  fgfx_status_t status;

  status = stm32_cache_clean(platform->ops.userdata,
                             platform->config.ring_cpu,
                             platform->config.ring_bytes);
  if (status != FGFX_OK)
    {
      return status;
    }

  stop_bus = platform->config.ring_bus +
             platform->ring_offset_words * sizeof(uint32_t);
  high = (uint32_t)(((uint64_t)stop_bus) >> 32);
  if (high != 0u)
    {
      status = stm32_reg_write(platform->ops.userdata,
                               FGFX_NEMAP_REG_CMDRINGSTOP_H, high);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  return stm32_reg_write(platform->ops.userdata, FGFX_NEMAP_REG_CMDRINGSTOP,
                         ((uint32_t)stop_bus) |
                         FGFX_NEMAP_RINGSTOP_ENABLE);
}

static fgfx_status_t stm32_ring_init(
                                      fgfx_nemap_stm32_platform_t *platform)
{
  size_t word_count;
  size_t tail_words;
  size_t tail_index;
  uint32_t high;
  fgfx_status_t status;

  status = stm32_ring_layout(platform, &word_count, &tail_words);
  if (status != FGFX_OK)
    {
      return status;
    }

  memset(platform->config.ring_cpu, 0, platform->config.ring_bytes);
  platform->ring_limit_words = word_count - tail_words;
  platform->ring_offset_words = 0u;
  platform->last_submission_id = 0u;
  tail_index = platform->ring_limit_words;
  high = (uint32_t)(((uint64_t)platform->config.ring_bus) >> 32);
  if (high != 0u)
    {
      stm32_ring_write_word(platform, tail_index++,
                            FGFX_NEMAP_HOLDCMD |
                            FGFX_NEMAP_REG_CMDADDR_H);
      stm32_ring_write_word(platform, tail_index++, high);
    }

  stm32_ring_write_word(platform, tail_index++,
                        FGFX_NEMAP_HOLDCMD |
                        FGFX_NEMAP_REG_CMDADDR);
  stm32_ring_write_word(platform, tail_index++,
                        (uint32_t)platform->config.ring_bus);
  stm32_ring_write_word(platform, tail_index++,
                        FGFX_NEMAP_HOLDCMD |
                        FGFX_NEMAP_REG_CMDSIZE);
  stm32_ring_write_word(platform, tail_index++,
                        (uint32_t)platform->config.ring_bytes);
  platform->ring_ready = true;

  status = stm32_cache_clean(platform->ops.userdata,
                             platform->config.ring_cpu,
                             platform->config.ring_bytes);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_reg_write(platform->ops.userdata, FGFX_NEMAP_REG_CLID, 0u);
  if (status != FGFX_OK)
    {
      return status;
    }

  high = (uint32_t)(((uint64_t)platform->config.ring_bus) >> 32);
  if (high != 0u)
    {
      status = stm32_reg_write(platform->ops.userdata,
                               FGFX_NEMAP_REG_CMDRINGSTOP_H, high);
      if (status != FGFX_OK)
        {
          return status;
        }

      status = stm32_reg_write(platform->ops.userdata,
                               FGFX_NEMAP_REG_CMDADDR_H, high);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  status = stm32_reg_write(platform->ops.userdata,
                           FGFX_NEMAP_REG_CMDRINGSTOP,
                           ((uint32_t)platform->config.ring_bus) |
                           FGFX_NEMAP_RINGSTOP_NOTRIGGER |
                           FGFX_NEMAP_RINGSTOP_ENABLE);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_reg_write(platform->ops.userdata, FGFX_NEMAP_REG_CMDADDR,
                           (uint32_t)platform->config.ring_bus);
  if (status != FGFX_OK)
    {
      return status;
    }

  return stm32_reg_write(platform->ops.userdata, FGFX_NEMAP_REG_CMDSIZE,
                         (uint32_t)platform->config.ring_bytes);
}

static fgfx_status_t stm32_ring_submit(
                                      fgfx_nemap_stm32_platform_t *platform,
                                      uintptr_t cmd_bus,
                                      size_t cmd_bytes)
{
  size_t needed_words;
  uint32_t high;
  fgfx_status_t status;

  if (platform == NULL || !platform->ring_ready)
    {
      return FGFX_ERR_INVALID;
    }

  high = (uint32_t)(((uint64_t)cmd_bus) >> 32);
  needed_words = high == 0u ? 4u : 6u;
  if (needed_words >= platform->ring_limit_words)
    {
      return FGFX_ERR_OVERFLOW;
    }

  if (platform->ring_offset_words + needed_words >=
      platform->ring_limit_words)
    {
      status = stm32_ring_pad_to_start(platform);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  status = stm32_ring_pad_to_submit_alignment(platform);
  if (status != FGFX_OK)
    {
      return status;
    }

  if (high != 0u)
    {
      status = stm32_ring_single_write(platform,
                                       FGFX_NEMAP_REG_CMDADDR_H);
      if (status != FGFX_OK)
        {
          return status;
        }

      status = stm32_ring_single_write(platform, high);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  status = stm32_ring_single_write(platform, FGFX_NEMAP_REG_CMDADDR);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_ring_single_write(platform, (uint32_t)cmd_bus);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_ring_single_write(platform,
                                   FGFX_NEMAP_REG_CMDSIZE |
                                   FGFX_NEMAP_CL_PUSH);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_ring_single_write(platform, (uint32_t)cmd_bytes);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = stm32_ring_update_stop(platform);
  if (status != FGFX_OK)
    {
      return status;
    }

  platform->last_submission_id++;
  if (platform->last_submission_id > FGFX_NEMAP_SUBMISSION_ID_MASK)
    {
      platform->last_submission_id = 0u;
    }

  return FGFX_OK;
}

static fgfx_status_t stm32_submit(void *userdata, uintptr_t cmd_bus,
                                  size_t cmd_bytes)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  fgfx_status_t status;
  uint32_t high;

  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  if (cmd_bytes == 0u || (cmd_bytes & (sizeof(uint32_t) - 1u)) != 0u)
    {
      return FGFX_ERR_INVALID;
    }

  if (platform->ring_ready)
    {
      return stm32_ring_submit(platform, cmd_bus, cmd_bytes);
    }

  high = (uint32_t)(((uint64_t)cmd_bus) >> 32);
  if (high != 0u)
    {
      status = stm32_reg_write(userdata, FGFX_NEMAP_REG_CMDADDR_H, high);
      if (status != FGFX_OK)
        {
          return status;
        }
    }

  status = stm32_reg_write(userdata, FGFX_NEMAP_REG_CMDADDR,
                           (uint32_t)cmd_bus);
  if (status != FGFX_OK)
    {
      return status;
    }

  return stm32_reg_write(userdata, FGFX_NEMAP_REG_CMDSIZE,
                         (uint32_t)(cmd_bytes / sizeof(uint32_t)));
}

static fgfx_status_t stm32_wait(void *userdata, uint32_t timeout_ms)
{
  fgfx_nemap_stm32_platform_t *platform = stm32_platform(userdata);
  if (platform == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  return platform->config.wait == NULL ? FGFX_ERR_UNSUPPORTED :
    platform->config.wait(platform->config.userdata, timeout_ms);
}

uint32_t fgfx_nemap_stm32_common_features(bool gp_flags)
{
  uint32_t features = FGFX_NEMAP_STM32_FEATURES_BASE;
  if (gp_flags)
    {
      features |= FGFX_NEMAP_FEATURE_GP_FLAGS;
    }

  return features;
}

uint32_t fgfx_nemap_stm32_common_surface_formats(void)
{
  return FGFX_NEMAP_STM32_SURFACE_FORMATS;
}

uint32_t fgfx_nemap_stm32_common_texture_formats(void)
{
  return FGFX_NEMAP_STM32_TEXTURE_FORMATS;
}

uint32_t fgfx_nemap_stm32_common_blend_modes(void)
{
  return FGFX_NEMAP_STM32_BLEND_MODES;
}

fgfx_status_t fgfx_nemap_stm32_platform_init(
                            fgfx_nemap_stm32_platform_t *platform,
                            const fgfx_nemap_stm32_platform_config_t *config)
{
  if (platform == NULL || config == NULL || config->regs == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(platform, 0, sizeof(*platform));
  platform->config = *config;
  platform->ops.userdata = platform;
  platform->ops.reg_read = stm32_reg_read;
  platform->ops.reg_write = stm32_reg_write;
  platform->ops.clock_enable = stm32_clock_enable;
  platform->ops.reset = stm32_reset;
  platform->ops.cache_clean = stm32_cache_clean;
  platform->ops.cache_invalidate = stm32_cache_invalidate;
  platform->ops.addr_to_bus = stm32_addr_to_bus;
  platform->ops.cmd_alloc = stm32_cmd_alloc;
  platform->ops.cmd_free = stm32_cmd_free;
  platform->ops.submit = stm32_submit;
  platform->ops.wait = stm32_wait;
  if (stm32_ring_configured(platform))
    {
      return stm32_ring_init(platform);
    }

  return FGFX_OK;
}

const fgfx_nemap_platform_ops_t *fgfx_nemap_stm32_platform_ops(
                            fgfx_nemap_stm32_platform_t *platform)
{
  return platform == NULL ? NULL : &platform->ops;
}

fgfx_status_t fgfx_nemap_stm32_platform_probe(
                            fgfx_nemap_stm32_platform_t *platform,
                            const fgfx_nemap_ip_profile_t *base_profile,
                            fgfx_nemap_ip_profile_t *out_profile)
{
  fgfx_status_t status;

  if (platform == NULL || base_profile == NULL || out_profile == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  *out_profile = *base_profile;
  status = platform->ops.reg_read(platform->ops.userdata,
                                  FGFX_NEMAP_REG_IDREG,
                                  &out_profile->observed_idreg);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = platform->ops.reg_read(platform->ops.userdata,
                                  FGFX_NEMAP_REG_CONFIG,
                                  &out_profile->config);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = platform->ops.reg_read(platform->ops.userdata,
                                  FGFX_NEMAP_REG_CONFIGH,
                                  &out_profile->configh);
  if (status != FGFX_OK)
    {
      return status;
    }

  out_profile->feature_flags &= ~FGFX_NEMAP_FEATURE_GP_FLAGS;
  if ((out_profile->configh & FGFX_NEMAP_CONFIGH_GP_FLAGS) != 0u)
    {
      out_profile->feature_flags |= FGFX_NEMAP_FEATURE_GP_FLAGS;
    }

  return FGFX_OK;
}
