/*
 * FGFX source note / FGFX 源码说明:
 * STM32H7RS GPU2D profile for the NEMAP backend.
 * NEMAP 后端的 STM32H7RS GPU2D profile。
 */

#include "fgfx_nemap_stm32_common.h"

const fgfx_nemap_ip_profile_t *fgfx_nemap_profile_stm32h7rs(void)
{
  static const fgfx_nemap_ip_profile_t profile =
  {
    "fgfx-nemap-stm32h7rs",
    0,
    0,
    0,
    FGFX_NEMAP_STM32_FEATURES_BASE | FGFX_NEMAP_FEATURE_GP_FLAGS,
    FGFX_NEMAP_STM32_SURFACE_FORMATS,
    FGFX_NEMAP_STM32_TEXTURE_FORMATS,
    FGFX_NEMAP_STM32_BLEND_MODES,
    16,
    32
  };

  return &profile;
}
