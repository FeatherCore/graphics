//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::error::*;
use super::types::*;
use crate::{IndexBuffer, Material, Mesh, Texture, Vertex, VertexBuffer};

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SurfaceState(pub u32);

impl SurfaceState {
    pub const CPU_READ: Self = Self(1 << 0);
    pub const CPU_WRITE: Self = Self(1 << 1);
    pub const GPU_READ: Self = Self(1 << 2);
    pub const GPU_WRITE: Self = Self(1 << 3);
    pub const DISPLAY_READ: Self = Self(1 << 4);
    pub const DIRTY_CPU: Self = Self(1 << 5);
    pub const DIRTY_GPU: Self = Self(1 << 6);

    pub const OWNER_MASK: Self = Self(
        Self::CPU_READ.0
            | Self::CPU_WRITE.0
            | Self::GPU_READ.0
            | Self::GPU_WRITE.0
            | Self::DISPLAY_READ.0,
    );

    pub const DIRTY_MASK: Self = Self(Self::DIRTY_CPU.0 | Self::DIRTY_GPU.0);

    pub const fn empty() -> Self {
        Self(0)
    }

    pub const fn contains(self, other: Self) -> bool {
        self.0 & other.0 != 0
    }

    pub fn insert(&mut self, other: Self) {
        self.0 |= other.0;
    }

    pub fn remove(&mut self, other: Self) {
        self.0 &= !other.0;
    }

    pub const fn owners(self) -> Self {
        Self(self.0 & Self::OWNER_MASK.0)
    }
}

impl std::ops::BitOr for SurfaceState {
    type Output = Self;

    fn bitor(self, rhs: Self) -> Self::Output {
        Self(self.0 | rhs.0)
    }
}

