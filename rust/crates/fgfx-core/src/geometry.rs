//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::error::*;
use super::resources::*;
use super::types::*;
use crate::Command;

#[derive(Clone, Copy, Debug)]
pub struct Vertex {
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub w: f32,
    pub u: f32,
    pub v: f32,
    pub color: Color,
    pub normal_x: f32,
    pub normal_y: f32,
    pub normal_z: f32,
}

impl Vertex {
    pub const fn new(x: f32, y: f32, z: f32, color: Color) -> Self {
        Self {
            x,
            y,
            z,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color,
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        }
    }
}

pub const LIGHT_MAX: usize = 4;
pub const VERTEX_STREAM_MAX: usize = 4;
pub const VERTEX_ATTRIBUTE_MAX: usize = 8;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum VertexAttribute {
    Position,
    Texcoord0,
    Color0,
    Normal,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum VertexFormat {
    Float2,
    Float3,
    Float4,
    U8x4Unorm,
}

impl VertexFormat {
    pub const fn size(self) -> usize {
        match self {
            Self::Float2 => 8,
            Self::Float3 => 12,
            Self::Float4 => 16,
            Self::U8x4Unorm => 4,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct VertexAttributeDesc {
    pub attribute: VertexAttribute,
    pub format: VertexFormat,
    pub stream_index: usize,
    pub offset: usize,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct VertexStream {
    pub data: Vec<u8>,
    pub stride: usize,
}

impl VertexStream {
    pub fn new(data: Vec<u8>, stride: usize) -> Self {
        Self { data, stride }
    }
}

#[derive(Clone, Debug)]
pub struct VertexArray {
    pub primitive: Primitive,
    pub streams: Vec<VertexStream>,
    pub attributes: Vec<VertexAttributeDesc>,
    pub vertex_count: usize,
    pub index_buffer: Option<IndexBuffer>,
}

fn read_f32_le(bytes: &[u8]) -> f32 {
    f32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]])
}

fn f32_unorm_to_u8(value: f32) -> u8 {
    if value <= 0.0 {
        0
    } else if value >= 1.0 {
        255
    } else {
        (value * 255.0).round() as u8
    }
}

impl VertexArray {
    pub fn new(
        primitive: Primitive,
        streams: Vec<VertexStream>,
        attributes: Vec<VertexAttributeDesc>,
        vertex_count: usize,
        index_buffer: Option<IndexBuffer>,
    ) -> Self {
        Self {
            primitive,
            streams,
            attributes,
            vertex_count,
            index_buffer,
        }
    }

    pub fn validate(&self) -> FgfxResult<()> {
        if self.vertex_count == 0 {
            return Err(FgfxError::invalid("vertex array is empty"));
        }
        if self.streams.is_empty() || self.streams.len() > VERTEX_STREAM_MAX {
            return Err(FgfxError::invalid("invalid vertex stream count"));
        }
        if self.attributes.is_empty() || self.attributes.len() > VERTEX_ATTRIBUTE_MAX {
            return Err(FgfxError::invalid("invalid vertex attribute count"));
        }
        for stream in &self.streams {
            if stream.data.is_empty() || stream.stride == 0 {
                return Err(FgfxError::invalid("invalid vertex stream"));
            }
            if stream.data.len() < stream.stride.saturating_mul(self.vertex_count) {
                return Err(FgfxError::no_mem("vertex stream is too small"));
            }
        }

        let mut has_position = false;
        for attr in &self.attributes {
            if attr.stream_index >= self.streams.len() {
                return Err(FgfxError::invalid("vertex attribute stream out of range"));
            }
            let stream = &self.streams[attr.stream_index];
            if attr.offset.saturating_add(attr.format.size()) > stream.stride {
                return Err(FgfxError::invalid("vertex attribute exceeds stride"));
            }
            match attr.attribute {
                VertexAttribute::Position => {
                    if !matches!(
                        attr.format,
                        VertexFormat::Float2 | VertexFormat::Float3 | VertexFormat::Float4
                    ) {
                        return Err(FgfxError::invalid("position attribute must be float"));
                    }
                    has_position = true;
                }
                VertexAttribute::Texcoord0 => {
                    if attr.format != VertexFormat::Float2 {
                        return Err(FgfxError::invalid("texcoord attribute must be float2"));
                    }
                }
                VertexAttribute::Color0 => {
                    if !matches!(attr.format, VertexFormat::Float4 | VertexFormat::U8x4Unorm) {
                        return Err(FgfxError::invalid("color attribute has invalid format"));
                    }
                }
                VertexAttribute::Normal => {
                    if attr.format != VertexFormat::Float3 {
                        return Err(FgfxError::invalid("normal attribute must be float3"));
                    }
                }
            }
        }
        if !has_position {
            return Err(FgfxError::invalid("vertex array missing position"));
        }
        if let Some(indices) = &self.index_buffer {
            if indices.is_empty() {
                return Err(FgfxError::invalid("vertex array index buffer is empty"));
            }
            let out_of_range = match &indices.data {
                IndexData::U16(values) => values
                    .iter()
                    .any(|index| usize::from(*index) >= self.vertex_count),
                IndexData::U32(values) => values
                    .iter()
                    .any(|index| usize::try_from(*index).map_or(true, |i| i >= self.vertex_count)),
            };
            if out_of_range {
                return Err(FgfxError::invalid("vertex array index out of range"));
            }
        }
        Ok(())
    }

    pub fn decode_vertex(&self, index: usize) -> Option<Vertex> {
        if index >= self.vertex_count {
            return None;
        }
        let mut vertex = Vertex::new(0.0, 0.0, 0.0, Color::rgba(255, 255, 255, 255));
        for attr in &self.attributes {
            let stream = self.streams.get(attr.stream_index)?;
            let start = index.checked_mul(stream.stride)?.checked_add(attr.offset)?;
            let end = start.checked_add(attr.format.size())?;
            let bytes = stream.data.get(start..end)?;
            match attr.format {
                VertexFormat::Float2 => {
                    let f0 = read_f32_le(&bytes[0..4]);
                    let f1 = read_f32_le(&bytes[4..8]);
                    match attr.attribute {
                        VertexAttribute::Position => {
                            vertex.x = f0;
                            vertex.y = f1;
                            vertex.z = 0.0;
                            vertex.w = 1.0;
                        }
                        VertexAttribute::Texcoord0 => {
                            vertex.u = f0;
                            vertex.v = f1;
                        }
                        _ => {}
                    }
                }
                VertexFormat::Float3 => {
                    let f0 = read_f32_le(&bytes[0..4]);
                    let f1 = read_f32_le(&bytes[4..8]);
                    let f2 = read_f32_le(&bytes[8..12]);
                    match attr.attribute {
                        VertexAttribute::Position => {
                            vertex.x = f0;
                            vertex.y = f1;
                            vertex.z = f2;
                            vertex.w = 1.0;
                        }
                        VertexAttribute::Normal => {
                            vertex.normal_x = f0;
                            vertex.normal_y = f1;
                            vertex.normal_z = f2;
                        }
                        _ => {}
                    }
                }
                VertexFormat::Float4 => {
                    let f0 = read_f32_le(&bytes[0..4]);
                    let f1 = read_f32_le(&bytes[4..8]);
                    let f2 = read_f32_le(&bytes[8..12]);
                    let f3 = read_f32_le(&bytes[12..16]);
                    match attr.attribute {
                        VertexAttribute::Position => {
                            vertex.x = f0;
                            vertex.y = f1;
                            vertex.z = f2;
                            vertex.w = f3;
                        }
                        VertexAttribute::Color0 => {
                            vertex.color = Color::rgba(
                                f32_unorm_to_u8(f0),
                                f32_unorm_to_u8(f1),
                                f32_unorm_to_u8(f2),
                                f32_unorm_to_u8(f3),
                            );
                        }
                        _ => {}
                    }
                }
                VertexFormat::U8x4Unorm => {
                    if attr.attribute == VertexAttribute::Color0 {
                        vertex.color = Color::rgba(bytes[0], bytes[1], bytes[2], bytes[3]);
                    }
                }
            }
        }
        Some(vertex)
    }

    pub fn decode_vertices(&self) -> FgfxResult<Vec<Vertex>> {
        self.validate()?;
        (0..self.vertex_count)
            .map(|index| {
                self.decode_vertex(index)
                    .ok_or_else(|| FgfxError::invalid("failed to decode vertex array"))
            })
            .collect()
    }

    pub fn indices_u32(&self) -> Vec<u32> {
        self.index_buffer
            .as_ref()
            .map(IndexBuffer::to_u32_vec)
            .unwrap_or_default()
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LightType {
    Directional,
    Point,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Light {
    pub kind: LightType,
    pub color: Color,
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub range: f32,
}

impl Light {
    pub const fn directional(x: f32, y: f32, z: f32, color: Color) -> Self {
        Self {
            kind: LightType::Directional,
            color,
            x,
            y,
            z,
            range: 0.0,
        }
    }

    pub const fn point(x: f32, y: f32, z: f32, range: f32, color: Color) -> Self {
        Self {
            kind: LightType::Point,
            color,
            x,
            y,
            z,
            range,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum IndexType {
    U16,
    U32,
}

impl IndexType {
    pub const fn bytes(self) -> usize {
        match self {
            Self::U16 => 2,
            Self::U32 => 4,
        }
    }
}

#[derive(Clone, Debug)]
pub struct VertexBuffer {
    pub vertices: Vec<Vertex>,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
}

impl VertexBuffer {
    pub fn new(vertices: Vec<Vertex>) -> Self {
        Self {
            vertices,
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1).max(1);
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }
}

#[derive(Clone, Debug)]
pub enum IndexData {
    U16(Vec<u16>),
    U32(Vec<u32>),
}

#[derive(Clone, Debug)]
pub struct IndexBuffer {
    pub data: IndexData,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
}

impl IndexBuffer {
    pub fn u16(indices: Vec<u16>) -> Self {
        Self {
            data: IndexData::U16(indices),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn u32(indices: Vec<u32>) -> Self {
        Self {
            data: IndexData::U32(indices),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn index_type(&self) -> IndexType {
        match self.data {
            IndexData::U16(_) => IndexType::U16,
            IndexData::U32(_) => IndexType::U32,
        }
    }

    pub fn len(&self) -> usize {
        match &self.data {
            IndexData::U16(indices) => indices.len(),
            IndexData::U32(indices) => indices.len(),
        }
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    pub fn to_u32_vec(&self) -> Vec<u32> {
        match &self.data {
            IndexData::U16(indices) => indices.iter().map(|index| *index as u32).collect(),
            IndexData::U32(indices) => indices.clone(),
        }
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1).max(1);
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }
}

#[derive(Clone, Debug)]
pub struct Mesh {
    pub primitive: Primitive,
    pub vertex_buffer: VertexBuffer,
    pub index_buffer: Option<IndexBuffer>,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
}

impl Mesh {
    pub fn new(primitive: Primitive, vertices: Vec<Vertex>, indices: Option<IndexBuffer>) -> Self {
        Self {
            primitive,
            vertex_buffer: VertexBuffer::new(vertices),
            index_buffer: indices,
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn validate(&self) -> FgfxResult<()> {
        if self.vertex_buffer.vertices.is_empty() {
            return Err(FgfxError::invalid("mesh vertex buffer is empty"));
        }
        if let Some(buffer) = &self.index_buffer {
            if buffer.is_empty() {
                return Err(FgfxError::invalid("mesh index buffer is empty"));
            }
            let vertex_count = self.vertex_buffer.vertices.len();
            let out_of_range = match &buffer.data {
                IndexData::U16(indices) => indices
                    .iter()
                    .any(|index| usize::from(*index) >= vertex_count),
                IndexData::U32(indices) => indices
                    .iter()
                    .any(|index| usize::try_from(*index).map_or(true, |i| i >= vertex_count)),
            };
            if out_of_range {
                return Err(FgfxError::invalid("mesh index out of range"));
            }
        }
        Ok(())
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1).max(1);
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }

    pub fn as_draw_vertices(
        &self,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Command {
        Command::DrawVertices {
            primitive: self.primitive,
            vertices: self.vertex_buffer.vertices.clone(),
            indices: self
                .index_buffer
                .as_ref()
                .map(IndexBuffer::to_u32_vec)
                .unwrap_or_default(),
            texture,
            mvp,
            state,
        }
    }

    pub fn as_draw_vertices_material(
        &self,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Command {
        Command::DrawVerticesMaterial {
            primitive: self.primitive,
            vertices: self.vertex_buffer.vertices.clone(),
            indices: self
                .index_buffer
                .as_ref()
                .map(IndexBuffer::to_u32_vec)
                .unwrap_or_default(),
            material,
            mvp,
            state,
        }
    }
}

#[derive(Clone, Debug)]
pub struct Texture {
    pub surface: Option<Surface>,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
}

impl Texture {
    pub fn new(surface: Surface) -> Self {
        Self {
            surface: Some(surface),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        }
    }

    pub fn from_render_target(surface: &Surface) -> FgfxResult<Self> {
        if !surface.is_valid() || !surface.has_resource_identity() {
            return Err(FgfxError::invalid("invalid render target surface"));
        }

        let mut texture = Self::new(surface.clone());
        texture.resource_id = surface.resource_id;
        texture.generation = surface.generation;
        texture.resource_slot = surface.resource_slot;
        Ok(texture)
    }

    pub fn refresh_from_render_target(&mut self, surface: &Surface) -> FgfxResult<()> {
        if !surface.is_valid() || !surface.has_resource_identity() {
            return Err(FgfxError::invalid("invalid render target surface"));
        }

        self.surface = Some(surface.clone());
        self.resource_id = surface.resource_id;
        self.generation = surface.generation;
        self.resource_slot = surface.resource_slot;
        Ok(())
    }

    pub fn validate(&self) -> FgfxResult<()> {
        match &self.surface {
            Some(surface) if surface.is_valid() => Ok(()),
            _ => Err(FgfxError::invalid("invalid texture surface")),
        }
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1).max(1);
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MaterialMode {
    VertexColor,
    SolidColor,
    Textured,
    TexturedVertexColor,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MaterialShading {
    Unlit,
    Lambert,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Transform3d {
    pub model: [f32; 16],
    pub view: [f32; 16],
    pub projection: [f32; 16],
    pub normal_matrix: Option<[f32; 9]>,
}

fn identity_matrix4() -> [f32; 16] {
    [
        1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0,
    ]
}

fn matrix4_mul(a: &[f32; 16], b: &[f32; 16]) -> [f32; 16] {
    let mut out = [0.0f32; 16];
    for col in 0..4 {
        for row in 0..4 {
            let mut value = 0.0;
            for k in 0..4 {
                value += a[k * 4 + row] * b[col * 4 + k];
            }
            out[col * 4 + row] = value;
        }
    }
    out
}

fn inverse_transpose3_from_model(model: &[f32; 16]) -> Option<[f32; 9]> {
    let a00 = model[0];
    let a01 = model[4];
    let a02 = model[8];
    let a10 = model[1];
    let a11 = model[5];
    let a12 = model[9];
    let a20 = model[2];
    let a21 = model[6];
    let a22 = model[10];
    let c00 = a11 * a22 - a12 * a21;
    let c01 = -(a10 * a22 - a12 * a20);
    let c02 = a10 * a21 - a11 * a20;
    let c10 = -(a01 * a22 - a02 * a21);
    let c11 = a00 * a22 - a02 * a20;
    let c12 = -(a00 * a21 - a01 * a20);
    let c20 = a01 * a12 - a02 * a11;
    let c21 = -(a00 * a12 - a02 * a10);
    let c22 = a00 * a11 - a01 * a10;
    let det = a00 * c00 + a01 * c01 + a02 * c02;
    if det.abs() <= 0.000_001 {
        return None;
    }
    let inv_det = 1.0 / det;
    Some([
        c00 * inv_det,
        c10 * inv_det,
        c20 * inv_det,
        c01 * inv_det,
        c11 * inv_det,
        c21 * inv_det,
        c02 * inv_det,
        c12 * inv_det,
        c22 * inv_det,
    ])
}

impl Transform3d {
    pub fn identity() -> Self {
        Self {
            model: identity_matrix4(),
            view: identity_matrix4(),
            projection: identity_matrix4(),
            normal_matrix: None,
        }
    }

    pub fn validate(&self) -> FgfxResult<()> {
        if !self.model.iter().all(|v| v.is_finite())
            || !self.view.iter().all(|v| v.is_finite())
            || !self.projection.iter().all(|v| v.is_finite())
            || !self
                .normal_matrix
                .as_ref()
                .map_or(true, |matrix| matrix.iter().all(|v| v.is_finite()))
        {
            return Err(FgfxError::invalid("invalid transform matrix"));
        }
        Ok(())
    }

    pub fn compose_mvp(&self) -> [f32; 16] {
        matrix4_mul(&self.projection, &matrix4_mul(&self.view, &self.model))
    }

    pub fn normal_matrix_for(&self, material: Option<&Material>) -> FgfxResult<Option<[f32; 9]>> {
        if !matches!(material.map(|m| m.shading), Some(MaterialShading::Lambert)) {
            return Ok(self.normal_matrix);
        }
        if let Some(matrix) = self.normal_matrix {
            return Ok(Some(matrix));
        }
        inverse_transpose3_from_model(&self.model)
            .map(Some)
            .ok_or_else(|| FgfxError::invalid("singular model matrix for Lambert material"))
    }
}

#[derive(Clone, Debug)]
pub struct Material {
    pub mode: MaterialMode,
    pub base_color: Color,
    pub texture: Option<Texture>,
    pub sampler: SamplerState,
    pub resource_id: u64,
    pub generation: u64,
    pub resource_slot: Option<usize>,
    pub shading: MaterialShading,
}

impl Material {
    pub fn new(mode: MaterialMode, base_color: Color, texture: Option<Texture>) -> Self {
        Self {
            mode,
            base_color,
            texture,
            sampler: SamplerState::default(),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
            shading: MaterialShading::Unlit,
        }
    }

    pub fn validate(&self) -> FgfxResult<()> {
        match self.shading {
            MaterialShading::Unlit | MaterialShading::Lambert => {}
        }

        match self.mode {
            MaterialMode::VertexColor | MaterialMode::SolidColor => Ok(()),
            MaterialMode::Textured | MaterialMode::TexturedVertexColor => self
                .texture
                .as_ref()
                .ok_or_else(|| FgfxError::invalid("textured material has no texture"))
                .and_then(Texture::validate),
        }
    }

    pub fn set_resource(&mut self, resource_id: u64, generation: u64) {
        self.resource_id = resource_id;
        self.generation = generation;
        self.resource_slot = None;
    }

    pub fn bump_generation(&mut self) {
        self.generation = self.generation.wrapping_add(1).max(1);
    }

    pub fn has_resource_identity(&self) -> bool {
        self.resource_id != 0
    }
}
