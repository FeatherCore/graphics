/*
 * FGFX source note / FGFX 源码说明:
 * Shared STM32 GPU2D/NEMAP profile helpers.
 * STM32 GPU2D/NEMAP profile 共享辅助定义。
 */

#ifndef FGFX_NEMAP_STM32_COMMON_H
#define FGFX_NEMAP_STM32_COMMON_H

#include "../../fgfx_nemap_internal.h"

#define FGFX_NEMAP_STM32_FEATURES_BASE \
  (FGFX_NEMAP_FEATURE_COMMAND_RING | \
   FGFX_NEMAP_FEATURE_CLIP2 | \
   FGFX_NEMAP_FEATURE_TEX3 | \
   FGFX_NEMAP_FEATURE_BUS_ERROR_MASK | \
   FGFX_NEMAP_FEATURE_IMEM | \
   FGFX_NEMAP_FEATURE_ROP_BLENDER)

#define FGFX_NEMAP_STM32_SURFACE_FORMATS \
  ((1u << FGFX_FORMAT_RGBA8888) | \
   (1u << FGFX_FORMAT_RGB565))

#define FGFX_NEMAP_STM32_TEXTURE_FORMATS \
  (FGFX_NEMAP_STM32_SURFACE_FORMATS | \
   (1u << FGFX_FORMAT_A8))

#define FGFX_NEMAP_STM32_BLEND_MODES \
  ((1u << FGFX_BLEND_REPLACE) | \
   (1u << FGFX_BLEND_SRC_OVER) | \
   (1u << FGFX_BLEND_ADD))

uint32_t fgfx_nemap_stm32_common_features(bool gp_flags);
uint32_t fgfx_nemap_stm32_common_surface_formats(void);
uint32_t fgfx_nemap_stm32_common_texture_formats(void);
uint32_t fgfx_nemap_stm32_common_blend_modes(void);

#endif
