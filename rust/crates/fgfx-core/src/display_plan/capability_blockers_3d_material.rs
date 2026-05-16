use super::*;

// Material 3D draw capability blocker attribution rules.

pub(super) fn capability_add_material_blockers(
    rule: &mut CapabilityRule,
    material: &Material,
    state: &RenderState3d,
    caps: &Caps,
) {
    if material.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !caps.material_resource
        || matches!(material.mode, MaterialMode::SolidColor) && !caps.material_solid_color
        || matches!(
            material.mode,
            MaterialMode::Textured | MaterialMode::TexturedVertexColor
        ) && (!caps.texture_resource || !caps.material_textured)
        || (!sampler_is_default(&material.sampler) && !caps.sampler_state_3d)
        || !material_lighting_supported_by_caps(material, state, caps)
    {
        capability_add_blocker(rule, CapabilityBlocker::MaterialUnsupported);
    }
}

pub(super) fn capability_add_3d_material_blockers(
    rule: &mut CapabilityRule,
    command: &Command,
    caps: &Caps,
) {
    match command {
        Command::DrawVerticesMaterial {
            material,
            mvp,
            state,
            ..
        } => {
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVerticesMaterialTransform {
            material,
            transform,
            state,
            ..
        } => {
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
        Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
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
