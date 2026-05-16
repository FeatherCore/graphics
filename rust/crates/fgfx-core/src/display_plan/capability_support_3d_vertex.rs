use super::*;

// Backend-neutral vertex-array 3D draw capability support predicates.

pub(super) fn command_3d_vertex_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::DrawVertexArray {
            array,
            texture,
            mvp,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            caps.profile_3d
                && vertex_array_supported_by_caps(array, caps)
                && (mvp_is_identity(mvp) || caps.mvp_matrix)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            (mvp_is_identity(mvp) || caps.mvp_matrix)
                && (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayTransform {
            array,
            texture,
            transform,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            caps.profile_3d
                && caps.transform_3d
                && caps.camera_3d
                && caps.mvp_matrix
                && vertex_array_supported_by_caps(array, caps)
                && (transform.normal_matrix.is_none() || caps.normal_matrix_3d)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            if (material.shading == MaterialShading::Lambert || transform.normal_matrix.is_some())
                && !caps.normal_matrix_3d
            {
                return false;
            }
            (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
        _ => false,
    }
}
