use super::*;

pub(super) fn add_command_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    plan: &FramePlan,
    chain: &CommandChain,
    chain_index: u32,
    island_index: u32,
    op_index: u32,
    command: &Command,
) -> bool {
    let pass_index = command_chain_pass_for_op(plan, chain, op_index);
    let command_kind = command_kind_id(command);
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            add_surface_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                src,
            )
        }
        Command::MaskBlend { mask, .. } => add_surface_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mask,
        ),
        Command::DrawVertices { texture, .. } | Command::DrawVerticesTransform { texture, .. } => {
            texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawMesh { mesh, texture, .. }
        | Command::DrawMeshTransform { mesh, texture, .. } => {
            add_mesh_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                mesh,
            ) && texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. } => {
            add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        Command::DrawMeshMaterial { mesh, material, .. }
        | Command::DrawMeshMaterialTransform { mesh, material, .. } => {
            add_mesh_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                mesh,
            ) && add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        Command::DrawVertexArray { array, texture, .. }
        | Command::DrawVertexArrayTransform { array, texture, .. } => {
            add_vertex_array_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                array,
            ) && texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawVertexArrayMaterial {
            array, material, ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            array, material, ..
        } => {
            add_vertex_array_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                array,
            ) && add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        _ => true,
    }
}
