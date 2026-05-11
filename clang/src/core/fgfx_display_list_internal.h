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
