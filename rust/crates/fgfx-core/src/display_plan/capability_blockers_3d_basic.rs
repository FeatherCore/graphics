use super::*;

// Basic 3D draw capability blocker attribution rules.

pub(super) fn capability_add_3d_basic_blockers(
    rule: &mut CapabilityRule,
    command: &Command,
    caps: &Caps,
) {
    match command {
        Command::DrawVertices {
            texture,
            mvp,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMesh {
            mesh,
            texture,
            mvp,
            state,
            ..
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVerticesTransform {
            texture,
            transform,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || (transform.normal_matrix.is_some() && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMeshTransform {
            mesh,
            texture,
            transform,
            state,
            ..
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || (transform.normal_matrix.is_some() && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        _ => {}
    }
}
