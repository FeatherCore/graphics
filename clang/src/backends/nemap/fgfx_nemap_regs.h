/*
 * FGFX source note / FGFX 源码说明:
 * NEMAP register-word helpers backed by the manually reviewed reference docs.
 * NEMAP register-word 辅助函数，基于人工复核过的 reference 文档。
 */

#ifndef FGFX_NEMAP_REGS_H
#define FGFX_NEMAP_REGS_H

#include "fgfx_nemap_internal.h"

static inline uint32_t fgfx_nemap_reg_offset(uint32_t reg_word)
{
  return reg_word & FGFX_NEMAP_REG_OFFSET_MASK;
}

static inline uint32_t fgfx_nemap_reg_with_hold(uint32_t reg)
{
  return (reg & FGFX_NEMAP_REG_OFFSET_MASK) | FGFX_NEMAP_HOLDCMD;
}

static inline bool fgfx_nemap_reg_has_hold(uint32_t reg_word)
{
  return (reg_word & FGFX_NEMAP_HOLDCMD) == FGFX_NEMAP_HOLDCMD;
}

#endif
