//! NEMAP register offsets proven from the reviewed reference material.
//! 基于已复核 reference 材料确认的 NEMAP register offset。

use fgfx_core::{Blend, Color, FgfxResult, Filter, Format};

pub const REG_OFFSET_MASK: u32 = 0x0000_0fff;
pub const HOLDCMD: u32 = 0xff00_0000;
pub const REG_TEX0_BASE: u32 = 0x000;
pub const REG_TEX0_FSTRIDE: u32 = 0x004;
pub const REG_TEX0_RESXY: u32 = 0x008;
pub const REG_TEX0_COLOR: u32 = 0x00c;
pub const REG_TEX1_BASE: u32 = 0x010;
pub const REG_TEX1_FSTRIDE: u32 = 0x014;
pub const REG_TEX1_RESXY: u32 = 0x018;
pub const REG_TEX1_COLOR: u32 = 0x01c;
pub const REG_TEX2_BASE: u32 = 0x020;
pub const REG_TEX2_FSTRIDE: u32 = 0x024;
pub const REG_TEX2_RESXY: u32 = 0x028;
pub const REG_TEX2_COLOR: u32 = 0x02c;
pub const REG_TEX3_BASE: u32 = 0x030;
pub const REG_TEX3_FSTRIDE: u32 = 0x034;
pub const REG_TEX3_RESXY: u32 = 0x038;
pub const REG_TEX3_COLOR: u32 = 0x03c;
pub const REG_CMDSTATUS: u32 = 0x0e8;
pub const REG_CMDRINGSTOP: u32 = 0x0ec;
pub const REG_CMDADDR: u32 = 0x0f0;
pub const REG_CMDSIZE: u32 = 0x0f4;
pub const REG_INTERRUPT: u32 = 0x0f8;
pub const REG_STATUS: u32 = 0x0fc;
pub const REG_IMEM_ADDR: u32 = 0x0c4;
pub const REG_IMEM_DATA_LOW: u32 = 0x0c8;
pub const REG_IMEM_DATA_HIGH: u32 = 0x0cc;
pub const REG_DRAW_CMD_NOHOLD: u32 = 0x100;
pub const REG_DRAW_STARTXY: u32 = 0x104;
pub const REG_DRAW_ENDXY: u32 = 0x108;
pub const REG_CLIPMIN: u32 = 0x110;
pub const REG_CLIPMAX: u32 = 0x114;
pub const REG_MATMULT: u32 = 0x118;
pub const REG_CODEPTR: u32 = 0x11c;
pub const REG_DRAW_PT0_X: u32 = 0x120;
pub const REG_DRAW_PT0_Y: u32 = 0x124;
pub const REG_DRAW_COLOR: u32 = 0x12c;
pub const REG_DRAW_PT1_X: u32 = 0x130;
pub const REG_DRAW_PT1_Y: u32 = 0x134;
pub const REG_DRAW_PT2_X: u32 = 0x140;
pub const REG_DRAW_PT2_Y: u32 = 0x144;
pub const REG_CLID: u32 = 0x148;
pub const REG_DRAW_PT3_X: u32 = 0x150;
pub const REG_DRAW_PT3_Y: u32 = 0x154;
pub const REG_CLIPMIN1: u32 = 0x158;
pub const REG_CLIPMAX1: u32 = 0x15c;
pub const REG_MM00: u32 = 0x160;
pub const REG_MM01: u32 = 0x164;
pub const REG_MM02: u32 = 0x168;
pub const REG_MM10: u32 = 0x16c;
pub const REG_MM11: u32 = 0x170;
pub const REG_MM12: u32 = 0x174;
pub const REG_MM20: u32 = 0x178;
pub const REG_MM21: u32 = 0x17c;
pub const REG_MM22: u32 = 0x180;
pub const REG_RED_DX: u32 = 0x1a0;
pub const REG_RED_DY: u32 = 0x1a4;
pub const REG_GRE_DX: u32 = 0x1a8;
pub const REG_GRE_DY: u32 = 0x1ac;
pub const REG_BLU_DX: u32 = 0x1b0;
pub const REG_BLU_DY: u32 = 0x1b4;
pub const REG_ALF_DX: u32 = 0x1b8;
pub const REG_ALF_DY: u32 = 0x1bc;
pub const REG_RED_INIT: u32 = 0x1c0;
pub const REG_GRE_INIT: u32 = 0x1c4;
pub const REG_BLU_INIT: u32 = 0x1c8;
pub const REG_ALF_INIT: u32 = 0x1cc;
pub const REG_ROPBLENDER_BLEND_MODE: u32 = 0x1d0;
pub const REG_ROPBLENDER_DST_CKEY: u32 = 0x1d4;
pub const REG_ROPBLENDER_CONST_COLOR: u32 = 0x1d8;
pub const REG_ZFUNC: u32 = 0x1e0;
pub const REG_IDREG: u32 = 0x1ec;
pub const REG_CONFIG: u32 = 0x1f0;
pub const REG_CONFIGH: u32 = 0x1f4;
pub const CONFIGH_GP_FLAGS: u32 = 0x0000_0080;
pub const REG_C0: u32 = 0x200;
pub const REG_C1: u32 = 0x204;
pub const REG_C2: u32 = 0x208;
pub const REG_C3: u32 = 0x20c;
pub const REG_TEX0_BASE_L: u32 = 0x800;
pub const REG_TEX0_BASE_H: u32 = 0x804;
pub const REG_TEX1_BASE_L: u32 = 0x808;
pub const REG_TEX1_BASE_H: u32 = 0x80c;
pub const REG_TEX2_BASE_L: u32 = 0x810;
pub const REG_TEX2_BASE_H: u32 = 0x814;
pub const REG_TEX3_BASE_L: u32 = 0x818;
pub const REG_TEX3_BASE_H: u32 = 0x81c;
pub const REG_CMDRINGSTOP_L: u32 = 0x840;
pub const REG_CMDRINGSTOP_H: u32 = 0x844;
pub const REG_CMDADDR_L: u32 = 0x848;
pub const REG_CMDADDR_H: u32 = 0x84c;
pub const REG_GP_FLAGS: u32 = 0xff4;
pub const REG_SYS_INTERRUPT: u32 = 0xff8;
pub const REG_BUSERROR_MASK: u32 = 0xffc;
pub const BUSERROR_MASK_ALL: u32 = 0x0000_007e;
pub const INTERRUPT_CL_COMPLETE: u32 = 0x0000_0001;
pub const RINGSTOP_NOTRIGGER: u32 = 0x0000_0002;
pub const RINGSTOP_ENABLE: u32 = 0x0000_0004;
pub const CL_NOP: u32 = 0x0001_0000;
pub const CL_PUSH: u32 = 0x0002_0000;
pub const SUBMISSION_ID_MASK: u32 = 0x00ff_ffff;

