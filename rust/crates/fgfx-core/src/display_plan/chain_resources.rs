use super::*;

pub(super) fn texture_reads_resource(texture: &Texture) -> bool {
    texture.has_resource_identity()
        || texture
            .surface
            .as_ref()
            .map(Surface::has_resource_identity)
            .unwrap_or(false)
}

pub(super) fn material_reads_resource(material: &Material) -> bool {
    material.has_resource_identity()
        || material
            .texture
            .as_ref()
            .map(texture_reads_resource)
            .unwrap_or(false)
}

pub(super) fn mesh_resource_bind_count(mesh: &Mesh) -> u32 {
    u32::from(mesh.has_resource_identity())
        + u32::from(mesh.vertex_buffer.has_resource_identity())
        + mesh
            .index_buffer
            .as_ref()
            .map(|index_buffer| u32::from(index_buffer.has_resource_identity()))
            .unwrap_or(0)
}

pub(super) fn vertex_array_resource_bind_count(array: &VertexArray) -> u32 {
    array
        .index_buffer
        .as_ref()
        .map(|index_buffer| u32::from(index_buffer.has_resource_identity()))
        .unwrap_or(0)
}

pub(super) fn command_resource_bind_count(command: &Command) -> u32 {
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            u32::from(src.has_resource_identity())
        }
        Command::MaskBlend { mask, .. } => u32::from(mask.has_resource_identity()),
        Command::DrawVertices { texture, .. } | Command::DrawVerticesTransform { texture, .. } => {
            texture
                .as_ref()
                .map(|texture| u32::from(texture.has_resource_identity()))
                .unwrap_or(0)
        }
        Command::DrawMesh { mesh, texture, .. }
        | Command::DrawMeshTransform { mesh, texture, .. } => {
            mesh_resource_bind_count(mesh)
                + texture
                    .as_ref()
                    .map(|texture| u32::from(texture.has_resource_identity()))
                    .unwrap_or(0)
        }
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. } => {
            u32::from(material_reads_resource(material))
        }
        Command::DrawMeshMaterial { mesh, material, .. }
        | Command::DrawMeshMaterialTransform { mesh, material, .. } => {
            mesh_resource_bind_count(mesh) + u32::from(material_reads_resource(material))
        }
        Command::DrawVertexArray { array, texture, .. }
        | Command::DrawVertexArrayTransform { array, texture, .. } => {
            vertex_array_resource_bind_count(array)
                + texture
                    .as_ref()
                    .map(|texture| u32::from(texture.has_resource_identity()))
                    .unwrap_or(0)
        }
        Command::DrawVertexArrayMaterial {
            array, material, ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            array, material, ..
        } => vertex_array_resource_bind_count(array) + u32::from(material_reads_resource(material)),
        _ => 0,
    }
}

pub(super) fn command_chain_resource_bind_count(list: &DisplayList, chain: &CommandChain) -> u32 {
    list.commands
        .get(chain.first_op as usize..(chain.first_op + chain.op_count) as usize)
        .map(|commands| commands.iter().map(command_resource_bind_count).sum())
        .unwrap_or(0)
}

pub(super) fn command_chain_state_change_count(list: &DisplayList, chain: &CommandChain) -> u32 {
    list.commands
        .get(chain.first_op as usize..(chain.first_op + chain.op_count) as usize)
        .map(|commands| {
            commands
                .iter()
                .filter(|command| command_is_state(command))
                .count() as u32
        })
        .unwrap_or(0)
}
