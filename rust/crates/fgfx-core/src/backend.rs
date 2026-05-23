//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::display_plan::*;
use super::error::*;
use super::geometry::*;
use super::resources::*;
use super::types::*;

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Caps {
    pub profile_2d: bool,
    pub profile_3d: bool,
    pub surface_formats: u32,
    pub texture_formats: u32,
    pub blend_modes: u32,
    pub clip: bool,
    pub clear: bool,
    pub fill_rect: bool,
    pub fill_rect_transform: bool,
    pub stroke_rect: bool,
    pub stroke_rect_transform: bool,
    pub stroke_style: bool,
    pub line_stroke_style: bool,
    pub line_dash_stroke: bool,
    pub rect_stroke_style: bool,
    pub rect_dash_stroke: bool,
    pub dash_stroke: bool,
    pub rounded_rect: bool,
    pub corner_radii: bool,
    pub rounded_rect_radii_stroke: bool,
    pub rounded_rect_radii_dash_stroke: bool,
    pub ellipse: bool,
    pub ellipse_stroke_style: bool,
    pub ellipse_dash_stroke: bool,
    pub line: bool,
    pub line_transform: bool,
    pub blit: bool,
    pub blit_scale: bool,
    pub blit_affine: bool,
    pub blit_transform: bool,
    pub filter_nearest: bool,
    pub filter_bilinear: bool,
    pub mask: bool,
    pub mask_transform: bool,
    pub path: bool,
    pub gradient: bool,
    pub gradient_transform: bool,
    pub transform_2d: bool,
    pub opacity: bool,
    pub texture_opacity: bool,
    pub layer: bool,
    pub depth_stencil: bool,
    pub viewport_3d: bool,
    pub sampler_state_3d: bool,
    pub mvp_matrix: bool,
    pub depth_clip_mode_3d: bool,
    pub mesh_resource: bool,
    pub index_u16: bool,
    pub index_u32: bool,
    pub texture_resource: bool,
    pub material_resource: bool,
    pub render_target: bool,
    pub texture_feedback: bool,
    pub material_solid_color: bool,
    pub material_textured: bool,
    pub vertex_normals: bool,
    pub material_lighting: bool,
    pub directional_light: bool,
    pub point_light: bool,
    pub max_lights: u32,
    pub transform_3d: bool,
    pub normal_matrix_3d: bool,
    pub camera_3d: bool,
    pub vertex_layout: bool,
    pub vertex_streams: bool,
    pub vertex_format_float: bool,
    pub vertex_format_unorm8: bool,
    pub max_vertex_streams: u32,
    pub max_vertex_attributes: u32,
    pub command_list: bool,
}

impl Caps {
    pub const fn format_bit(format: Format) -> u32 {
        match format {
            Format::Rgba8888 => 1u32 << 1,
            Format::Argb8888 => 1u32 << 2,
            Format::Rgb565 => 1u32 << 3,
            Format::A8 => 1u32 << 4,
        }
    }

    pub const fn blend_bit(blend: Blend) -> u32 {
        match blend {
            Blend::Replace => 1u32 << 0,
            Blend::SrcOver => 1u32 << 1,
            Blend::Add => 1u32 << 2,
        }
    }

    pub const fn all_formats() -> u32 {
        Self::format_bit(Format::Rgba8888)
            | Self::format_bit(Format::Argb8888)
            | Self::format_bit(Format::Rgb565)
            | Self::format_bit(Format::A8)
    }

    pub const fn all_blends() -> u32 {
        Self::blend_bit(Blend::Replace)
            | Self::blend_bit(Blend::SrcOver)
            | Self::blend_bit(Blend::Add)
    }

    pub const fn supports_surface_format(&self, format: Format) -> bool {
        self.surface_formats & Self::format_bit(format) != 0
    }

    pub const fn supports_texture_format(&self, format: Format) -> bool {
        self.texture_formats & Self::format_bit(format) != 0
    }

    pub const fn supports_blend(&self, blend: Blend) -> bool {
        self.blend_modes & Self::blend_bit(blend) != 0
    }

    pub const fn soft_reference() -> Self {
        Self {
            profile_2d: true,
            profile_3d: true,
            surface_formats: Self::all_formats(),
            texture_formats: Self::all_formats(),
            blend_modes: Self::all_blends(),
            clip: true,
            clear: true,
            fill_rect: true,
            fill_rect_transform: true,
            stroke_rect: true,
            stroke_rect_transform: true,
            stroke_style: true,
            line_stroke_style: true,
            line_dash_stroke: true,
            rect_stroke_style: true,
            rect_dash_stroke: true,
            dash_stroke: true,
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
            path: true,
            gradient: true,
            gradient_transform: true,
            transform_2d: true,
            opacity: true,
            texture_opacity: true,
            layer: true,
            depth_stencil: true,
            viewport_3d: true,
            sampler_state_3d: true,
            mvp_matrix: true,
            depth_clip_mode_3d: true,
            mesh_resource: true,
            index_u16: true,
            index_u32: true,
            texture_resource: true,
            material_resource: true,
            render_target: true,
            texture_feedback: true,
            material_solid_color: true,
            material_textured: true,
            vertex_normals: true,
            material_lighting: true,
            directional_light: true,
            point_light: true,
            max_lights: LIGHT_MAX as u32,
            transform_3d: true,
            normal_matrix_3d: true,
            camera_3d: true,
            vertex_layout: true,
            vertex_streams: true,
            vertex_format_float: true,
            vertex_format_unorm8: true,
            max_vertex_streams: VERTEX_STREAM_MAX as u32,
            max_vertex_attributes: VERTEX_ATTRIBUTE_MAX as u32,
            command_list: true,
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Diagnostics {
    pub op_count: u32,
    pub soft_ops: u32,
    pub unsupported_ops: u32,
    pub pixels_touched: u64,
}

pub trait Backend {
    fn name(&self) -> &'static str;
    fn planned_backend(&self) -> PlannedBackend {
        if self.name().contains("soft") {
            PlannedBackend::Soft
        } else {
            PlannedBackend::Native
        }
    }
    fn caps(&self) -> Caps;
    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        CostEstimate::conservative(list, target, plan)
    }
    fn render(&self, list: &DisplayList, target: &mut Surface) -> FgfxResult<Diagnostics>;
}

pub const IDENTITY_MVP: [f32; 16] = [
    1.0, 0.0, 0.0, 0.0, //
    0.0, 1.0, 0.0, 0.0, //
    0.0, 0.0, 1.0, 0.0, //
    0.0, 0.0, 0.0, 1.0,
];