pub const FORMAT_RGBX8888: u32 = 0x00;
pub const FORMAT_RGBA8888: u32 = 0x01;
pub const FORMAT_XRGB8888: u32 = 0x02;
pub const FORMAT_ARGB8888: u32 = 0x03;
pub const FORMAT_RGB565: u32 = 0x04;
pub const FORMAT_A8: u32 = 0x08;
pub const FORMAT_L8: u32 = 0x09;
pub const FORMAT_MASK: u32 = 0x7f;
pub const FORMAT_DITHER: u32 = 0x80;
pub const FILTER_PS: u32 = 0x00;
pub const FILTER_BL: u32 = 0x01;
pub const TEX_CLAMP: u32 = 0x00;
pub const TEX_REPEAT: u32 = 0x01 << 2;
pub const MATMULT_BYPASS: u32 = 0x1000_0000;
pub const BF_ZERO: u32 = 0x00;
pub const BF_ONE: u32 = 0x01;
pub const BF_SRCALPHA: u32 = 0x04;
pub const BF_INVSRCALPHA: u32 = 0x05;
pub const BLOP_MODULATE_A: u32 = 0x0800_0000;
pub const BLOP_MODULATE_RGB: u32 = 0x2000_0000;
pub const BL_SIMPLE: u32 = BF_SRCALPHA | (BF_INVSRCALPHA << 8);
pub const BL_SRC: u32 = BF_ONE;
pub const BL_SRC_OVER: u32 = BF_ONE | (BF_INVSRCALPHA << 8);
pub const BL_ADD: u32 = BF_ONE | (BF_ONE << 8);
pub const PRELOAD_ADDR: u32 = 31;
pub const PREFETCH_TEXEL: u32 = 0x0000_8000;
pub const PRE_XY: u32 = 0x0000_1000;
pub const PRE_IMG0: u32 = 0x0000_0400;
pub const PRE_IMG1: u32 = 0x0000_0000;
pub const TEXTURE_OPACITY_CODEPTR: u32 =
    PREFETCH_TEXEL | ((PRE_IMG0 | PRE_XY | PRELOAD_ADDR) << 16);
pub const DRAW_LINE: u32 = 0x01;
pub const DRAW_BOX: u32 = 0x02;
pub const DRAW_TRIANGLE: u32 = 0x04;
pub const DRAW_QUAD: u32 = 0x05;
pub const DRAW_FLAG_GRADIENT: u32 = 0x0800_0000;

pub const fn reg_offset(reg_word: u32) -> u32 {
    reg_word & REG_OFFSET_MASK
}

pub const fn reg_with_hold(reg: u32) -> u32 {
    (reg & REG_OFFSET_MASK) | HOLDCMD
}

pub const fn reg_has_hold(reg_word: u32) -> bool {
    (reg_word & HOLDCMD) == HOLDCMD
}

pub const fn pack_xy(x: i32, y: i32) -> u32 {
    ((y as u32 & 0xffff) << 16) | (x as u32 & 0xffff)
}

pub const fn pack_rgba(color: Color) -> u32 {
    color.r as u32 | ((color.g as u32) << 8) | ((color.b as u32) << 16) | ((color.a as u32) << 24)
}

pub const fn pack_resxy(width: u32, height: u32) -> u32 {
    ((height & 0xffff) << 16) | (width & 0xffff)
}

pub const fn pack_fstride(format: u32, mode: u32, stride: u32) -> u32 {
    ((format & FORMAT_MASK) << 24) | ((mode & 0xff) << 16) | (stride & 0xffff)
}

pub fn format_from_fgfx(format: Format) -> FgfxResult<u32> {
    match format {
        Format::Rgba8888 => Ok(FORMAT_RGBA8888),
        Format::Argb8888 => Ok(FORMAT_ARGB8888),
        Format::Rgb565 => Ok(FORMAT_RGB565),
        Format::A8 => Ok(FORMAT_A8),
    }
}

pub const fn filter_from_fgfx(filter: Filter) -> u32 {
    match filter {
        Filter::Nearest => FILTER_PS,
        Filter::Bilinear => FILTER_BL,
    }
}

pub fn blend_from_fgfx(blend: Blend) -> FgfxResult<u32> {
    match blend {
        Blend::Replace => Ok(BL_SRC),
        Blend::SrcOver => Ok(BL_SRC_OVER),
        Blend::Add => Ok(BL_ADD),
    }
}

pub fn mask_blend_from_fgfx(blend: Blend) -> FgfxResult<u32> {
    match blend {
        Blend::Replace => Ok(BL_SRC),
        Blend::SrcOver => Ok(BL_SIMPLE),
        Blend::Add => Ok(BL_ADD),
    }
}
