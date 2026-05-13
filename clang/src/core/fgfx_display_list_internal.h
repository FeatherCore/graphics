/*
 * FGFX source note / FGFX 源码说明:
 * Core FGFX planning/resource implementation shared by all backends.
 * 所有后端共享的 FGFX 核心计划与资源实现。
 * Keep comments focused on invariants; keep behavior changes covered by tests.
 * 注释聚焦不变量；行为变更必须由测试覆盖。
 */

#ifndef FGFX_DISPLAY_LIST_INTERNAL_H
#define FGFX_DISPLAY_LIST_INTERNAL_H

#include "fgfx_internal.h"

void fgfx_transform3d_compose_mvp(const fgfx_transform3d_t *transform,
                                  float out[16]);
fgfx_status_t fgfx_prepare_transform_for_material(
                                      fgfx_transform3d_t *out,
                                      const fgfx_transform3d_t *transform,
                                      const fgfx_material_t *material);

#endif
