use super::*;

// Backend-neutral material 3D draw capability support predicates.

pub(super) fn command_3d_material_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::DrawVerticesMaterial {
            material,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.material_resource || material.validate().is_err() {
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

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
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

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesMaterialTransform {
            material,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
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

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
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

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        _ => false,
    }
}
