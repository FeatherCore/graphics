use super::*;

// Backend-neutral 3D command capability dispatch.

pub(super) fn command_3d_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::DrawVertices { .. }
        | Command::DrawMesh { .. }
        | Command::DrawVerticesTransform { .. }
        | Command::DrawMeshTransform { .. } => command_3d_basic_supported_by_caps(command, caps),
        Command::DrawVerticesMaterial { .. }
        | Command::DrawMeshMaterial { .. }
        | Command::DrawVerticesMaterialTransform { .. }
        | Command::DrawMeshMaterialTransform { .. } => {
            command_3d_material_supported_by_caps(command, caps)
        }
        Command::DrawVertexArray { .. }
        | Command::DrawVertexArrayMaterial { .. }
        | Command::DrawVertexArrayTransform { .. }
        | Command::DrawVertexArrayMaterialTransform { .. } => {
            command_3d_vertex_supported_by_caps(command, caps)
        }
        _ => false,
    }
}
