use super::*;

// Backend-neutral basic 3D draw capability support predicates.

pub(super) fn command_3d_basic_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::DrawVertices {
            texture,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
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

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMesh {
            mesh,
            texture,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.mesh_resource || mesh.validate().is_err() {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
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

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesTransform {
            texture,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.transform_3d || !caps.camera_3d {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if !caps.mvp_matrix {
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

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshTransform {
            mesh,
            texture,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
            {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            if !caps.mvp_matrix {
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

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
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
