use super::*;

// 3D mesh/index and vertex-array resource blocker attribution helpers.

pub(super) fn capability_add_mesh_blockers(rule: &mut CapabilityRule, mesh: &Mesh, caps: &Caps) {
    if mesh.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !caps.mesh_resource || !index_buffer_supported_by_caps(mesh.index_buffer.as_ref(), caps) {
        capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
    }
}

pub(super) fn capability_add_vertex_array_blockers(
    rule: &mut CapabilityRule,
    array: &VertexArray,
    caps: &Caps,
) {
    if array.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !vertex_array_supported_by_caps(array, caps) {
        capability_add_blocker(rule, CapabilityBlocker::VertexLayoutUnsupported);
    }
}
