use super::*;

// Vertex-array 3D draw capability blocker attribution rules.

pub(super) fn capability_add_3d_vertex_blockers(
    rule: &mut CapabilityRule,
    command: &Command,
    caps: &Caps,
) {
    match command {
        Command::DrawVertexArray {
            array,
            texture,
            mvp,
            state,
            ..
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArrayTransform {
            array,
            texture,
            transform,
            state,
            ..
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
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
        Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || ((material.shading == MaterialShading::Lambert
                    || transform.normal_matrix.is_some())
                    && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        _ => {}
    }
}
