//! NEMAP IP profile data shared by host tests and target integrations.
//! host 测试与目标集成共享的 NEMAP IP profile 数据。

use fgfx_core::{Blend, Caps, Format};

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct NemapFeatureFlags {
    bits: u32,
}

impl NemapFeatureFlags {
    pub const COMMAND_RING: Self = Self { bits: 1u32 << 0 };
    pub const CLIP2: Self = Self { bits: 1u32 << 1 };
    pub const TEX3: Self = Self { bits: 1u32 << 2 };
    pub const GP_FLAGS: Self = Self { bits: 1u32 << 3 };
    pub const BUS_ERROR_MASK: Self = Self { bits: 1u32 << 4 };
    pub const IMEM: Self = Self { bits: 1u32 << 5 };
    pub const ROP_BLENDER: Self = Self { bits: 1u32 << 6 };

    pub const STM32_BASE: Self = Self {
        bits: Self::COMMAND_RING.bits
            | Self::CLIP2.bits
            | Self::TEX3.bits
            | Self::BUS_ERROR_MASK.bits
            | Self::IMEM.bits
            | Self::ROP_BLENDER.bits,
    };

    pub const fn bits(self) -> u32 {
        self.bits
    }

    pub const fn contains(self, other: Self) -> bool {
        self.bits & other.bits == other.bits
    }

    pub const fn union(self, other: Self) -> Self {
        Self {
            bits: self.bits | other.bits,
        }
    }

    pub const fn without(self, other: Self) -> Self {
        Self {
            bits: self.bits & !other.bits,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct NemapIpProfile {
    pub name: &'static str,
    pub observed_idreg: u32,
    pub config: u32,
    pub configh: u32,
    pub feature_flags: NemapFeatureFlags,
    pub surface_formats: u32,
    pub texture_formats: u32,
    pub blend_modes: u32,
    pub command_alignment: u32,
    pub cache_line_size: u32,
}

impl NemapIpProfile {
    const STM32_SURFACE_FORMATS: u32 =
        Caps::format_bit(Format::Rgba8888) | Caps::format_bit(Format::Rgb565);
    const STM32_TEXTURE_FORMATS: u32 = Self::STM32_SURFACE_FORMATS | Caps::format_bit(Format::A8);
    const STM32_BLEND_MODES: u32 = Caps::blend_bit(Blend::Replace)
        | Caps::blend_bit(Blend::SrcOver)
        | Caps::blend_bit(Blend::Add);

    pub const fn generic_nemap() -> Self {
        Self {
            name: "fgfx-nemap-rust",
            observed_idreg: 0,
            config: 0,
            configh: 0,
            feature_flags: NemapFeatureFlags::STM32_BASE,
            surface_formats: Self::STM32_SURFACE_FORMATS,
            texture_formats: Self::STM32_TEXTURE_FORMATS,
            blend_modes: Self::STM32_BLEND_MODES,
            command_alignment: 16,
            cache_line_size: 32,
        }
    }

    pub const fn stm32h7rs() -> Self {
        Self {
            name: "fgfx-nemap-stm32h7rs",
            feature_flags: NemapFeatureFlags::STM32_BASE.union(NemapFeatureFlags::GP_FLAGS),
            ..Self::generic_nemap()
        }
    }

    pub const fn stm32u5() -> Self {
        Self {
            name: "fgfx-nemap-stm32u5",
            feature_flags: NemapFeatureFlags::STM32_BASE,
            ..Self::generic_nemap()
        }
    }

    pub const fn stm32n6() -> Self {
        Self {
            name: "fgfx-nemap-stm32n6",
            feature_flags: NemapFeatureFlags::STM32_BASE.union(NemapFeatureFlags::GP_FLAGS),
            ..Self::generic_nemap()
        }
    }

    pub fn to_caps(self) -> Caps {
        Caps {
            profile_2d: true,
            surface_formats: self.surface_formats,
            texture_formats: self.texture_formats,
            blend_modes: self.blend_modes,
            clip: true,
            clear: true,
            fill_rect: true,
            fill_rect_transform: true,
            stroke_rect: true,
            stroke_rect_transform: true,
            line_stroke_style: true,
            line_dash_stroke: true,
            rect_stroke_style: true,
            rect_dash_stroke: true,
            rounded_rect: true,
            corner_radii: true,
            rounded_rect_radii_stroke: true,
            rounded_rect_radii_dash_stroke: true,
            ellipse: true,
            ellipse_stroke_style: true,
            ellipse_dash_stroke: true,
            line: true,
            line_transform: true,
            blit: true,
            blit_scale: true,
            blit_affine: true,
            blit_transform: true,
            filter_nearest: true,
            filter_bilinear: true,
            mask: true,
            mask_transform: true,
            gradient: true,
            gradient_transform: true,
            opacity: true,
            texture_opacity: self.feature_flags.contains(NemapFeatureFlags::IMEM)
                && self.feature_flags.contains(NemapFeatureFlags::ROP_BLENDER),
            command_list: self.feature_flags.contains(NemapFeatureFlags::COMMAND_RING),
            ..Caps::default()
        }
    }
}
