use crate::{
    region_area, BarrierOp, BarrierPlan, Caps, DisplayList, FgfxError, FgfxResult, Light,
    LightType, Surface, SurfaceState, LIGHT_MAX,
};

pub const FGFX_STATE_STACK_MAX: usize = 32;
pub const FGFX_LAYER_STACK_MAX: usize = 8;
pub const FGFX_STROKE_DASH_MAX: usize = 16;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Format {
    Rgba8888,
    Argb8888,
    Rgb565,
    A8,
}

impl Format {
    pub const fn bytes_per_pixel(self) -> usize {
        match self {
            Self::Rgba8888 | Self::Argb8888 => 4,
            Self::Rgb565 => 2,
            Self::A8 => 1,
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Color {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

impl Color {
    pub const fn rgba(r: u8, g: u8, b: u8, a: u8) -> Self {
        Self { r, g, b, a }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl Rect {
    pub const fn new(x: i32, y: i32, w: i32, h: i32) -> Self {
        Self { x, y, w, h }
    }

    pub fn normalize(self) -> Self {
        let mut rect = self;
        if rect.w < 0 {
            rect.x += rect.w;
            rect.w = -rect.w;
        }
        if rect.h < 0 {
            rect.y += rect.h;
            rect.h = -rect.h;
        }
        rect
    }

    pub fn is_empty(self) -> bool {
        let rect = self.normalize();
        rect.w <= 0 || rect.h <= 0
    }

    pub fn intersection(self, other: Self) -> Self {
        let a = self.normalize();
        let b = other.normalize();
        let x0 = a.x.max(b.x);
        let y0 = a.y.max(b.y);
        let x1 = (a.x + a.w).min(b.x + b.w);
        let y1 = (a.y + a.h).min(b.y + b.h);
        Self {
            x: x0,
            y: y0,
            w: (x1 - x0).max(0),
            h: (y1 - y0).max(0),
        }
    }

    pub fn union(self, other: Self) -> Self {
        let a = self.normalize();
        let b = other.normalize();
        if a.is_empty() {
            return b;
        }
        if b.is_empty() {
            return a;
        }
        let x0 = a.x.min(b.x);
        let y0 = a.y.min(b.y);
        let x1 = (a.x + a.w).max(b.x + b.w);
        let y1 = (a.y + a.h).max(b.y + b.h);
        Self {
            x: x0,
            y: y0,
            w: x1 - x0,
            h: y1 - y0,
        }
    }

    pub fn touches_or_overlaps(self, other: Self) -> bool {
        let a = self.normalize();
        let b = other.normalize();
        !a.is_empty()
            && !b.is_empty()
            && a.x <= b.x + b.w
            && b.x <= a.x + a.w
            && a.y <= b.y + b.h
            && b.y <= a.y + a.h
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StrokeCap {
    Butt,
    Square,
    Round,
}

impl Default for StrokeCap {
    fn default() -> Self {
        Self::Butt
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StrokeJoin {
    Miter,
    Bevel,
    Round,
}

impl Default for StrokeJoin {
    fn default() -> Self {
        Self::Miter
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct StrokeStyle {
    pub thickness: i32,
    pub cap: StrokeCap,
    pub join: StrokeJoin,
    pub miter_limit: i32,
    pub dash: [i32; FGFX_STROKE_DASH_MAX],
    pub dash_count: usize,
    pub dash_phase: i32,
}

impl StrokeStyle {
    pub const fn solid(thickness: i32) -> Self {
        Self {
            thickness,
            cap: StrokeCap::Butt,
            join: StrokeJoin::Miter,
            miter_limit: 4,
            dash: [0; FGFX_STROKE_DASH_MAX],
            dash_count: 0,
            dash_phase: 0,
        }
    }

    pub fn validate(self) -> FgfxResult<Self> {
        if self.thickness <= 0 || self.dash_count > FGFX_STROKE_DASH_MAX {
            return Err(FgfxError::from_static("invalid stroke style"));
        }

        if self.dash_count > 0 && (self.dash_count & 1) != 0 {
            return Err(FgfxError::from_static("invalid dash pattern"));
        }

        for length in self.dash.iter().take(self.dash_count) {
            if *length <= 0 {
                return Err(FgfxError::from_static("invalid dash length"));
            }
        }

        Ok(self)
    }

    pub fn has_dash(self) -> bool {
        self.dash_count > 0
    }
}

impl Default for StrokeStyle {
    fn default() -> Self {
        Self::solid(1)
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct CornerRadii {
    pub top_left: i32,
    pub top_right: i32,
    pub bottom_right: i32,
    pub bottom_left: i32,
}

impl CornerRadii {
    pub const fn uniform(radius: i32) -> Self {
        Self {
            top_left: radius,
            top_right: radius,
            bottom_right: radius,
            bottom_left: radius,
        }
    }

    pub fn normalized(self, rect: Rect) -> Self {
        let max_radius = rect.normalize().w.min(rect.normalize().h).max(0) / 2;
        Self {
            top_left: self.top_left.max(0).min(max_radius),
            top_right: self.top_right.max(0).min(max_radius),
            bottom_right: self.bottom_right.max(0).min(max_radius),
            bottom_left: self.bottom_left.max(0).min(max_radius),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Transform2d {
    pub m00: i32,
    pub m01: i32,
    pub m02: i32,
    pub m10: i32,
    pub m11: i32,
    pub m12: i32,
}

impl Transform2d {
    pub const fn identity() -> Self {
        Self {
            m00: 1 << 16,
            m01: 0,
            m02: 0,
            m10: 0,
            m11: 1 << 16,
            m12: 0,
        }
    }

    pub fn multiply(self, rhs: Self) -> Self {
        Self {
            m00: (((self.m00 as i64 * rhs.m00 as i64) + (self.m01 as i64 * rhs.m10 as i64)) >> 16)
                as i32,
            m01: (((self.m00 as i64 * rhs.m01 as i64) + (self.m01 as i64 * rhs.m11 as i64)) >> 16)
                as i32,
            m02: ((((self.m00 as i64 * rhs.m02 as i64) + (self.m01 as i64 * rhs.m12 as i64)) >> 16)
                as i32)
                + self.m02,
            m10: (((self.m10 as i64 * rhs.m00 as i64) + (self.m11 as i64 * rhs.m10 as i64)) >> 16)
                as i32,
            m11: (((self.m10 as i64 * rhs.m01 as i64) + (self.m11 as i64 * rhs.m11 as i64)) >> 16)
                as i32,
            m12: ((((self.m10 as i64 * rhs.m02 as i64) + (self.m11 as i64 * rhs.m12 as i64)) >> 16)
                as i32)
                + self.m12,
        }
    }

    pub fn invert(self) -> Option<Self> {
        let det = self.m00 as i64 * self.m11 as i64 - self.m01 as i64 * self.m10 as i64;
        if det == 0 {
            return None;
        }

        let m00 = ((self.m11 as i64) << 32) / det;
        let m01 = -(((self.m01 as i64) << 32) / det);
        let m10 = -(((self.m10 as i64) << 32) / det);
        let m11 = ((self.m00 as i64) << 32) / det;
        let m02 = -(((m00 * self.m02 as i64) + (m01 * self.m12 as i64)) >> 16);
        let m12 = -(((m10 * self.m02 as i64) + (m11 * self.m12 as i64)) >> 16);
        Some(Self {
            m00: m00 as i32,
            m01: m01 as i32,
            m02: m02 as i32,
            m10: m10 as i32,
            m11: m11 as i32,
            m12: m12 as i32,
        })
    }

    fn apply_x(self, x: i64, y: i64) -> i64 {
        ((self.m00 as i64 * x) >> 16) + ((self.m01 as i64 * y) >> 16) + self.m02 as i64
    }

    fn apply_y(self, x: i64, y: i64) -> i64 {
        ((self.m10 as i64 * x) >> 16) + ((self.m11 as i64 * y) >> 16) + self.m12 as i64
    }

    pub fn rect_bounds(self, rect: Rect) -> Rect {
        if rect.w <= 0 || rect.h <= 0 {
            return Rect::default();
        }

        let x0 = (rect.x as i64) << 16;
        let y0 = (rect.y as i64) << 16;
        let x1 = ((rect.x + rect.w) as i64) << 16;
        let y1 = ((rect.y + rect.h) as i64) << 16;
        let points = [
            (self.apply_x(x0, y0), self.apply_y(x0, y0)),
            (self.apply_x(x1, y0), self.apply_y(x1, y0)),
            (self.apply_x(x0, y1), self.apply_y(x0, y1)),
            (self.apply_x(x1, y1), self.apply_y(x1, y1)),
        ];
        let min_x = points.iter().map(|p| p.0).min().unwrap();
        let max_x = points.iter().map(|p| p.0).max().unwrap();
        let min_y = points.iter().map(|p| p.1).min().unwrap();
        let max_y = points.iter().map(|p| p.1).max().unwrap();
        let floor = |v: i64| (v >> 16).clamp(i32::MIN as i64, i32::MAX as i64) as i32;
        let ceil = |v: i64| ((v + 0xffff) >> 16).clamp(i32::MIN as i64, i32::MAX as i64) as i32;
        let x = floor(min_x);
        let y = floor(min_y);
        Rect::new(x, y, ceil(max_x) - x, ceil(max_y) - y)
    }
}

impl Default for Transform2d {
    fn default() -> Self {
        Self::identity()
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct RenderState2d {
    pub clip: Rect,
    pub transform: Transform2d,
    pub opacity: u8,
}

impl Default for RenderState2d {
    fn default() -> Self {
        Self {
            clip: Rect::new(0, 0, i32::MAX, i32::MAX),
            transform: Transform2d::identity(),
            opacity: 255,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Region {
    pub rects: Vec<Rect>,
    pub capacity: usize,
    pub overflow: bool,
}

impl Region {
    pub fn new(capacity: usize) -> Self {
        let rects = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };

        Self {
            rects,
            capacity,
            overflow: false,
        }
    }

    pub fn unlimited() -> Self {
        Self {
            rects: Vec::new(),
            capacity: usize::MAX,
            overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.rects.clear();
        self.overflow = false;
    }

    pub fn bounds(&self) -> Rect {
        self.rects
            .iter()
            .copied()
            .reduce(Rect::union)
            .unwrap_or_default()
    }

    fn fallback_union(&mut self, rect: Rect) {
        self.overflow = true;
        if self.capacity == 0 {
            self.rects.clear();
            return;
        }

        let bounds = self.bounds().union(rect);
        self.rects.clear();
        self.rects.push(bounds);
    }

    pub fn add_rect(&mut self, rect: Rect) {
        let rect = rect.normalize();
        if rect.is_empty() {
            return;
        }

        if let Some(index) = self
            .rects
            .iter()
            .position(|existing| existing.touches_or_overlaps(rect))
        {
            self.rects[index] = self.rects[index].union(rect);
            let mut i = index + 1;
            while i < self.rects.len() {
                if self.rects[index].touches_or_overlaps(self.rects[i]) {
                    self.rects[index] = self.rects[index].union(self.rects[i]);
                    self.rects.remove(i);
                } else {
                    i += 1;
                }
            }
            return;
        }

        if self.rects.len() == self.capacity {
            self.fallback_union(rect);
            return;
        }

        self.rects.push(rect);
    }

    pub(crate) fn append_tile(&mut self, tile: Rect, fallback: Rect) {
        let tile = tile.normalize();
        if tile.is_empty() || self.overflow || self.rects.contains(&tile) {
            return;
        }

        if self.rects.len() == self.capacity {
            self.overflow = true;
            self.rects.clear();
            if self.capacity > 0 && !fallback.is_empty() {
                self.rects.push(fallback);
            }
            return;
        }

        self.rects.push(tile);
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TilePolicy {
    pub tile_width: u32,
    pub tile_height: u32,
}

impl Default for TilePolicy {
    fn default() -> Self {
        Self {
            tile_width: 64,
            tile_height: 64,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlannedBackend {
    Soft,
    Native,
    Mixed,
}

impl Default for PlannedBackend {
    fn default() -> Self {
        Self::Soft
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlanOutcome {
    NativeHardware,
    DecomposedHardware,
    ConvertThenHardware,
    SoftwareFallback,
    SoftwareOp,
    Unsupported,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct CostEstimate {
    pub cpu_cycles: u64,
    pub gpu_cycles: u64,
    pub bus_bytes_read: u64,
    pub bus_bytes_written: u64,
    pub submit_count: u32,
    pub barrier_count: u32,
    pub temporary_bytes: u32,
    pub command_bytes: u32,
    pub cache_flush_bytes: u32,
    pub cache_invalidate_bytes: u32,
    pub quality_loss: u32,
}

impl CostEstimate {
    pub fn conservative(list: &DisplayList, target: &Surface, plan: &FramePlan) -> Self {
        Self::from_plan(list, target, plan, 120, 12, 80)
    }

    pub fn soft_reference(list: &DisplayList, target: &Surface, plan: &FramePlan) -> Self {
        Self::from_plan(list, target, plan, 96, 10, 64)
    }

    fn from_plan(
        list: &DisplayList,
        target: &Surface,
        plan: &FramePlan,
        op_cycles: u64,
        pixel_cycles: u64,
        barrier_cycles: u64,
    ) -> Self {
        let dirty_area = region_area(&plan.dirty);
        let bytes_per_pixel = target.format.bytes_per_pixel() as u64;
        let dirty_bytes = dirty_area * bytes_per_pixel;

        Self {
            cpu_cycles: list.commands.len() as u64 * op_cycles
                + dirty_area * pixel_cycles
                + plan.barriers.ops.len() as u64 * barrier_cycles,
            gpu_cycles: 0,
            bus_bytes_read: dirty_bytes,
            bus_bytes_written: dirty_bytes,
            submit_count: u32::from(!list.commands.is_empty()),
            barrier_count: plan.barriers.ops.len() as u32,
            temporary_bytes: 0,
            command_bytes: list.commands.len() as u32 * 32,
            cache_flush_bytes: if plan.barriers.ops.contains(&BarrierOp::FlushCpu) {
                dirty_bytes as u32
            } else {
                0
            },
            cache_invalidate_bytes: if plan.barriers.ops.contains(&BarrierOp::InvalidateCpu) {
                dirty_bytes as u32
            } else {
                0
            },
            quality_loss: 0,
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PlanOutcomeCounts {
    pub native_hardware: u32,
    pub decomposed_hardware: u32,
    pub convert_then_hardware: u32,
    pub software_fallback: u32,
    pub software_op: u32,
    pub unsupported: u32,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RenderPassKind {
    Native,
    Software,
    Unsupported,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FallbackKind {
    None,
    OrderedDirectSoftware,
    IndependentPrerender,
    ReadbackRequired,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CacheClass {
    FallbackSurface,
    ConvertedImage,
    DecodedImage,
    GlyphAtlas,
    Mask,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CachePriority {
    Transient,
    Normal,
    Pinned,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CacheDecision {
    Store,
    Bypass,
    Reject,
    EvictAndStore,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CachePolicy {
    pub cache_class: CacheClass,
    pub default_priority: CachePriority,
    pub byte_budget: usize,
    pub entry_budget: usize,
    pub allow_evict: bool,
    pub allow_store: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct RenderPass {
    pub kind: RenderPassKind,
    pub outcome: PlanOutcome,
    pub first_op: u32,
    pub op_count: u32,
    pub bounds: Rect,
    pub cost: CostEstimate,
    pub barrier_first: u32,
    pub barrier_count: u32,
    pub fallback: FallbackKind,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum FallbackCacheHint {
    #[default]
    None,
    StaticCommand,
    ExternalResourceDependent,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackSurface {
    pub id: u32,
    pub bounds: Rect,
    pub format: Format,
    pub stride: u32,
    pub estimated_bytes: u32,
    pub producer_pass_index: u32,
    pub composite_pass_index: u32,
    pub cache_hint: FallbackCacheHint,
    pub cache_key: u64,
    pub cache_key_stable: bool,
    pub dependent_resource_id: u64,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct SyntheticComposite {
    pub source_surface_id: u32,
    pub target_bounds: Rect,
    pub blend: Blend,
    pub insert_after_op: u32,
    pub eligible_backend: PlannedBackend,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FramePlanLimits {
    pub dirty_capacity: usize,
    pub tile_capacity: usize,
    pub barrier_capacity: usize,
    pub pass_capacity: usize,
    pub fallback_surface_capacity: usize,
    pub composite_capacity: usize,
}

impl Default for FramePlanLimits {
    fn default() -> Self {
        Self {
            dirty_capacity: usize::MAX,
            tile_capacity: usize::MAX,
            barrier_capacity: 16,
            pass_capacity: usize::MAX,
            fallback_surface_capacity: usize::MAX,
            composite_capacity: usize::MAX,
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct FramePlanStats {
    pub op_count: u32,
    pub native_ops: u32,
    pub soft_ops: u32,
    pub unsupported_ops: u32,
    pub pass_count: u32,
    pub fallback_independent: u32,
    pub fallback_ordered_direct: u32,
    pub fallback_readback: u32,
    pub layer_pass_count: u32,
    pub layer_fallback_count: u32,
    pub cacheable_fallback_count: u32,
    pub resource_dependent_fallback_count: u32,
    pub submit_count: u32,
    pub barrier_count: u32,
    pub estimated_submit_count: u32,
    pub estimated_barrier_count: u32,
    pub dirty_overflow: bool,
    pub tile_overflow: bool,
    pub barrier_overflow: bool,
    pub pass_overflow: bool,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub fallback_surface_overflow: bool,
    pub synthetic_composite_overflow: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FramePlan {
    pub dirty: Region,
    pub tiles: Region,
    pub barriers: BarrierPlan,
    pub passes: Vec<RenderPass>,
    pub fallback_surfaces: Vec<FallbackSurface>,
    pub synthetic_composites: Vec<SyntheticComposite>,
    pub caps: Caps,
    pub backend_kind: PlannedBackend,
    pub stats: FramePlanStats,
    pub planned_surface_state: SurfaceState,
    pub cost: CostEstimate,
    pub outcomes: PlanOutcomeCounts,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Point {
    pub x: i32,
    pub y: i32,
}

impl Point {
    pub const fn new(x: i32, y: i32) -> Self {
        Self { x, y }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Blend {
    Replace,
    SrcOver,
    Add,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AlphaMode {
    Straight,
    Premultiplied,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Filter {
    Nearest,
    Bilinear,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TextureWrap {
    Clamp,
    Repeat,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DepthClipMode {
    Canonical,
    Clamp,
    Disabled,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Primitive {
    Points,
    Lines,
    Triangles,
    TriangleStrip,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Cull {
    None,
    Back,
    Front,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DepthFunc {
    Always,
    Less,
    LessEqual,
    Equal,
    NotEqual,
    Greater,
    GreaterEqual,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CompareFunc {
    Always,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum StencilOp {
    Keep,
    Zero,
    Replace,
    Incr,
    Decr,
    Invert,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ColorWriteMask(pub u8);

impl ColorWriteMask {
    pub const R: Self = Self(1 << 0);
    pub const G: Self = Self(1 << 1);
    pub const B: Self = Self(1 << 2);
    pub const A: Self = Self(1 << 3);
    pub const ALL: Self = Self(Self::R.0 | Self::G.0 | Self::B.0 | Self::A.0);
}

impl Default for ColorWriteMask {
    fn default() -> Self {
        Self::ALL
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct StencilState {
    pub enabled: bool,
    pub func: CompareFunc,
    pub reference: u8,
    pub read_mask: u8,
    pub write_mask: u8,
    pub fail_op: StencilOp,
    pub depth_fail_op: StencilOp,
    pub pass_op: StencilOp,
}

impl Default for StencilState {
    fn default() -> Self {
        Self {
            enabled: false,
            func: CompareFunc::Always,
            reference: 0,
            read_mask: 0xff,
            write_mask: 0xff,
            fail_op: StencilOp::Keep,
            depth_fail_op: StencilOp::Keep,
            pass_op: StencilOp::Keep,
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Viewport {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl Viewport {
    pub const fn new(x: i32, y: i32, w: i32, h: i32) -> Self {
        Self { x, y, w, h }
    }

    pub const fn is_default(self) -> bool {
        self.w <= 0 && self.h <= 0
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SamplerState {
    pub filter: Filter,
    pub wrap_u: TextureWrap,
    pub wrap_v: TextureWrap,
}

impl Default for SamplerState {
    fn default() -> Self {
        Self {
            filter: Filter::Bilinear,
            wrap_u: TextureWrap::Clamp,
            wrap_v: TextureWrap::Clamp,
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct RenderState3d {
    pub cull: Cull,
    pub depth_func: DepthFunc,
    pub depth_write: bool,
    pub blend: Blend,
    pub color_write_mask: ColorWriteMask,
    pub stencil: StencilState,
    pub viewport: Viewport,
    pub depth_min: f32,
    pub depth_max: f32,
    pub sampler: SamplerState,
    pub depth_clip_mode: DepthClipMode,
    pub depth_clip: bool,
    pub ambient_light: Color,
    pub lights: Vec<Light>,
}

impl Default for RenderState3d {
    fn default() -> Self {
        Self {
            cull: Cull::None,
            depth_func: DepthFunc::Always,
            depth_write: false,
            blend: Blend::Replace,
            color_write_mask: ColorWriteMask::ALL,
            stencil: StencilState::default(),
            viewport: Viewport::default(),
            depth_min: 0.0,
            depth_max: 1.0,
            sampler: SamplerState::default(),
            depth_clip_mode: DepthClipMode::Canonical,
            depth_clip: false,
            ambient_light: Color::rgba(0, 0, 0, 255),
            lights: Vec::new(),
        }
    }
}

impl RenderState3d {
    pub fn validate(&self) -> FgfxResult<()> {
        if self.viewport.w < 0 || self.viewport.h < 0 || self.depth_min > self.depth_max {
            return Err(FgfxError::from_static("invalid 3d viewport or depth range"));
        }
        if self.lights.len() > LIGHT_MAX {
            return Err(FgfxError::from_static("too many lights"));
        }
        for light in &self.lights {
            if light.kind == LightType::Point && light.range <= 0.0 {
                return Err(FgfxError::from_static("point light range must be positive"));
            }
        }
        Ok(())
    }
}
