/*
 * FGFX source note / FGFX 源码说明:
 * NEMAP profile-to-capability mapping; platform quirks stay outside planner.
 * NEMAP profile 到 capability 的映射；平台差异不进入 planner。
 */

#include "fgfx_nemap_internal.h"

#include "../../core/fgfx_internal.h"

#include <string.h>

fgfx_caps_t fgfx_nemap_caps_from_profile(
                            const fgfx_nemap_ip_profile_t *profile)
{
  fgfx_caps_t caps;
  uint32_t features;

  memset(&caps, 0, sizeof(caps));
  if (profile == NULL)
    {
      return caps;
    }

  features = profile->feature_flags;
  caps.profile_2d = true;
  caps.surface_formats = profile->surface_formats;
  caps.texture_formats = profile->texture_formats;
  caps.blend_modes = profile->blend_modes;
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.fill_rect_transform = true;
  caps.stroke_rect = true;
  caps.stroke_rect_transform = true;
  caps.line_stroke_style = true;
  caps.line_dash_stroke = true;
  caps.rect_stroke_style = true;
  caps.rect_dash_stroke = true;
  caps.rounded_rect = true;
  caps.corner_radii = true;
  caps.rounded_rect_radii_stroke = true;
  caps.rounded_rect_radii_dash_stroke = true;
  caps.ellipse = true;
  caps.ellipse_stroke_style = true;
  caps.ellipse_dash_stroke = true;
  caps.line = true;
  caps.line_transform = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.blit_transform = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.mask_transform = true;
  caps.gradient = true;
  caps.gradient_transform = true;
  caps.opacity = true;
  caps.texture_opacity =
    (features & (FGFX_NEMAP_FEATURE_IMEM |
                 FGFX_NEMAP_FEATURE_ROP_BLENDER)) ==
    (FGFX_NEMAP_FEATURE_IMEM | FGFX_NEMAP_FEATURE_ROP_BLENDER);
  caps.command_list =
    (features & FGFX_NEMAP_FEATURE_COMMAND_RING) != 0u;
  return caps;
}