impl std::ops::BitOrAssign for SurfaceState {
    fn bitor_assign(&mut self, rhs: Self) {
        self.0 |= rhs.0;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BarrierOp {
    WaitGpu,
    FlushCpu,
    InvalidateCpu,
    DisplaySync,
    OwnershipTransfer,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct BarrierPlan {
    pub ops: Vec<BarrierOp>,
    pub capacity: usize,
    pub overflow: bool,
}

impl BarrierPlan {
    pub fn new(capacity: usize) -> Self {
        Self {
            ops: Vec::with_capacity(capacity),
            capacity,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.ops.clear();
        self.overflow = false;
    }

    pub fn add(&mut self, op: BarrierOp) {
        if self.ops.len() == self.capacity {
            self.overflow = true;
            return;
        }

        self.ops.push(op);
    }
}

#[derive(Clone, Debug)]
pub struct Surface {
    pub width: u32,
    pub height: u32,
    pub stride: u32,
    pub format: Format,
    pub pixels: Vec<u8>,
    pub depth: Option<Vec<f32>>,
    pub stencil: Option<Vec<u8>>,
    pub state: SurfaceState,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
}

impl Surface {
    pub fn new(width: u32, height: u32, format: Format) -> Self {
        let stride = width * format.bytes_per_pixel() as u32;
        let pixels = vec![0; stride as usize * height as usize];
        Self {
            width,
            height,
            stride,
            format,
            pixels,
            depth: None,
            stencil: None,
            state: SurfaceState::empty(),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn with_depth(mut self) -> Self {
        self.depth = Some(vec![1.0; self.width as usize * self.height as usize]);
        self
    }

    pub fn with_stencil(mut self) -> Self {
        self.stencil = Some(vec![0; self.width as usize * self.height as usize]);
        self
    }

    pub fn is_valid(&self) -> bool {
        self.width > 0
            && self.height > 0
            && self.stride as usize >= self.width as usize * self.format.bytes_per_pixel()
            && self.pixels.len() >= self.stride as usize * self.height as usize
            && self
                .depth
                .as_ref()
                .map(|depth| depth.len() >= self.width as usize * self.height as usize)
                .unwrap_or(true)
            && self
                .stencil
                .as_ref()
                .map(|stencil| stencil.len() >= self.width as usize * self.height as usize)
                .unwrap_or(true)
    }

    pub fn bounds(&self) -> Rect {
        Rect::new(0, 0, self.width as i32, self.height as i32)
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn with_resource(mut self, resource_id: u64, generation: u64) -> Self {
        self.set_resource(resource_id, generation);
        self
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1);
        if self.generation == 0 {
            self.generation = 1;
        }
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }

    pub fn prepare(&mut self, desired_access: SurfaceState, plan: &mut BarrierPlan) {
        let desired_owner = desired_access.owners();
        let current_owner = self.state.owners();

        if desired_owner.0 == 0 {
            return;
        }

        if (desired_owner.contains(SurfaceState::GPU_READ)
            || desired_owner.contains(SurfaceState::DISPLAY_READ))
            && self.state.contains(SurfaceState::DIRTY_CPU)
        {
            plan.add(BarrierOp::FlushCpu);
            self.state.remove(SurfaceState::DIRTY_CPU);
        }

        if (desired_owner.contains(SurfaceState::CPU_READ)
            || desired_owner.contains(SurfaceState::CPU_WRITE))
            && self.state.contains(SurfaceState::DIRTY_GPU)
        {
            plan.add(BarrierOp::WaitGpu);
            plan.add(BarrierOp::InvalidateCpu);
            self.state.remove(SurfaceState::DIRTY_GPU);
        }

        if desired_owner.contains(SurfaceState::DISPLAY_READ) {
            if self.state.contains(SurfaceState::DIRTY_GPU) {
                plan.add(BarrierOp::WaitGpu);
                self.state.remove(SurfaceState::DIRTY_GPU);
            }

            plan.add(BarrierOp::DisplaySync);
        }

        if current_owner.0 != 0 && current_owner.0 & desired_owner.0 == 0 {
            plan.add(BarrierOp::OwnershipTransfer);
        }

        self.state.remove(SurfaceState::OWNER_MASK);
        self.state.insert(desired_owner);
    }

    pub fn commit(&mut self, completed_access: SurfaceState) {
        let wrote = completed_access.contains(SurfaceState::CPU_WRITE)
            || completed_access.contains(SurfaceState::GPU_WRITE);
        let completed_owner = completed_access.owners();
        if completed_owner.0 != 0 {
            self.state.remove(SurfaceState::OWNER_MASK);
            self.state.insert(completed_owner);
        }

        if completed_access.contains(SurfaceState::CPU_WRITE) {
            self.state.insert(SurfaceState::DIRTY_CPU);
            self.state.remove(SurfaceState::DIRTY_GPU);
            self.state.remove(SurfaceState::OWNER_MASK);
            self.state.insert(SurfaceState::CPU_WRITE);
        }

        if completed_access.contains(SurfaceState::GPU_WRITE) {
            self.state.insert(SurfaceState::DIRTY_GPU);
            self.state.remove(SurfaceState::DIRTY_CPU);
            self.state.remove(SurfaceState::OWNER_MASK);
            self.state.insert(SurfaceState::GPU_WRITE);
        }

        if wrote {
            self.bump_generation();
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ResourceKind {
    Surface,
    Image,
    Mask,
    GlyphAtlas,
    FallbackSurface,
    VertexBuffer,
    IndexBuffer,
    Mesh,
    Texture,
    Material,
    RenderTarget,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceEntry {
    pub valid: bool,
    pub resource_id: u64,
    pub generation: u64,
    pub kind: ResourceKind,
    pub cache_class: Option<CacheClass>,
    pub cache_priority: CachePriority,
    pub cache_bytes: usize,
    pub cache_flags: u32,
    pub format: Format,
    pub width: u32,
    pub height: u32,
    pub stride: u32,
    pub flags: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceRegistry {
    entries: Vec<ResourceEntry>,
    capacity: usize,
    next_resource_id: u64,
}

impl ResourceRegistry {
    pub fn new(capacity: usize) -> Self {
        Self {
            entries: Vec::with_capacity(capacity),
            capacity,
            next_resource_id: 1,
        }
    }

    pub fn len(&self) -> usize {
        self.entries.iter().filter(|entry| entry.valid).count()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn register(
        &mut self,
        kind: ResourceKind,
        format: Format,
        width: u32,
        height: u32,
        stride: u32,
        flags: u32,
    ) -> FgfxResult<usize> {
        let slot = if let Some(slot) = self.entries.iter().position(|entry| !entry.valid) {
            slot
        } else {
            if self.entries.len() == self.capacity {
                return Err(FgfxError::no_mem("resource registry capacity exceeded"));
            }
            self.entries.push(ResourceEntry {
                valid: false,
                resource_id: 0,
                generation: 0,
                kind,
                cache_class: None,
                cache_priority: CachePriority::Normal,
                cache_bytes: 0,
                cache_flags: 0,
                format,
                width,
                height,
                stride,
                flags,
            });
            self.entries.len() - 1
        };

        let resource_id = self.next_resource_id;
        self.next_resource_id = self.next_resource_id.wrapping_add(1);
        if self.next_resource_id == 0 {
            self.next_resource_id = 1;
        }

        self.entries[slot] = ResourceEntry {
            valid: true,
            resource_id,
            generation: 1,
            kind,
            cache_class: None,
            cache_priority: CachePriority::Normal,
            cache_bytes: 0,
            cache_flags: 0,
            format,
            width,
            height,
            stride,
            flags,
        };
        Ok(slot)
    }

    pub fn register_surface(
        &mut self,
        surface: &mut Surface,
        kind: ResourceKind,
        flags: u32,
    ) -> FgfxResult<()> {
        let slot = self.register(
            kind,
            surface.format,
            surface.width,
            surface.height,
            surface.stride,
            flags,
        )?;
        self.attach_surface(surface, slot)
    }

    pub fn attach_surface(&self, surface: &mut Surface, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid {
            return Err(FgfxError::invalid("resource slot is not valid"));
        }

        surface.resource_id = entry.resource_id;
        surface.generation = entry.generation;
        surface.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_vertex_buffer(
        &mut self,
        buffer: &mut VertexBuffer,
        flags: u32,
    ) -> FgfxResult<()> {
        let slot = self.register(
            ResourceKind::VertexBuffer,
            Format::Rgba8888,
            buffer.vertices.len() as u32,
            1,
            core::mem::size_of::<Vertex>() as u32,
            flags,
        )?;
        self.attach_vertex_buffer(buffer, slot)
    }

    pub fn attach_vertex_buffer(&self, buffer: &mut VertexBuffer, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid || entry.kind != ResourceKind::VertexBuffer {
            return Err(FgfxError::invalid("resource slot is not a vertex buffer"));
        }

        buffer.resource_id = entry.resource_id;
        buffer.generation = entry.generation;
        buffer.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_index_buffer(
        &mut self,
        buffer: &mut IndexBuffer,
        flags: u32,
    ) -> FgfxResult<()> {
        let slot = self.register(
            ResourceKind::IndexBuffer,
            Format::Rgba8888,
            buffer.len() as u32,
            1,
            buffer.index_type().bytes() as u32,
            flags,
        )?;
        self.attach_index_buffer(buffer, slot)
    }

    pub fn attach_index_buffer(&self, buffer: &mut IndexBuffer, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid || entry.kind != ResourceKind::IndexBuffer {
            return Err(FgfxError::invalid("resource slot is not an index buffer"));
        }

        buffer.resource_id = entry.resource_id;
        buffer.generation = entry.generation;
        buffer.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_mesh(&mut self, mesh: &mut Mesh, flags: u32) -> FgfxResult<()> {
        let slot = self.register(
            ResourceKind::Mesh,
            Format::Rgba8888,
            mesh.vertex_buffer.vertices.len() as u32,
            mesh.index_buffer
                .as_ref()
                .map_or(0, |buffer| buffer.len() as u32),
            0,
            flags,
        )?;
        self.attach_mesh(mesh, slot)
    }

    pub fn attach_mesh(&self, mesh: &mut Mesh, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid || entry.kind != ResourceKind::Mesh {
            return Err(FgfxError::invalid("resource slot is not a mesh"));
        }

        mesh.resource_id = entry.resource_id;
        mesh.generation = entry.generation;
        mesh.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_texture(&mut self, texture: &mut Texture, flags: u32) -> FgfxResult<()> {
        let Some(surface) = texture.surface.as_ref() else {
            return Err(FgfxError::invalid("texture has no surface"));
        };
        if !surface.is_valid() {
            return Err(FgfxError::invalid("texture surface is invalid"));
        }
        let slot = self.register(
            ResourceKind::Texture,
            surface.format,
            surface.width,
            surface.height,
            surface.stride,
            flags,
        )?;
        self.attach_texture(texture, slot)
    }

    pub fn register_render_target(&mut self, surface: &mut Surface, flags: u32) -> FgfxResult<()> {
        self.register_surface(surface, ResourceKind::RenderTarget, flags)
    }

    pub fn attach_texture(&self, texture: &mut Texture, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid || entry.kind != ResourceKind::Texture {
            return Err(FgfxError::invalid("resource slot is not a texture"));
        }

        texture.resource_id = entry.resource_id;
        texture.generation = entry.generation;
        texture.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_material(&mut self, material: &mut Material, flags: u32) -> FgfxResult<()> {
        let slot = self.register(ResourceKind::Material, Format::Rgba8888, 1, 1, 0, flags)?;
        self.attach_material(material, slot)
    }

    pub fn attach_material(&self, material: &mut Material, slot: usize) -> FgfxResult<()> {
        let Some(entry) = self.entries.get(slot) else {
            return Err(FgfxError::invalid("resource slot out of range"));
        };
        if !entry.valid || entry.kind != ResourceKind::Material {
            return Err(FgfxError::invalid("resource slot is not a material"));
        }

        material.resource_id = entry.resource_id;
        material.generation = entry.generation;
        material.resource_slot = Some(slot);
        Ok(())
    }

    pub fn find(&self, resource_id: u64) -> Option<&ResourceEntry> {
        if resource_id == 0 {
            return None;
        }
        self.entries
            .iter()
            .find(|entry| entry.valid && entry.resource_id == resource_id)
    }

    fn find_mut(&mut self, resource_id: u64) -> Option<&mut ResourceEntry> {
        if resource_id == 0 {
            return None;
        }
        self.entries
            .iter_mut()
            .find(|entry| entry.valid && entry.resource_id == resource_id)
    }

    pub fn bump(&mut self, resource_id: u64) -> Option<u64> {
        let entry = self.find_mut(resource_id)?;
        entry.generation = entry.generation.wrapping_add(1);
        if entry.generation == 0 {
            entry.generation = 1;
        }
        Some(entry.generation)
    }

    pub fn sync_surface(&mut self, surface: &Surface) -> FgfxResult<()> {
        let entry = if let Some(slot) = surface.resource_slot {
            self.entries.get_mut(slot)
        } else {
            self.find_mut(surface.resource_id)
        };
        let Some(entry) = entry else {
            return Err(FgfxError::invalid("surface resource not found"));
        };
        if !entry.valid || entry.resource_id != surface.resource_id {
            return Err(FgfxError::invalid("surface resource is not valid"));
        }

        entry.generation = surface.generation;
        entry.format = surface.format;
        entry.width = surface.width;
        entry.height = surface.height;
        entry.stride = surface.stride;
        Ok(())
    }

    pub fn commit_surface(
        &mut self,
        surface: &mut Surface,
        completed_access: SurfaceState,
    ) -> FgfxResult<()> {
        surface.commit(completed_access);
        if surface.has_resource_identity() {
            self.sync_surface(surface)?;
        }
        Ok(())
    }

    pub fn release(&mut self, resource_id: u64) -> FgfxResult<()> {
        let Some(entry) = self.find_mut(resource_id) else {
            return Err(FgfxError::invalid("resource not found"));
        };
        entry.valid = false;
        Ok(())
    }

    pub fn set_cache_policy(
        &mut self,
        resource_id: u64,
        cache_class: CacheClass,
        priority: CachePriority,
        estimated_bytes: usize,
        flags: u32,
    ) -> FgfxResult<()> {
        let Some(entry) = self.find_mut(resource_id) else {
            return Err(FgfxError::invalid("resource not found"));
        };

        entry.cache_class = Some(cache_class);
        entry.cache_priority = priority;
        entry.cache_bytes = estimated_bytes;
        entry.cache_flags = flags;
        Ok(())
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ResourceUploadBackend {
    pub id: u32,
}

impl ResourceUploadBackend {
    pub const fn new(id: u32) -> Self {
        Self { id }
    }

    pub const fn is_valid(self) -> bool {
        self.id != 0
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ResourceUploadDesc {
    pub backend: ResourceUploadBackend,
    pub resource_id: u64,
    pub generation: u64,
    pub kind: ResourceKind,
    pub format: Format,
    pub width: u32,
    pub height: u32,
    pub stride: u32,
    pub prepared_access: SurfaceState,
    pub barrier_overflow: bool,
}

impl ResourceUploadDesc {
    pub fn from_surface(
        backend: ResourceUploadBackend,
        surface: &mut Surface,
        desired_access: SurfaceState,
        barriers: &mut BarrierPlan,
    ) -> FgfxResult<Self> {
        if !backend.is_valid() || !surface.has_resource_identity() || surface.generation == 0 {
            return Err(FgfxError::invalid("invalid resource upload descriptor"));
        }

        let prepared_access = resource_upload_gpu_access(desired_access)?;
        surface.prepare(prepared_access, barriers);
        Ok(Self {
            backend,
            resource_id: surface.resource_id,
            generation: surface.generation,
            kind: ResourceKind::Surface,
            format: surface.format,
            width: surface.width,
            height: surface.height,
            stride: surface.stride,
            prepared_access,
            barrier_overflow: barriers.overflow,
        })
    }

    pub fn from_entry(
        backend: ResourceUploadBackend,
        entry: &ResourceEntry,
        prepared_access: SurfaceState,
    ) -> FgfxResult<Self> {
        if !backend.is_valid() || !entry.valid || entry.resource_id == 0 || entry.generation == 0 {
            return Err(FgfxError::invalid("invalid resource upload descriptor"));
        }

        let prepared_access = resource_upload_gpu_access(prepared_access)?;
        Ok(Self {
            backend,
            resource_id: entry.resource_id,
            generation: entry.generation,
            kind: entry.kind,
            format: entry.format,
            width: entry.width,
            height: entry.height,
            stride: entry.stride,
            prepared_access,
            barrier_overflow: false,
        })
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceUploadEntry {
    pub valid: bool,
    pub backend: ResourceUploadBackend,
    pub handle: u64,
    pub resource_id: u64,
    pub generation: u64,
    pub kind: ResourceKind,
    pub format: Format,
    pub width: u32,
    pub height: u32,
    pub stride: u32,
    pub prepared_access: SurfaceState,
}

impl ResourceUploadEntry {
    fn from_desc(desc: ResourceUploadDesc, handle: u64) -> Self {
        Self {
            valid: true,
            backend: desc.backend,
            handle,
            resource_id: desc.resource_id,
            generation: desc.generation,
            kind: desc.kind,
            format: desc.format,
            width: desc.width,
            height: desc.height,
            stride: desc.stride,
            // `store` validates GPU access before constructing entries; this
            // unwrap keeps the invariant local to the conversion path.
            //
            // `store` 会先验证 GPU access，再构造 entry；这里的 unwrap 把该
            // 不变量限定在转换路径内。
            prepared_access: resource_upload_gpu_access(desc.prepared_access)
                .expect("validated resource upload access"),
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceUploadCache {
    entries: Vec<ResourceUploadEntry>,
    capacity: usize,
}

impl ResourceUploadCache {
    pub fn new(capacity: usize) -> Self {
        Self {
            entries: Vec::with_capacity(capacity),
            capacity,
        }
    }

    pub fn len(&self) -> usize {
        self.entries.iter().filter(|entry| entry.valid).count()
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn clear(&mut self) {
        self.entries.clear();
    }

    pub fn invalidate_resource(&mut self, resource_id: u64) {
        if resource_id == 0 {
            return;
        }

        for entry in &mut self.entries {
            if entry.valid && entry.resource_id == resource_id {
                entry.valid = false;
            }
        }
    }

    pub fn store(&mut self, desc: ResourceUploadDesc, handle: u64) -> FgfxResult<()> {
        if !resource_upload_desc_is_valid(&desc) || handle == 0 {
            return Err(FgfxError::invalid("invalid resource upload entry"));
        }

        if let Some(entry) = self.entries.iter_mut().find(|entry| {
            entry.valid && entry.backend == desc.backend && entry.resource_id == desc.resource_id
        }) {
            *entry = ResourceUploadEntry::from_desc(desc, handle);
            return Ok(());
        }

        if let Some(entry) = self.entries.iter_mut().find(|entry| !entry.valid) {
            *entry = ResourceUploadEntry::from_desc(desc, handle);
            return Ok(());
        }

        if self.entries.len() == self.capacity {
            return Err(FgfxError::no_mem("resource upload cache capacity exceeded"));
        }

        self.entries
            .push(ResourceUploadEntry::from_desc(desc, handle));
        Ok(())
    }

    pub fn lookup(
        &self,
        backend: ResourceUploadBackend,
        resource_id: u64,
        generation: u64,
        prepared_access: SurfaceState,
    ) -> Option<&ResourceUploadEntry> {
        if !backend.is_valid() || resource_id == 0 || generation == 0 {
            return None;
        }

        let prepared_access = resource_upload_gpu_access(prepared_access).ok()?;
        self.entries.iter().find(|entry| {
            entry.valid
                && entry.backend == backend
                && entry.resource_id == resource_id
                && entry.generation == generation
                && entry.prepared_access == prepared_access
        })
    }
}

fn resource_upload_gpu_access(access: SurfaceState) -> FgfxResult<SurfaceState> {
    let mut gpu_access = SurfaceState::empty();
    if access.contains(SurfaceState::GPU_READ) {
        gpu_access.insert(SurfaceState::GPU_READ);
    }
    if access.contains(SurfaceState::GPU_WRITE) {
        gpu_access.insert(SurfaceState::GPU_WRITE);
    }

    if gpu_access.0 == 0 {
        return Err(FgfxError::invalid("resource upload requires GPU access"));
    }

    Ok(gpu_access)
}

fn resource_upload_desc_is_valid(desc: &ResourceUploadDesc) -> bool {
    desc.backend.is_valid()
        && desc.resource_id != 0
        && desc.generation != 0
        && resource_upload_gpu_access(desc.prepared_access).is_ok()
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceCacheEntry {
    pub valid: bool,
    pub resource_id: u64,
    pub generation: u64,
    pub cache_class: CacheClass,
    pub cache_priority: CachePriority,
    pub format: Format,
    pub width: u32,
    pub height: u32,
    pub stride: u32,
    pub byte_size: usize,
    pub last_used_frame: u32,
    pub pixel_offset: usize,
}

#[derive(Clone, Debug)]
pub struct ResourceCache {
    entries: Vec<ResourceCacheEntry>,
    entry_capacity: usize,
    pixels: Vec<u8>,
    pixels_used: usize,
    frame_counter: u32,
    policy: Option<CachePolicy>,
}

impl ResourceCache {
    pub fn new(byte_capacity: usize, entry_capacity: usize) -> Self {
        Self {
            entries: Vec::with_capacity(entry_capacity),
            entry_capacity,
            pixels: vec![0; byte_capacity],
            pixels_used: 0,
            frame_counter: 0,
            policy: None,
        }
    }

    pub fn clear(&mut self) {
        self.entries.clear();
        self.pixels_used = 0;
        self.frame_counter = 0;
    }

    pub fn set_policy(&mut self, policy: CachePolicy) {
        self.policy = Some(policy);
    }

    pub fn clear_policy(&mut self) {
        self.policy = None;
    }

    pub fn bytes_used(&self) -> usize {
        self.pixels_used
    }

    pub fn entry_count(&self) -> usize {
        self.entries.iter().filter(|entry| entry.valid).count()
    }

    pub fn invalidate_resource(&mut self, resource_id: u64) {
        if resource_id == 0 {
            return;
        }

        for entry in &mut self.entries {
            if entry.valid && entry.resource_id == resource_id {
                entry.valid = false;
            }
        }
    }

    fn policy_for(&self, cache_class: CacheClass) -> Option<CachePolicy> {
        self.policy
            .filter(|policy| policy.cache_class == cache_class)
    }

    fn entry_budget(&self, cache_class: CacheClass) -> usize {
        self.policy_for(cache_class)
            .filter(|policy| policy.entry_budget != 0)
            .map(|policy| policy.entry_budget.min(self.entry_capacity))
            .unwrap_or(self.entry_capacity)
    }

    fn byte_budget(&self, cache_class: CacheClass) -> usize {
        self.policy_for(cache_class)
            .filter(|policy| policy.byte_budget != 0)
            .map(|policy| policy.byte_budget.min(self.pixels.len()))
            .unwrap_or(self.pixels.len())
    }

    fn class_usage(&self, cache_class: CacheClass) -> (usize, usize, usize) {
        self.entries
            .iter()
            .filter(|entry| entry.valid && entry.cache_class == cache_class)
            .fold((0usize, 0usize, 0usize), |(count, bytes, pinned), entry| {
                (
                    count + 1,
                    bytes + entry.byte_size,
                    pinned + usize::from(entry.cache_priority == CachePriority::Pinned),
                )
            })
    }

    fn select_store_entry(
        &mut self,
        cache_class: CacheClass,
        byte_size: usize,
    ) -> Result<(usize, CacheDecision), CacheDecision> {
        if self.entry_capacity == 0 || byte_size == 0 || byte_size > self.pixels.len() {
            return Err(CacheDecision::Reject);
        }

        if let Some(policy) = self.policy_for(cache_class) {
            if !policy.allow_store {
                return Err(CacheDecision::Bypass);
            }
        }

        let entry_budget = self.entry_budget(cache_class);
        let byte_budget = self.byte_budget(cache_class);
        if entry_budget == 0 || byte_size > byte_budget {
            return Err(CacheDecision::Reject);
        }

        let (class_count, class_bytes, pinned_count) = self.class_usage(cache_class);
        if class_count < entry_budget && class_bytes + byte_size <= byte_budget {
            if let Some(index) = self
                .entries
                .iter()
                .position(|entry| !entry.valid && entry.byte_size >= byte_size)
            {
                return Ok((index, CacheDecision::Store));
            }

            if self.entries.len() < self.entry_capacity
                && self.pixels_used + byte_size <= self.pixels.len()
            {
                let index = self.entries.len();
                let pixel_offset = self.pixels_used;
                self.pixels_used += byte_size;
                self.entries.push(ResourceCacheEntry {
                    valid: false,
                    resource_id: 0,
                    generation: 0,
                    cache_class,
                    cache_priority: CachePriority::Normal,
                    format: Format::Rgba8888,
                    width: 0,
                    height: 0,
                    stride: 0,
                    byte_size,
                    last_used_frame: 0,
                    pixel_offset,
                });
                return Ok((index, CacheDecision::Store));
            }
        }

        if self
            .policy_for(cache_class)
            .is_some_and(|policy| !policy.allow_evict)
        {
            return Err(if pinned_count > 0 {
                CacheDecision::Bypass
            } else {
                CacheDecision::Reject
            });
        }

        let victim = self
            .entries
            .iter()
            .enumerate()
            .filter(|(_, entry)| {
                if !entry.valid
                    || entry.cache_class != cache_class
                    || entry.cache_priority == CachePriority::Pinned
                    || entry.byte_size < byte_size
                {
                    return false;
                }

                let next_bytes = class_bytes - entry.byte_size + byte_size;
                class_count <= entry_budget && next_bytes <= byte_budget
            })
            .min_by_key(|(_, entry)| entry.last_used_frame)
            .map(|(index, _)| index);

        victim
            .map(|index| (index, CacheDecision::EvictAndStore))
            .ok_or(if pinned_count > 0 {
                CacheDecision::Bypass
            } else {
                CacheDecision::Reject
            })
    }

    pub fn store_surface(
        &mut self,
        surface: &Surface,
        cache_class: CacheClass,
        priority: CachePriority,
    ) -> Result<CacheDecision, CacheDecision> {
        if !surface.is_valid() || !surface.has_resource_identity() {
            return Err(CacheDecision::Reject);
        }

        let row_bytes = surface.width as usize * surface.format.bytes_per_pixel();
        let byte_size = row_bytes * surface.height as usize;
        let (index, decision) = match self.select_store_entry(cache_class, byte_size) {
            Ok(selected) => selected,
            Err(CacheDecision::Bypass) => return Ok(CacheDecision::Bypass),
            Err(decision) => return Err(decision),
        };
        let start = self.entries[index].pixel_offset;
        let end = start + byte_size;
        let dst = &mut self.pixels[start..end];
        for y in 0..surface.height as usize {
            let src_start = y * surface.stride as usize;
            let src_end = src_start + row_bytes;
            let dst_start = y * row_bytes;
            let dst_end = dst_start + row_bytes;
            dst[dst_start..dst_end].copy_from_slice(&surface.pixels[src_start..src_end]);
        }

        self.frame_counter = self.frame_counter.wrapping_add(1);
        self.entries[index] = ResourceCacheEntry {
            valid: true,
            resource_id: surface.resource_id,
            generation: surface.generation,
            cache_class,
            cache_priority: priority,
            format: surface.format,
            width: surface.width,
            height: surface.height,
            stride: row_bytes as u32,
            byte_size,
            last_used_frame: self.frame_counter,
            pixel_offset: start,
        };
        Ok(decision)
    }

    pub fn lookup_surface(
        &mut self,
        resource_id: u64,
        generation: u64,
        cache_class: CacheClass,
    ) -> Option<Surface> {
        if resource_id == 0 {
            return None;
        }

        for entry in &mut self.entries {
            if !entry.valid
                || entry.resource_id != resource_id
                || entry.generation != generation
                || entry.cache_class != cache_class
            {
                continue;
            }

            self.frame_counter = self.frame_counter.wrapping_add(1);
            entry.last_used_frame = self.frame_counter;
            let start = entry.pixel_offset;
            let end = start + entry.byte_size;
            return Some(Surface {
                width: entry.width,
                height: entry.height,
                stride: entry.stride,
                format: entry.format,
                pixels: self.pixels[start..end].to_vec(),
                depth: None,
                stencil: None,
                state: SurfaceState::empty(),
                resource_id: entry.resource_id,
                generation: entry.generation,
                resource_slot: None,
            });
        }

        None
    }

    pub fn lookup_converted(
        &mut self,
        source_resource_id: u64,
        source_generation: u64,
        dst_format: Format,
    ) -> Option<Surface> {
        if source_resource_id == 0 {
            return None;
        }

        for entry in &mut self.entries {
            if !entry.valid
                || entry.resource_id != source_resource_id
                || entry.generation != source_generation
                || entry.cache_class != CacheClass::ConvertedImage
                || entry.format != dst_format
            {
                continue;
            }

            self.frame_counter = self.frame_counter.wrapping_add(1);
            entry.last_used_frame = self.frame_counter;
            let start = entry.pixel_offset;
            let end = start + entry.byte_size;
            return Some(Surface {
                width: entry.width,
                height: entry.height,
                stride: entry.stride,
                format: entry.format,
                pixels: self.pixels[start..end].to_vec(),
                depth: None,
                stencil: None,
                state: SurfaceState::empty(),
                resource_id: entry.resource_id,
                generation: entry.generation,
                resource_slot: None,
            });
        }

        None
    }

    pub fn lookup_decoded(
        &mut self,
        resource_id: u64,
        generation: u64,
        dst_format: Format,
    ) -> Option<Surface> {
        if resource_id == 0 {
            return None;
        }

        for entry in &mut self.entries {
            if !entry.valid
                || entry.resource_id != resource_id
                || entry.generation != generation
                || entry.cache_class != CacheClass::DecodedImage
                || entry.format != dst_format
            {
                continue;
            }

            self.frame_counter = self.frame_counter.wrapping_add(1);
            entry.last_used_frame = self.frame_counter;
            let start = entry.pixel_offset;
            let end = start + entry.byte_size;
            return Some(Surface {
                width: entry.width,
                height: entry.height,
                stride: entry.stride,
                format: entry.format,
                pixels: self.pixels[start..end].to_vec(),
                depth: None,
                stencil: None,
                state: SurfaceState::empty(),
                resource_id: entry.resource_id,
                generation: entry.generation,
                resource_slot: None,
            });
        }

        None
    }

    pub fn store_converted(
        &mut self,
        source: &Surface,
        converted: &Surface,
        priority: CachePriority,
    ) -> Result<CacheDecision, CacheDecision> {
        if !source.is_valid()
            || !converted.is_valid()
            || !source.has_resource_identity()
            || source.width != converted.width
            || source.height != converted.height
        {
            return Err(CacheDecision::Reject);
        }

        let mut tagged = converted.clone();
        tagged.set_resource(source.resource_id, source.generation);
        self.store_surface(&tagged, CacheClass::ConvertedImage, priority)
    }

    pub fn store_decoded(
        &mut self,
        desc: &ImageDecodeDesc<'_>,
        decoded: &Surface,
    ) -> Result<CacheDecision, CacheDecision> {
        if desc.resource_id == 0
            || desc.width == 0
            || desc.height == 0
            || !decoded.is_valid()
            || decoded.width != desc.width
            || decoded.height != desc.height
            || decoded.format != desc.format
        {
            return Err(CacheDecision::Reject);
        }

        let mut tagged = decoded.clone();
        tagged.set_resource(desc.resource_id, desc.generation);
        self.store_surface(&tagged, CacheClass::DecodedImage, desc.priority)
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct GlyphAtlasEntry {
    pub glyph_id: u32,
    pub rect: Rect,
    pub pixel_offset: usize,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct GlyphInstance {
    pub glyph_id: u32,
    pub x: i32,
    pub y: i32,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TextGlyph {
    pub glyph_id: u32,
    pub advance_x: i32,
    pub offset_x: i32,
    pub offset_y: i32,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TextLayout<'a> {
    pub baseline_x: i32,
    pub baseline_y: i32,
    pub glyphs: &'a [TextGlyph],
    pub capacity: usize,
}

pub fn layout_glyphs(layout: &TextLayout<'_>) -> FgfxResult<Vec<GlyphInstance>> {
    if layout.glyphs.len() > layout.capacity {
        return Err(FgfxError::no_mem("text layout capacity exceeded"));
    }

    let mut pen_x = layout.baseline_x;
    let mut instances = Vec::with_capacity(layout.glyphs.len());
    for glyph in layout.glyphs {
        instances.push(GlyphInstance {
            glyph_id: glyph.glyph_id,
            x: pen_x + glyph.offset_x,
            y: layout.baseline_y + glyph.offset_y,
        });
        pen_x += glyph.advance_x;
    }

    Ok(instances)
}

#[derive(Clone, Debug)]
pub struct GlyphAtlas {
    pub surface: Surface,
    entries: Vec<GlyphAtlasEntry>,
    capacity: usize,
    cursor_x: u32,
    cursor_y: u32,
    row_height: u32,
}

impl GlyphAtlas {
    pub fn new(width: u32, height: u32, capacity: usize) -> Self {
        Self {
            surface: Surface::new(width, height, Format::A8),
            entries: Vec::with_capacity(capacity),
            capacity,
            cursor_x: 0,
            cursor_y: 0,
            row_height: 0,
        }
    }

    pub fn register(&mut self, registry: &mut ResourceRegistry, flags: u32) -> FgfxResult<()> {
        registry.register_surface(&mut self.surface, ResourceKind::GlyphAtlas, flags)
    }

    pub fn sync_registry(&self, registry: &mut ResourceRegistry) -> FgfxResult<()> {
        registry.sync_surface(&self.surface)
    }

    pub fn query(&self, glyph_id: u32) -> Option<Rect> {
        self.entries
            .iter()
            .find(|entry| entry.glyph_id == glyph_id)
            .map(|entry| entry.rect)
    }

    pub fn allocate(&mut self, glyph_id: u32, width: u32, height: u32) -> FgfxResult<Rect> {
        if let Some(rect) = self.query(glyph_id) {
            return Ok(rect);
        }

        if width == 0
            || height == 0
            || width > self.surface.width
            || height > self.surface.height
            || self.entries.len() == self.capacity
        {
            return Err(FgfxError::no_mem("glyph atlas capacity exceeded"));
        }

        if self.cursor_x + width > self.surface.width {
            self.cursor_x = 0;
            self.cursor_y += self.row_height;
            self.row_height = 0;
        }

        if self.cursor_y + height > self.surface.height {
            return Err(FgfxError::no_mem("glyph atlas is full"));
        }

        let rect = Rect::new(
            self.cursor_x as i32,
            self.cursor_y as i32,
            width as i32,
            height as i32,
        );
        let pixel_offset =
            self.cursor_y as usize * self.surface.stride as usize + self.cursor_x as usize;
        self.entries.push(GlyphAtlasEntry {
            glyph_id,
            rect,
            pixel_offset,
        });
        self.cursor_x += width;
        self.row_height = self.row_height.max(height);
        Ok(rect)
    }

    pub fn upload(
        &mut self,
        glyph_id: u32,
        width: u32,
        height: u32,
        pixels: &[u8],
        stride: u32,
    ) -> FgfxResult<Rect> {
        if stride < width || pixels.len() < stride as usize * height as usize {
            return Err(FgfxError::no_mem("glyph pixels are too small"));
        }

        let rect = self.allocate(glyph_id, width, height)?;
        for y in 0..height as usize {
            let src_start = y * stride as usize;
            let src_end = src_start + width as usize;
            let dst_start = (rect.y as usize + y) * self.surface.stride as usize + rect.x as usize;
            let dst_end = dst_start + width as usize;
            self.surface.pixels[dst_start..dst_end].copy_from_slice(&pixels[src_start..src_end]);
        }
        self.surface.bump_generation();
        Ok(rect)
    }

    pub fn mask_surface(&self, glyph_id: u32) -> Option<(Surface, Rect)> {
        let rect = self.query(glyph_id)?;
        let row_bytes = rect.w as usize;
        let mut surface = Surface::new(rect.w as u32, rect.h as u32, Format::A8);
        for y in 0..rect.h as usize {
            let src_start = (rect.y as usize + y) * self.surface.stride as usize + rect.x as usize;
            let src_end = src_start + row_bytes;
            let dst_start = y * surface.stride as usize;
            let dst_end = dst_start + row_bytes;
            surface.pixels[dst_start..dst_end]
                .copy_from_slice(&self.surface.pixels[src_start..src_end]);
        }
        surface.set_resource(self.surface.resource_id, self.surface.generation);
        Some((surface, Rect::new(0, 0, rect.w, rect.h)))
    }
}

fn read_surface_pixel(surface: &Surface, x: u32, y: u32) -> Color {
    if !surface.is_valid() || x >= surface.width || y >= surface.height {
        return Color::default();
    }

    let offset =
        y as usize * surface.stride as usize + x as usize * surface.format.bytes_per_pixel();
    match surface.format {
        Format::Rgba8888 => Color::rgba(
            surface.pixels[offset],
            surface.pixels[offset + 1],
            surface.pixels[offset + 2],
            surface.pixels[offset + 3],
        ),
        Format::Argb8888 => Color::rgba(
            surface.pixels[offset + 1],
            surface.pixels[offset + 2],
            surface.pixels[offset + 3],
            surface.pixels[offset],
        ),
        Format::Rgb565 => {
            let raw =
                u16::from(surface.pixels[offset]) | (u16::from(surface.pixels[offset + 1]) << 8);
            Color::rgba(
                ((((raw >> 11) & 0x1f) * 255) / 31) as u8,
                ((((raw >> 5) & 0x3f) * 255) / 63) as u8,
                (((raw & 0x1f) * 255) / 31) as u8,
                255,
            )
        }
        Format::A8 => Color::rgba(255, 255, 255, surface.pixels[offset]),
    }
}

fn write_surface_pixel(surface: &mut Surface, x: u32, y: u32, color: Color) {
    if !surface.is_valid() || x >= surface.width || y >= surface.height {
        return;
    }

    let offset =
        y as usize * surface.stride as usize + x as usize * surface.format.bytes_per_pixel();
    match surface.format {
        Format::Rgba8888 => {
            surface.pixels[offset] = color.r;
            surface.pixels[offset + 1] = color.g;
            surface.pixels[offset + 2] = color.b;
            surface.pixels[offset + 3] = color.a;
        }
        Format::Argb8888 => {
            surface.pixels[offset] = color.a;
            surface.pixels[offset + 1] = color.r;
            surface.pixels[offset + 2] = color.g;
            surface.pixels[offset + 3] = color.b;
        }
        Format::Rgb565 => {
            let raw = ((((u16::from(color.r) * 31 + 127) / 255) << 11)
                | (((u16::from(color.g) * 63 + 127) / 255) << 5)
                | ((u16::from(color.b) * 31 + 127) / 255)) as u16;
            surface.pixels[offset] = (raw & 0xff) as u8;
            surface.pixels[offset + 1] = (raw >> 8) as u8;
        }
        Format::A8 => {
            surface.pixels[offset] = color.a;
        }
    }
}

pub fn convert_surface(source: &Surface, dst_format: Format) -> FgfxResult<Surface> {
    if !source.is_valid() {
        return Err(FgfxError::invalid("invalid source surface"));
    }

    let mut converted = Surface::new(source.width, source.height, dst_format);
    for y in 0..source.height {
        for x in 0..source.width {
            write_surface_pixel(&mut converted, x, y, read_surface_pixel(source, x, y));
        }
    }
    Ok(converted)
}

pub type ImageDecodeFn<'a> = dyn Fn(&ImageDecodeDesc<'a>, &mut Surface) -> FgfxResult<()> + 'a;

#[derive(Clone, Copy)]
pub struct ImageDecodeDesc<'a> {
    pub resource_id: u64,
    pub generation: u64,
    pub width: u32,
    pub height: u32,
    pub format: Format,
    pub priority: CachePriority,
    pub decode: &'a ImageDecodeFn<'a>,
}

pub fn decode_image_cached(
    mut cache: Option<&mut ResourceCache>,
    desc: &ImageDecodeDesc<'_>,
    output: &mut Surface,
) -> FgfxResult<CacheDecision> {
    if desc.width == 0 || desc.height == 0 {
        return Err(FgfxError::invalid("invalid image dimensions"));
    }

    if let Some(cache) = cache.as_deref_mut() {
        if desc.resource_id != 0 {
            if let Some(cached) =
                cache.lookup_decoded(desc.resource_id, desc.generation, desc.format)
            {
                *output = cached;
                return Ok(CacheDecision::Bypass);
            }
        }
    }

    if !output.is_valid()
        || output.width != desc.width
        || output.height != desc.height
        || output.format != desc.format
    {
        return Err(FgfxError::invalid("invalid output surface"));
    }

    (desc.decode)(desc, output)?;

    if !output.is_valid()
        || output.width != desc.width
        || output.height != desc.height
        || output.format != desc.format
    {
        return Err(FgfxError::invalid("decoder returned invalid output"));
    }

    if let Some(cache) = cache.as_deref_mut() {
        if desc.resource_id != 0 {
            return match cache.store_decoded(desc, output) {
                Ok(decision) | Err(decision) => Ok(decision),
            };
        }
    }

    Ok(CacheDecision::Bypass)
}
