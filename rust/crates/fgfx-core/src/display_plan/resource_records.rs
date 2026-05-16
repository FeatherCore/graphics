use super::*;

pub(super) fn add_resource_requirement_summary(
    manifest: &mut ResourceRequirementManifest,
    item: &ResourceRequirement,
) {
    match item.kind {
        ResourceRequirementKind::GpuReadResource => manifest.gpu_read_resource_count += 1,
        ResourceRequirementKind::GpuWriteTarget => manifest.gpu_write_target_count += 1,
        ResourceRequirementKind::UploadHandle => manifest.upload_handle_count += 1,
        ResourceRequirementKind::Barrier => manifest.barrier_count += 1,
        ResourceRequirementKind::FallbackSurface => manifest.fallback_surface_count += 1,
        ResourceRequirementKind::SyntheticComposite => manifest.synthetic_composite_count += 1,
        ResourceRequirementKind::ReadbackRisk => manifest.readback_risk_count += 1,
    }
    if item.anonymous {
        manifest.anonymous_count += 1;
    }
}

pub(super) fn push_resource_requirement(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    kind: ResourceRequirementKind,
    resource_id: u64,
    generation: u64,
    anonymous: bool,
    desired_access: SurfaceState,
    completed_access: SurfaceState,
    barrier_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
) -> bool {
    if manifest.items.len() == manifest.capacity {
        manifest.requirement_overflow = true;
        return false;
    }

    let item = ResourceRequirement {
        chain_index,
        island_index,
        graph_pass_index: chain.graph_pass_index,
        pass_index,
        op_index,
        command_kind,
        kind,
        resource_id,
        generation,
        anonymous,
        desired_access,
        completed_access,
        barrier_count,
        fallback_surface_count,
        synthetic_composite_count,
    };
    add_resource_requirement_summary(manifest, &item);
    manifest.items.push(item);
    true
}

pub(super) fn add_resource_ref_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    resource_id: u64,
    generation: u64,
) -> bool {
    if resource_id == 0 || generation == 0 {
        return true;
    }

    push_resource_requirement(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        ResourceRequirementKind::GpuReadResource,
        resource_id,
        generation,
        false,
        SurfaceState::GPU_READ,
        SurfaceState::empty(),
        0,
        0,
        0,
    ) && push_resource_requirement(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        ResourceRequirementKind::UploadHandle,
        resource_id,
        generation,
        false,
        SurfaceState::GPU_READ,
        SurfaceState::empty(),
        0,
        0,
        0,
    )
}

pub(super) fn add_surface_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    surface: &Surface,
) -> bool {
    if !surface.has_resource_identity() {
        return true;
    }

    add_resource_ref_requirements(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        surface.resource_id,
        surface.generation,
    )
}

pub(super) fn add_texture_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    texture: &Texture,
) -> bool {
    if texture.has_resource_identity() {
        add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            texture.resource_id,
            texture.generation,
        )
    } else if let Some(surface) = texture.surface.as_ref() {
        add_surface_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            surface,
        )
    } else {
        true
    }
}

pub(super) fn add_material_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    material: &Material,
) -> bool {
    if material.has_resource_identity() {
        add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            material.resource_id,
            material.generation,
        )
    } else if let Some(texture) = material.texture.as_ref() {
        add_texture_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            texture,
        )
    } else {
        true
    }
}

pub(super) fn add_mesh_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    mesh: &Mesh,
) -> bool {
    if mesh.has_resource_identity()
        && !add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mesh.resource_id,
            mesh.generation,
        )
    {
        return false;
    }
    if mesh.vertex_buffer.has_resource_identity()
        && !add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mesh.vertex_buffer.resource_id,
            mesh.vertex_buffer.generation,
        )
    {
        return false;
    }
    if let Some(index_buffer) = mesh.index_buffer.as_ref() {
        if index_buffer.has_resource_identity()
            && !add_resource_ref_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                index_buffer.resource_id,
                index_buffer.generation,
            )
        {
            return false;
        }
    }
    true
}

pub(super) fn add_vertex_array_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    array: &VertexArray,
) -> bool {
    if let Some(index_buffer) = array.index_buffer.as_ref() {
        if index_buffer.has_resource_identity() {
            return add_resource_ref_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                index_buffer.resource_id,
                index_buffer.generation,
            );
        }
    }
    true
}
