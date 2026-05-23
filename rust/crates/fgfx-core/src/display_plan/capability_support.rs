use super::*;

// Backend-neutral capability support predicates.

pub(super) fn mvp_is_identity(mvp: &[f32; 16]) -> bool {
    *mvp == IDENTITY_MVP
}

pub(super) fn sampler_is_default(sampler: &SamplerState) -> bool {
    *sampler == SamplerState::default()
}

pub(super) fn light_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if state.lights.len() > LIGHT_MAX || state.lights.len() as u32 > caps.max_lights {
        return false;
    }

    for light in &state.lights {
        match light.kind {
            LightType::Directional if !caps.directional_light => return false,
            LightType::Point if !caps.point_light || light.range <= 0.0 => return false,
            _ => {}
        }
    }

    true
}

pub(super) fn material_lighting_supported_by_caps(
    material: &Material,
    state: &RenderState3d,
    caps: &Caps,
) -> bool {
    match material.shading {
        MaterialShading::Unlit => true,
        MaterialShading::Lambert => {
            caps.material_lighting
                && caps.vertex_normals
                && light_state_supported_by_caps(state, caps)
        }
    }
}

pub(super) fn index_buffer_supported_by_caps(indices: Option<&IndexBuffer>, caps: &Caps) -> bool {
    match indices.map(IndexBuffer::index_type) {
        Some(IndexType::U16) => caps.index_u16,
        Some(IndexType::U32) => caps.index_u32,
        None => true,
    }
}

pub(super) fn vertex_array_supported_by_caps(array: &VertexArray, caps: &Caps) -> bool {
    if !caps.vertex_layout || !caps.vertex_streams || array.validate().is_err() {
        return false;
    }
    if array.streams.len() as u32 > caps.max_vertex_streams
        || array.attributes.len() as u32 > caps.max_vertex_attributes
    {
        return false;
    }
    for attr in &array.attributes {
        match attr.format {
            VertexFormat::Float2 | VertexFormat::Float3 | VertexFormat::Float4
                if !caps.vertex_format_float =>
            {
                return false
            }
            VertexFormat::U8x4Unorm if !caps.vertex_format_unorm8 => return false,
            _ => {}
        }
    }
    index_buffer_supported_by_caps(array.index_buffer.as_ref(), caps)
}

pub(super) fn material_texture_surface(material: &Material) -> Option<&Surface> {
    match material.mode {
        MaterialMode::Textured | MaterialMode::TexturedVertexColor => material
            .texture
            .as_ref()
            .and_then(|texture| texture.surface.as_ref()),
        MaterialMode::VertexColor | MaterialMode::SolidColor => None,
    }
}

pub(super) fn material_texture_supported_by_caps(material: &Material, caps: &Caps) -> bool {
    material_texture_surface(material)
        .map(|surface| caps.supports_texture_format(surface.format))
        .unwrap_or(true)
}

pub(super) fn command_source_formats_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            caps.supports_texture_format(src.format)
        }
        Command::MaskBlend { mask, .. } => caps.supports_texture_format(mask.format),
        Command::DrawVertices { texture, .. }
        | Command::DrawMesh { texture, .. }
        | Command::DrawVerticesTransform { texture, .. }
        | Command::DrawMeshTransform { texture, .. }
        | Command::DrawVertexArray { texture, .. }
        | Command::DrawVertexArrayTransform { texture, .. } => texture
            .as_ref()
            .map(|surface| caps.supports_texture_format(surface.format))
            .unwrap_or(true),
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawMeshMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawMeshMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => {
            material_texture_supported_by_caps(material, caps)
        }
        _ => true,
    }
}

pub(super) fn command_opacity_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::Blit { .. } | Command::BlitAffine { .. } => caps.texture_opacity,
        _ => caps.opacity,
    }
}

pub(super) fn command_transform_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    if caps.transform_2d {
        return true;
    }

    match command {
        Command::FillRect { .. } => caps.fill_rect_transform,
        Command::StrokeRect { .. } => caps.stroke_rect_transform,
        Command::Line { .. } => caps.line_transform,
        Command::LineStyled { .. } => {
            (caps.line_stroke_style || caps.line_dash_stroke) && caps.line_transform
        }
        Command::StrokeRectStyled { style, .. } => {
            (caps.rect_stroke_style || caps.rect_dash_stroke)
                && caps.line_transform
                && rect_stroke_style_supported_by_caps(*style, caps)
        }
        Command::Blit { .. } => caps.blit_transform,
        Command::MaskBlend { .. } => caps.mask_transform,
        Command::GradientRect { .. } => caps.gradient_transform,
        _ => false,
    }
}

pub(super) fn command_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    if !command_source_formats_supported_by_caps(command, caps) {
        return false;
    }
    if command_is_state(command) {
        return true;
    }
    if matches!(command, Command::Clear { .. }) || command_is_2d_draw(command) {
        return command_2d_supported_by_caps(command, caps);
    }
    command_3d_supported_by_caps(command, caps)
}

pub(super) fn command_supported_by_caps_state(
    command: &Command,
    caps: &Caps,
    state: &PlannerState,
    target: &Surface,
) -> bool {
    if command_is_state(command) {
        return true;
    }
    if !command_supported_by_caps(command, caps) {
        return false;
    }
    if !caps.supports_surface_format(target.format) {
        return false;
    }
    if !caps.supports_blend(command_blend(command)) {
        return false;
    }
    if state.layer_depth > 0 && !caps.layer {
        return false;
    }
    if matches!(command, Command::Clear { .. }) {
        return true;
    }
    if state.state.clip != target.bounds() && !caps.clip {
        return false;
    }
    if command_is_2d_draw(command) {
        if state.state.transform != Transform2d::identity()
            && !command_transform_supported_by_caps(command, caps)
        {
            return false;
        }
        if state.state.opacity != 255 && !command_opacity_supported_by_caps(command, caps) {
            return false;
        }
    }
    true
}
