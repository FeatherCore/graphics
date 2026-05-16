use super::*;

// 3D capability blocker attribution dispatch.

pub(super) fn capability_add_3d_blockers(
    rule: &mut CapabilityRule,
    command: &Command,
    caps: &Caps,
) {
    if !caps.profile_3d {
        capability_add_blocker(rule, CapabilityBlocker::ProfileDisabled);
    }

    match command {
        Command::DrawVertices { .. }
        | Command::DrawMesh { .. }
        | Command::DrawVerticesTransform { .. }
        | Command::DrawMeshTransform { .. } => {
            capability_add_3d_basic_blockers(rule, command, caps);
        }
        Command::DrawVerticesMaterial { .. }
        | Command::DrawMeshMaterial { .. }
        | Command::DrawVerticesMaterialTransform { .. }
        | Command::DrawMeshMaterialTransform { .. } => {
            capability_add_3d_material_blockers(rule, command, caps);
        }
        Command::DrawVertexArray { .. }
        | Command::DrawVertexArrayMaterial { .. }
        | Command::DrawVertexArrayTransform { .. }
        | Command::DrawVertexArrayMaterialTransform { .. } => {
            capability_add_3d_vertex_blockers(rule, command, caps);
        }
        _ => {}
    }
}
