#![forbid(unsafe_code)]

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

    pub fn validate(self) -> Result<Self, &'static str> {
        if self.thickness <= 0 || self.dash_count > FGFX_STROKE_DASH_MAX {
            return Err("invalid stroke style");
        }

        if self.dash_count > 0 && (self.dash_count & 1) != 0 {
            return Err("invalid dash pattern");
        }

        for length in self.dash.iter().take(self.dash_count) {
            if *length <= 0 {
                return Err("invalid dash length");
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

    fn append_tile(&mut self, tile: Rect, fallback: Rect) {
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
    pub fn validate(&self) -> Result<(), &'static str> {
        if self.viewport.w < 0 || self.viewport.h < 0 || self.depth_min > self.depth_max {
            return Err("invalid 3d viewport or depth range");
        }
        if self.lights.len() > LIGHT_MAX {
            return Err("too many lights");
        }
        for light in &self.lights {
            if light.kind == LightType::Point && light.range <= 0.0 {
                return Err("point light range must be positive");
            }
        }
        Ok(())
    }
}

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
    ) -> Result<usize, &'static str> {
        let slot = if let Some(slot) = self.entries.iter().position(|entry| !entry.valid) {
            slot
        } else {
            if self.entries.len() == self.capacity {
                return Err("resource registry capacity exceeded");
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
    ) -> Result<(), &'static str> {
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

    pub fn attach_surface(&self, surface: &mut Surface, slot: usize) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid {
            return Err("resource slot is not valid");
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
    ) -> Result<(), &'static str> {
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

    pub fn attach_vertex_buffer(
        &self,
        buffer: &mut VertexBuffer,
        slot: usize,
    ) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid || entry.kind != ResourceKind::VertexBuffer {
            return Err("resource slot is not a vertex buffer");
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
    ) -> Result<(), &'static str> {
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

    pub fn attach_index_buffer(
        &self,
        buffer: &mut IndexBuffer,
        slot: usize,
    ) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid || entry.kind != ResourceKind::IndexBuffer {
            return Err("resource slot is not an index buffer");
        }

        buffer.resource_id = entry.resource_id;
        buffer.generation = entry.generation;
        buffer.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_mesh(&mut self, mesh: &mut Mesh, flags: u32) -> Result<(), &'static str> {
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

    pub fn attach_mesh(&self, mesh: &mut Mesh, slot: usize) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid || entry.kind != ResourceKind::Mesh {
            return Err("resource slot is not a mesh");
        }

        mesh.resource_id = entry.resource_id;
        mesh.generation = entry.generation;
        mesh.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_texture(
        &mut self,
        texture: &mut Texture,
        flags: u32,
    ) -> Result<(), &'static str> {
        let Some(surface) = texture.surface.as_ref() else {
            return Err("texture has no surface");
        };
        if !surface.is_valid() {
            return Err("texture surface is invalid");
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

    pub fn register_render_target(
        &mut self,
        surface: &mut Surface,
        flags: u32,
    ) -> Result<(), &'static str> {
        self.register_surface(surface, ResourceKind::RenderTarget, flags)
    }

    pub fn attach_texture(&self, texture: &mut Texture, slot: usize) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid || entry.kind != ResourceKind::Texture {
            return Err("resource slot is not a texture");
        }

        texture.resource_id = entry.resource_id;
        texture.generation = entry.generation;
        texture.resource_slot = Some(slot);
        Ok(())
    }

    pub fn register_material(
        &mut self,
        material: &mut Material,
        flags: u32,
    ) -> Result<(), &'static str> {
        let slot = self.register(ResourceKind::Material, Format::Rgba8888, 1, 1, 0, flags)?;
        self.attach_material(material, slot)
    }

    pub fn attach_material(
        &self,
        material: &mut Material,
        slot: usize,
    ) -> Result<(), &'static str> {
        let Some(entry) = self.entries.get(slot) else {
            return Err("resource slot out of range");
        };
        if !entry.valid || entry.kind != ResourceKind::Material {
            return Err("resource slot is not a material");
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

    pub fn sync_surface(&mut self, surface: &Surface) -> Result<(), &'static str> {
        let entry = if let Some(slot) = surface.resource_slot {
            self.entries.get_mut(slot)
        } else {
            self.find_mut(surface.resource_id)
        };
        let Some(entry) = entry else {
            return Err("surface resource not found");
        };
        if !entry.valid || entry.resource_id != surface.resource_id {
            return Err("surface resource is not valid");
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
    ) -> Result<(), &'static str> {
        surface.commit(completed_access);
        if surface.has_resource_identity() {
            self.sync_surface(surface)?;
        }
        Ok(())
    }

    pub fn release(&mut self, resource_id: u64) -> Result<(), &'static str> {
        let Some(entry) = self.find_mut(resource_id) else {
            return Err("resource not found");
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
    ) -> Result<(), &'static str> {
        let Some(entry) = self.find_mut(resource_id) else {
            return Err("resource not found");
        };

        entry.cache_class = Some(cache_class);
        entry.cache_priority = priority;
        entry.cache_bytes = estimated_bytes;
        entry.cache_flags = flags;
        Ok(())
    }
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

pub fn layout_glyphs(layout: &TextLayout<'_>) -> Result<Vec<GlyphInstance>, &'static str> {
    if layout.glyphs.len() > layout.capacity {
        return Err("text layout capacity exceeded");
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

    pub fn register(
        &mut self,
        registry: &mut ResourceRegistry,
        flags: u32,
    ) -> Result<(), &'static str> {
        registry.register_surface(&mut self.surface, ResourceKind::GlyphAtlas, flags)
    }

    pub fn sync_registry(&self, registry: &mut ResourceRegistry) -> Result<(), &'static str> {
        registry.sync_surface(&self.surface)
    }

    pub fn query(&self, glyph_id: u32) -> Option<Rect> {
        self.entries
            .iter()
            .find(|entry| entry.glyph_id == glyph_id)
            .map(|entry| entry.rect)
    }

    pub fn allocate(
        &mut self,
        glyph_id: u32,
        width: u32,
        height: u32,
    ) -> Result<Rect, &'static str> {
        if let Some(rect) = self.query(glyph_id) {
            return Ok(rect);
        }

        if width == 0
            || height == 0
            || width > self.surface.width
            || height > self.surface.height
            || self.entries.len() == self.capacity
        {
            return Err("glyph atlas capacity exceeded");
        }

        if self.cursor_x + width > self.surface.width {
            self.cursor_x = 0;
            self.cursor_y += self.row_height;
            self.row_height = 0;
        }

        if self.cursor_y + height > self.surface.height {
            return Err("glyph atlas is full");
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
    ) -> Result<Rect, &'static str> {
        if stride < width || pixels.len() < stride as usize * height as usize {
            return Err("glyph pixels are too small");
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

pub fn convert_surface(source: &Surface, dst_format: Format) -> Result<Surface, &'static str> {
    if !source.is_valid() {
        return Err("invalid source surface");
    }

    let mut converted = Surface::new(source.width, source.height, dst_format);
    for y in 0..source.height {
        for x in 0..source.width {
            write_surface_pixel(&mut converted, x, y, read_surface_pixel(source, x, y));
        }
    }
    Ok(converted)
}

pub type ImageDecodeFn<'a> =
    dyn Fn(&ImageDecodeDesc<'a>, &mut Surface) -> Result<(), &'static str> + 'a;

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
) -> Result<CacheDecision, &'static str> {
    if desc.width == 0 || desc.height == 0 {
        return Err("invalid image dimensions");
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
        return Err("invalid output surface");
    }

    (desc.decode)(desc, output)?;

    if !output.is_valid()
        || output.width != desc.width
        || output.height != desc.height
        || output.format != desc.format
    {
        return Err("decoder returned invalid output");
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

    pub fn validate(&self) -> Result<(), &'static str> {
        if self.vertex_count == 0 {
            return Err("vertex array is empty");
        }
        if self.streams.is_empty() || self.streams.len() > VERTEX_STREAM_MAX {
            return Err("invalid vertex stream count");
        }
        if self.attributes.is_empty() || self.attributes.len() > VERTEX_ATTRIBUTE_MAX {
            return Err("invalid vertex attribute count");
        }
        for stream in &self.streams {
            if stream.data.is_empty() || stream.stride == 0 {
                return Err("invalid vertex stream");
            }
            if stream.data.len() < stream.stride.saturating_mul(self.vertex_count) {
                return Err("vertex stream is too small");
            }
        }

        let mut has_position = false;
        for attr in &self.attributes {
            if attr.stream_index >= self.streams.len() {
                return Err("vertex attribute stream out of range");
            }
            let stream = &self.streams[attr.stream_index];
            if attr.offset.saturating_add(attr.format.size()) > stream.stride {
                return Err("vertex attribute exceeds stride");
            }
            match attr.attribute {
                VertexAttribute::Position => {
                    if !matches!(
                        attr.format,
                        VertexFormat::Float2 | VertexFormat::Float3 | VertexFormat::Float4
                    ) {
                        return Err("position attribute must be float");
                    }
                    has_position = true;
                }
                VertexAttribute::Texcoord0 => {
                    if attr.format != VertexFormat::Float2 {
                        return Err("texcoord attribute must be float2");
                    }
                }
                VertexAttribute::Color0 => {
                    if !matches!(attr.format, VertexFormat::Float4 | VertexFormat::U8x4Unorm) {
                        return Err("color attribute has invalid format");
                    }
                }
                VertexAttribute::Normal => {
                    if attr.format != VertexFormat::Float3 {
                        return Err("normal attribute must be float3");
                    }
                }
            }
        }
        if !has_position {
            return Err("vertex array missing position");
        }
        if let Some(indices) = &self.index_buffer {
            if indices.is_empty() {
                return Err("vertex array index buffer is empty");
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
                return Err("vertex array index out of range");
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
            let start = index
                .checked_mul(stream.stride)?
                .checked_add(attr.offset)?;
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

    pub fn decode_vertices(&self) -> Result<Vec<Vertex>, &'static str> {
        self.validate()?;
        (0..self.vertex_count)
            .map(|index| {
                self.decode_vertex(index)
                    .ok_or("failed to decode vertex array")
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

    pub fn validate(&self) -> Result<(), &'static str> {
        if self.vertex_buffer.vertices.is_empty() {
            return Err("mesh vertex buffer is empty");
        }
        if let Some(buffer) = &self.index_buffer {
            if buffer.is_empty() {
                return Err("mesh index buffer is empty");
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
                return Err("mesh index out of range");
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

    pub fn from_render_target(surface: &Surface) -> Result<Self, &'static str> {
        if !surface.is_valid() || !surface.has_resource_identity() {
            return Err("invalid render target surface");
        }

        let mut texture = Self::new(surface.clone());
        texture.resource_id = surface.resource_id;
        texture.generation = surface.generation;
        texture.resource_slot = surface.resource_slot;
        Ok(texture)
    }

    pub fn refresh_from_render_target(&mut self, surface: &Surface) -> Result<(), &'static str> {
        if !surface.is_valid() || !surface.has_resource_identity() {
            return Err("invalid render target surface");
        }

        self.surface = Some(surface.clone());
        self.resource_id = surface.resource_id;
        self.generation = surface.generation;
        self.resource_slot = surface.resource_slot;
        Ok(())
    }

    pub fn validate(&self) -> Result<(), &'static str> {
        match &self.surface {
            Some(surface) if surface.is_valid() => Ok(()),
            _ => Err("invalid texture surface"),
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

    pub fn validate(&self) -> Result<(), &'static str> {
        if !self.model.iter().all(|v| v.is_finite())
            || !self.view.iter().all(|v| v.is_finite())
            || !self.projection.iter().all(|v| v.is_finite())
            || !self
                .normal_matrix
                .as_ref()
                .map_or(true, |matrix| matrix.iter().all(|v| v.is_finite()))
        {
            return Err("invalid transform matrix");
        }
        Ok(())
    }

    pub fn compose_mvp(&self) -> [f32; 16] {
        matrix4_mul(&self.projection, &matrix4_mul(&self.view, &self.model))
    }

    pub fn normal_matrix_for(
        &self,
        material: Option<&Material>,
    ) -> Result<Option<[f32; 9]>, &'static str> {
        if !matches!(material.map(|m| m.shading), Some(MaterialShading::Lambert)) {
            return Ok(self.normal_matrix);
        }
        if let Some(matrix) = self.normal_matrix {
            return Ok(Some(matrix));
        }
        inverse_transpose3_from_model(&self.model)
            .map(Some)
            .ok_or("singular model matrix for Lambert material")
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

    pub fn validate(&self) -> Result<(), &'static str> {
        match self.shading {
            MaterialShading::Unlit | MaterialShading::Lambert => {}
        }

        match self.mode {
            MaterialMode::VertexColor | MaterialMode::SolidColor => Ok(()),
            MaterialMode::Textured | MaterialMode::TexturedVertexColor => self
                .texture
                .as_ref()
                .ok_or("textured material has no texture")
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

#[derive(Clone, Debug)]
pub enum Command {
    PushState,
    PopState,
    ClipRect {
        rect: Rect,
    },
    SetTransform {
        transform: Transform2d,
    },
    ConcatTransform {
        transform: Transform2d,
    },
    ResetTransform,
    SetOpacity {
        opacity: u8,
    },
    BeginLayer {
        bounds: Rect,
        opacity: u8,
        blend: Blend,
    },
    EndLayer,
    Clear {
        color: Color,
    },
    FillRect {
        rect: Rect,
        color: Color,
        blend: Blend,
    },
    StrokeRect {
        rect: Rect,
        thickness: i32,
        color: Color,
        blend: Blend,
    },
    StrokeRectStyled {
        rect: Rect,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    },
    FillRoundedRect {
        rect: Rect,
        radius: i32,
        color: Color,
        blend: Blend,
    },
    FillRoundedRectRadii {
        rect: Rect,
        radii: CornerRadii,
        color: Color,
        blend: Blend,
    },
    StrokeRoundedRect {
        rect: Rect,
        radius: i32,
        thickness: i32,
        color: Color,
        blend: Blend,
    },
    StrokeRoundedRectRadii {
        rect: Rect,
        radii: CornerRadii,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    },
    FillEllipse {
        rect: Rect,
        color: Color,
        blend: Blend,
    },
    StrokeEllipse {
        rect: Rect,
        thickness: i32,
        color: Color,
        blend: Blend,
    },
    StrokeEllipseStyled {
        rect: Rect,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    },
    Line {
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        color: Color,
        blend: Blend,
    },
    LineStyled {
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    },
    GradientRect {
        rect: Rect,
        c0: Color,
        c1: Color,
        vertical: bool,
        blend: Blend,
    },
    Blit {
        src: Surface,
        src_rect: Rect,
        dst_rect: Rect,
        filter: Filter,
        blend: Blend,
        alpha_mode: AlphaMode,
    },
    BlitAffine {
        src: Surface,
        src_rect: Rect,
        dst_bounds: Rect,
        dst_to_src: Transform2d,
        filter: Filter,
        blend: Blend,
        alpha_mode: AlphaMode,
    },
    MaskBlend {
        mask: Surface,
        mask_rect: Rect,
        dst_rect: Rect,
        color: Color,
        blend: Blend,
    },
    FillPath {
        points: Vec<Point>,
        color: Color,
        blend: Blend,
    },
    StrokePath {
        points: Vec<Point>,
        closed: bool,
        color: Color,
        blend: Blend,
    },
    StrokePathStyled {
        points: Vec<Point>,
        closed: bool,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    },
    DrawVertices {
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawMesh {
        mesh: Mesh,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawVerticesMaterial {
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawMeshMaterial {
        mesh: Mesh,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawVerticesTransform {
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    },
    DrawMeshTransform {
        mesh: Mesh,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    },
    DrawVerticesMaterialTransform {
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        material: Material,
        transform: Transform3d,
        state: RenderState3d,
    },
    DrawMeshMaterialTransform {
        mesh: Mesh,
        material: Material,
        transform: Transform3d,
        state: RenderState3d,
    },
    DrawVertexArray {
        array: VertexArray,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawVertexArrayMaterial {
        array: VertexArray,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    },
    DrawVertexArrayTransform {
        array: VertexArray,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    },
    DrawVertexArrayMaterialTransform {
        array: VertexArray,
        material: Material,
        transform: Transform3d,
        state: RenderState3d,
    },
}

#[derive(Clone, Debug, Default)]
pub struct DisplayList {
    pub commands: Vec<Command>,
}

impl DisplayList {
    fn layer_depth(&self) -> Result<usize, &'static str> {
        let mut depth = 0usize;
        for command in &self.commands {
            match command {
                Command::BeginLayer { .. } => {
                    if depth >= FGFX_LAYER_STACK_MAX {
                        return Err("layer stack overflow");
                    }
                    depth += 1;
                }
                Command::EndLayer => {
                    if depth == 0 {
                        return Err("layer stack underflow");
                    }
                    depth -= 1;
                }
                _ => {}
            }
        }
        Ok(depth)
    }

    fn state_depth(&self) -> Result<usize, &'static str> {
        let mut depth = 0usize;
        for command in &self.commands {
            match command {
                Command::PushState => {
                    if depth >= FGFX_STATE_STACK_MAX {
                        return Err("state stack overflow");
                    }
                    depth += 1;
                }
                Command::PopState => {
                    if depth == 0 {
                        return Err("state stack underflow");
                    }
                    depth -= 1;
                }
                _ => {}
            }
        }
        Ok(depth)
    }

    pub fn push_state(&mut self) -> Result<(), &'static str> {
        if self.state_depth()? >= FGFX_STATE_STACK_MAX {
            return Err("state stack overflow");
        }
        self.commands.push(Command::PushState);
        Ok(())
    }

    pub fn pop_state(&mut self) -> Result<(), &'static str> {
        if self.state_depth()? == 0 {
            return Err("state stack underflow");
        }
        self.commands.push(Command::PopState);
        Ok(())
    }

    pub fn clip_rect(&mut self, rect: Rect) {
        self.commands.push(Command::ClipRect { rect });
    }

    pub fn set_transform(&mut self, transform: Transform2d) {
        self.commands.push(Command::SetTransform { transform });
    }

    pub fn concat_transform(&mut self, transform: Transform2d) {
        self.commands.push(Command::ConcatTransform { transform });
    }

    pub fn reset_transform(&mut self) {
        self.commands.push(Command::ResetTransform);
    }

    pub fn set_opacity(&mut self, opacity: u8) {
        self.commands.push(Command::SetOpacity { opacity });
    }

    pub fn begin_layer(
        &mut self,
        bounds: Rect,
        opacity: u8,
        blend: Blend,
    ) -> Result<(), &'static str> {
        if self.layer_depth()? >= FGFX_LAYER_STACK_MAX {
            return Err("layer stack overflow");
        }
        self.commands.push(Command::BeginLayer {
            bounds,
            opacity,
            blend,
        });
        Ok(())
    }

    pub fn end_layer(&mut self) -> Result<(), &'static str> {
        if self.layer_depth()? == 0 {
            return Err("layer stack underflow");
        }
        self.commands.push(Command::EndLayer);
        Ok(())
    }

    pub fn clear(&mut self, color: Color) {
        self.commands.push(Command::Clear { color });
    }

    pub fn fill_rect(&mut self, rect: Rect, color: Color, blend: Blend) {
        self.commands.push(Command::FillRect { rect, color, blend });
    }

    pub fn stroke_rect(&mut self, rect: Rect, thickness: i32, color: Color, blend: Blend) {
        self.commands.push(Command::StrokeRect {
            rect,
            thickness,
            color,
            blend,
        });
    }

    pub fn stroke_rect_styled(
        &mut self,
        rect: Rect,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let style = style.validate()?;
        if rect.is_empty() {
            return Ok(());
        }

        self.commands.push(Command::StrokeRectStyled {
            rect: rect.normalize(),
            style,
            color,
            blend,
        });
        Ok(())
    }

    pub fn fill_rounded_rect(&mut self, rect: Rect, radius: i32, color: Color, blend: Blend) {
        if rect.is_empty() {
            return;
        }

        self.commands.push(Command::FillRoundedRect {
            rect: rect.normalize(),
            radius: radius.max(0),
            color,
            blend,
        });
    }

    pub fn fill_rounded_rect_radii(
        &mut self,
        rect: Rect,
        radii: CornerRadii,
        color: Color,
        blend: Blend,
    ) {
        if rect.is_empty() {
            return;
        }

        let rect = rect.normalize();
        self.commands.push(Command::FillRoundedRectRadii {
            rect,
            radii: radii.normalized(rect),
            color,
            blend,
        });
    }

    pub fn stroke_rounded_rect(
        &mut self,
        rect: Rect,
        radius: i32,
        thickness: i32,
        color: Color,
        blend: Blend,
    ) {
        if rect.is_empty() {
            return;
        }

        self.commands.push(Command::StrokeRoundedRect {
            rect: rect.normalize(),
            radius: radius.max(0),
            thickness,
            color,
            blend,
        });
    }

    pub fn stroke_rounded_rect_radii(
        &mut self,
        rect: Rect,
        radii: CornerRadii,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let style = style.validate()?;
        if rect.is_empty() {
            return Ok(());
        }

        let rect = rect.normalize();
        self.commands.push(Command::StrokeRoundedRectRadii {
            rect,
            radii: radii.normalized(rect),
            style,
            color,
            blend,
        });
        Ok(())
    }

    pub fn fill_ellipse(&mut self, rect: Rect, color: Color, blend: Blend) {
        if rect.is_empty() {
            return;
        }

        self.commands.push(Command::FillEllipse {
            rect: rect.normalize(),
            color,
            blend,
        });
    }

    pub fn stroke_ellipse(&mut self, rect: Rect, thickness: i32, color: Color, blend: Blend) {
        if rect.is_empty() {
            return;
        }

        self.commands.push(Command::StrokeEllipse {
            rect: rect.normalize(),
            thickness,
            color,
            blend,
        });
    }

    pub fn stroke_ellipse_styled(
        &mut self,
        rect: Rect,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let style = style.validate()?;
        if rect.is_empty() {
            return Ok(());
        }

        self.commands.push(Command::StrokeEllipseStyled {
            rect: rect.normalize(),
            style,
            color,
            blend,
        });
        Ok(())
    }

    pub fn line(&mut self, x0: i32, y0: i32, x1: i32, y1: i32, color: Color, blend: Blend) {
        self.commands.push(Command::Line {
            x0,
            y0,
            x1,
            y1,
            color,
            blend,
        });
    }

    pub fn line_styled(
        &mut self,
        x0: i32,
        y0: i32,
        x1: i32,
        y1: i32,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let style = style.validate()?;
        self.commands.push(Command::LineStyled {
            x0,
            y0,
            x1,
            y1,
            style,
            color,
            blend,
        });
        Ok(())
    }

    pub fn glyph_run_mask_blend(
        &mut self,
        atlas: &GlyphAtlas,
        glyphs: &[GlyphInstance],
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let mut expanded = Vec::with_capacity(glyphs.len());
        for glyph in glyphs {
            let (mask, mask_rect) = atlas
                .mask_surface(glyph.glyph_id)
                .ok_or("glyph is not present in atlas")?;
            let dst_rect = Rect::new(glyph.x, glyph.y, mask_rect.w, mask_rect.h);
            expanded.push((mask, mask_rect, dst_rect));
        }

        for (mask, mask_rect, dst_rect) in expanded {
            self.commands.push(Command::MaskBlend {
                mask,
                mask_rect,
                dst_rect,
                color,
                blend,
            });
        }

        Ok(())
    }

    pub fn text_mask_blend(
        &mut self,
        atlas: &GlyphAtlas,
        layout: &TextLayout<'_>,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let instances = layout_glyphs(layout)?;
        self.glyph_run_mask_blend(atlas, &instances, color, blend)
    }

    pub fn blit_affine(
        &mut self,
        src: Surface,
        src_rect: Rect,
        dst_bounds: Rect,
        dst_to_src: Transform2d,
        filter: Filter,
        blend: Blend,
        alpha_mode: AlphaMode,
    ) {
        if src_rect.is_empty() || dst_bounds.is_empty() {
            return;
        }

        self.commands.push(Command::BlitAffine {
            src,
            src_rect,
            dst_bounds,
            dst_to_src,
            filter,
            blend,
            alpha_mode,
        });
    }

    pub fn fill_path(&mut self, points: Vec<Point>, color: Color, blend: Blend) {
        self.commands.push(Command::FillPath {
            points,
            color,
            blend,
        });
    }

    pub fn stroke_path(&mut self, points: Vec<Point>, closed: bool, color: Color, blend: Blend) {
        self.commands.push(Command::StrokePath {
            points,
            closed,
            color,
            blend,
        });
    }

    pub fn stroke_path_styled(
        &mut self,
        points: Vec<Point>,
        closed: bool,
        style: StrokeStyle,
        color: Color,
        blend: Blend,
    ) -> Result<(), &'static str> {
        let style = style.validate()?;
        self.commands.push(Command::StrokePathStyled {
            points,
            closed,
            style,
            color,
            blend,
        });
        Ok(())
    }

    pub fn draw_mesh(
        &mut self,
        mesh: Mesh,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        mesh.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawMesh {
            mesh,
            texture,
            mvp,
            state,
        });
        Ok(())
    }

    pub fn draw_vertices_transform(
        &mut self,
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        if vertices.is_empty() {
            return Err("vertex buffer is empty");
        }
        transform.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawVerticesTransform {
            primitive,
            vertices,
            indices,
            texture,
            transform,
            state,
        });
        Ok(())
    }

    pub fn draw_mesh_transform(
        &mut self,
        mesh: Mesh,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        mesh.validate()?;
        transform.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawMeshTransform {
            mesh,
            texture,
            transform,
            state,
        });
        Ok(())
    }

    pub fn draw_vertices_material(
        &mut self,
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        if vertices.is_empty() {
            return Err("vertex buffer is empty");
        }
        material.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawVerticesMaterial {
            primitive,
            vertices,
            indices,
            material,
            mvp,
            state,
        });
        Ok(())
    }

    pub fn draw_vertices_material_transform(
        &mut self,
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        material: Material,
        mut transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        if vertices.is_empty() {
            return Err("vertex buffer is empty");
        }
        material.validate()?;
        transform.validate()?;
        if material.shading == MaterialShading::Lambert && transform.normal_matrix.is_none() {
            transform.normal_matrix = transform.normal_matrix_for(Some(&material))?;
        }
        state.validate()?;
        self.commands.push(Command::DrawVerticesMaterialTransform {
            primitive,
            vertices,
            indices,
            material,
            transform,
            state,
        });
        Ok(())
    }

    pub fn draw_mesh_material(
        &mut self,
        mesh: Mesh,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        mesh.validate()?;
        material.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        });
        Ok(())
    }

    pub fn draw_mesh_material_transform(
        &mut self,
        mesh: Mesh,
        material: Material,
        mut transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        mesh.validate()?;
        material.validate()?;
        transform.validate()?;
        if material.shading == MaterialShading::Lambert && transform.normal_matrix.is_none() {
            transform.normal_matrix = transform.normal_matrix_for(Some(&material))?;
        }
        state.validate()?;
        self.commands.push(Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        });
        Ok(())
    }

    pub fn draw_vertex_array(
        &mut self,
        array: VertexArray,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        array.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawVertexArray {
            array,
            texture,
            mvp,
            state,
        });
        Ok(())
    }

    pub fn draw_vertex_array_material(
        &mut self,
        array: VertexArray,
        material: Material,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        array.validate()?;
        material.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        });
        Ok(())
    }

    pub fn draw_vertex_array_transform(
        &mut self,
        array: VertexArray,
        texture: Option<Surface>,
        transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        array.validate()?;
        transform.validate()?;
        state.validate()?;
        self.commands.push(Command::DrawVertexArrayTransform {
            array,
            texture,
            transform,
            state,
        });
        Ok(())
    }

    pub fn draw_vertex_array_material_transform(
        &mut self,
        array: VertexArray,
        material: Material,
        mut transform: Transform3d,
        state: RenderState3d,
    ) -> Result<(), &'static str> {
        array.validate()?;
        material.validate()?;
        transform.validate()?;
        if material.shading == MaterialShading::Lambert && transform.normal_matrix.is_none() {
            transform.normal_matrix = transform.normal_matrix_for(Some(&material))?;
        }
        state.validate()?;
        self.commands.push(Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        });
        Ok(())
    }

    pub fn analyze(&self, target: &Surface, policy: TilePolicy) -> FramePlan {
        self.analyze_limited(target, policy, usize::MAX, usize::MAX)
    }

    pub fn analyze_limited(
        &self,
        target: &Surface,
        policy: TilePolicy,
        dirty_capacity: usize,
        tile_capacity: usize,
    ) -> FramePlan {
        let limits = FramePlanLimits {
            dirty_capacity,
            tile_capacity,
            barrier_capacity: 0,
            pass_capacity: 0,
            fallback_surface_capacity: 0,
            composite_capacity: 0,
        };
        let mut plan = self.plan_for_soft(target, policy, limits);
        plan.barriers.clear();
        plan.passes.clear();
        plan.fallback_surfaces.clear();
        plan.synthetic_composites.clear();
        plan.stats.barrier_count = 0;
        plan.stats.barrier_overflow = false;
        plan.stats.pass_count = 0;
        plan.stats.pass_overflow = false;
        plan.stats.fallback_surface_count = 0;
        plan.stats.synthetic_composite_count = 0;
        plan.stats.fallback_surface_overflow = false;
        plan.stats.synthetic_composite_overflow = false;
        plan
    }

    pub fn plan_for_backend<B: Backend + ?Sized>(
        &self,
        target: &Surface,
        backend: &B,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> FramePlan {
        let backend_kind = if backend.name().contains("soft") {
            PlannedBackend::Soft
        } else {
            PlannedBackend::Native
        };
        let mut plan = self.plan_with_caps(target, backend.caps(), backend_kind, policy, limits);
        plan.cost = backend.estimate(self, target, &plan);
        plan.stats.submit_count = plan.cost.submit_count;
        plan.stats.barrier_count = plan.cost.barrier_count;
        plan.stats.estimated_submit_count = plan.cost.submit_count;
        plan.stats.estimated_barrier_count = plan.cost.barrier_count;
        plan
    }

    fn plan_for_soft(
        &self,
        target: &Surface,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> FramePlan {
        let mut plan = self.plan_with_caps(
            target,
            Caps::soft_reference(),
            PlannedBackend::Soft,
            policy,
            limits,
        );
        plan.cost = CostEstimate::soft_reference(self, target, &plan);
        plan.stats.submit_count = plan.cost.submit_count;
        plan.stats.barrier_count = plan.cost.barrier_count;
        plan.stats.estimated_submit_count = plan.cost.submit_count;
        plan.stats.estimated_barrier_count = plan.cost.barrier_count;
        plan
    }

    fn plan_with_caps(
        &self,
        target: &Surface,
        caps: Caps,
        backend_kind: PlannedBackend,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> FramePlan {
        let mut dirty = Region::new(limits.dirty_capacity);
        let mut tiles = Region::new(limits.tile_capacity);
        let mut barriers = BarrierPlan::new(limits.barrier_capacity);
        let mut planned_surface = target.clone();
        let draw_op_count = self
            .commands
            .iter()
            .filter(|cmd| !command_is_state(cmd))
            .count();
        let mut stats = FramePlanStats {
            op_count: draw_op_count as u32,
            submit_count: u32::from(draw_op_count != 0),
            ..FramePlanStats::default()
        };
        let mut outcomes = PlanOutcomeCounts::default();

        self.analyze_dirty_into(target, &mut dirty);
        build_tiles_into(&dirty, target, policy, &mut tiles);
        let (mut passes, pass_overflow) = build_render_passes(
            self,
            target,
            &caps,
            backend_kind,
            limits.pass_capacity,
            &dirty,
            &mut planned_surface,
            &mut barriers,
        );
        let (
            fallback_surfaces,
            synthetic_composites,
            fallback_surface_overflow,
            synthetic_composite_overflow,
        ) = build_virtual_fallbacks(
            self,
            &mut passes,
            target,
            limits.fallback_surface_capacity,
            limits.composite_capacity,
        );

        stats.barrier_count = barriers.ops.len() as u32;
        stats.pass_count = passes.len() as u32;
        stats.dirty_overflow = dirty.overflow;
        stats.tile_overflow = tiles.overflow;
        stats.barrier_overflow = barriers.overflow;
        stats.pass_overflow = pass_overflow;
        stats.fallback_surface_count = fallback_surfaces.len() as u32;
        stats.synthetic_composite_count = synthetic_composites.len() as u32;
        stats.fallback_surface_overflow = fallback_surface_overflow;
        stats.synthetic_composite_overflow = synthetic_composite_overflow;
        for pass in &passes {
            match pass.fallback {
                FallbackKind::IndependentPrerender => stats.fallback_independent += 1,
                FallbackKind::OrderedDirectSoftware => stats.fallback_ordered_direct += 1,
                FallbackKind::ReadbackRequired => stats.fallback_readback += 1,
                FallbackKind::None => {}
            }
        }

        for surface in &fallback_surfaces {
            match surface.cache_hint {
                FallbackCacheHint::StaticCommand => {
                    if surface.cache_key_stable {
                        stats.cacheable_fallback_count += 1;
                    }
                }
                FallbackCacheHint::ExternalResourceDependent => {
                    stats.resource_dependent_fallback_count += 1;
                    if surface.cache_key_stable {
                        stats.cacheable_fallback_count += 1;
                    }
                }
                FallbackCacheHint::None => {}
            }
        }

        let mut state = PlannerState::new(target);
        let mut state_stack = Vec::new();
        for command in &self.commands {
            if matches!(command, Command::BeginLayer { .. }) {
                stats.layer_pass_count += 1;
                if !caps.layer {
                    stats.layer_fallback_count += 1;
                }
            }

            if command_is_state(command) {
                let _ = state.apply(command, target, &mut state_stack);
                continue;
            }

            let backend_supported = command_supported_by_caps_state(command, &caps, &state, target);
            let soft_supported =
                command_supported_by_caps_state(command, &Caps::soft_reference(), &state, target);

            if backend_supported && backend_kind == PlannedBackend::Native {
                outcomes.native_hardware += 1;
                stats.native_ops += 1;
            } else if backend_supported && backend_kind == PlannedBackend::Soft {
                outcomes.software_op += 1;
                stats.soft_ops += 1;
            } else if !backend_supported && soft_supported {
                outcomes.software_fallback += 1;
                stats.soft_ops += 1;
            } else {
                outcomes.unsupported += 1;
                stats.unsupported_ops += 1;
            }
        }

        let backend_kind =
            if outcomes.software_fallback > 0 && stats.soft_ops > 0 && stats.native_ops > 0 {
                PlannedBackend::Mixed
            } else {
                backend_kind
            };

        FramePlan {
            dirty,
            tiles,
            barriers,
            passes,
            fallback_surfaces,
            synthetic_composites,
            caps,
            backend_kind,
            stats,
            planned_surface_state: planned_surface.state,
            cost: CostEstimate::default(),
            outcomes,
        }
    }

    pub fn analyze_dirty_into(&self, target: &Surface, dirty: &mut Region) {
        dirty.clear();
        let mut state = PlannerState::new(target);
        let mut state_stack = Vec::new();
        for command in &self.commands {
            if command_is_state(command) {
                if matches!(command, Command::BeginLayer { .. }) && state.layer_depth == 0 {
                    let rect = command_dirty_bounds_state(command, target, &state);
                    dirty.add_rect(rect);
                }
                let _ = state.apply(command, target, &mut state_stack);
                continue;
            }
            if state.layer_depth > 0 {
                continue;
            }
            let rect = command_dirty_bounds_state(command, target, &state);
            dirty.add_rect(rect);
        }
    }
}

fn points_bounds(points: &[Point]) -> Rect {
    let Some(first) = points.first() else {
        return Rect::default();
    };
    let mut min_x = first.x;
    let mut min_y = first.y;
    let mut max_x = first.x;
    let mut max_y = first.y;
    for point in &points[1..] {
        min_x = min_x.min(point.x);
        min_y = min_y.min(point.y);
        max_x = max_x.max(point.x);
        max_y = max_y.max(point.y);
    }
    Rect::new(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)
}

fn line_bounds(x0: i32, y0: i32, x1: i32, y1: i32) -> Rect {
    let x = x0.min(x1);
    let y = y0.min(y1);
    Rect::new(x, y, x0.max(x1) - x + 1, y0.max(y1) - y + 1)
}

fn inflate_rect(rect: Rect, amount: i32) -> Rect {
    let rect = rect.normalize();
    if rect.is_empty() || amount <= 0 {
        return rect;
    }
    Rect::new(
        rect.x - amount,
        rect.y - amount,
        rect.w + amount * 2,
        rect.h + amount * 2,
    )
}

fn stroke_style_inflate(style: StrokeStyle) -> i32 {
    let thickness = style.thickness.max(1);
    let mut inflate = (thickness + 1) / 2;
    if style.cap == StrokeCap::Square {
        inflate += (thickness + 1) / 2;
    }
    inflate
}

#[derive(Clone, Copy, Debug)]
struct PlannerState {
    state: RenderState2d,
    inverse: Transform2d,
    invertible: bool,
    layer_depth: usize,
}

impl PlannerState {
    fn new(target: &Surface) -> Self {
        Self {
            state: RenderState2d {
                clip: target.bounds(),
                transform: Transform2d::identity(),
                opacity: 255,
            },
            inverse: Transform2d::identity(),
            invertible: true,
            layer_depth: 0,
        }
    }

    fn apply(
        &mut self,
        command: &Command,
        target: &Surface,
        stack: &mut Vec<PlannerState>,
    ) -> Result<(), &'static str> {
        match command {
            Command::PushState => {
                if stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err("state stack overflow");
                }
                stack.push(*self);
                Ok(())
            }
            Command::PopState => {
                let Some(restored) = stack.pop() else {
                    return Err("state stack underflow");
                };
                *self = restored;
                Ok(())
            }
            Command::ClipRect { rect } => {
                let clip = self
                    .state
                    .transform
                    .rect_bounds(*rect)
                    .intersection(target.bounds());
                self.state.clip = self.state.clip.intersection(clip);
                Ok(())
            }
            Command::SetTransform { transform } => {
                self.state.transform = *transform;
                self.inverse = transform.invert().unwrap_or_default();
                self.invertible = transform.invert().is_some();
                Ok(())
            }
            Command::ConcatTransform { transform } => {
                self.state.transform = self.state.transform.multiply(*transform);
                self.inverse = self.state.transform.invert().unwrap_or_default();
                self.invertible = self.state.transform.invert().is_some();
                Ok(())
            }
            Command::ResetTransform => {
                self.state.transform = Transform2d::identity();
                self.inverse = Transform2d::identity();
                self.invertible = true;
                Ok(())
            }
            Command::SetOpacity { opacity } => {
                self.state.opacity = *opacity;
                Ok(())
            }
            Command::BeginLayer { .. } => {
                if self.layer_depth >= FGFX_LAYER_STACK_MAX {
                    return Err("layer stack overflow");
                }
                self.layer_depth += 1;
                Ok(())
            }
            Command::EndLayer => {
                if self.layer_depth == 0 {
                    return Err("layer stack underflow");
                }
                self.layer_depth -= 1;
                Ok(())
            }
            _ => Ok(()),
        }
    }
}

fn command_is_state(command: &Command) -> bool {
    matches!(
        command,
        Command::PushState
            | Command::PopState
            | Command::ClipRect { .. }
            | Command::SetTransform { .. }
            | Command::ConcatTransform { .. }
            | Command::ResetTransform
            | Command::SetOpacity { .. }
            | Command::BeginLayer { .. }
            | Command::EndLayer
    )
}

fn command_is_2d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::FillRect { .. }
            | Command::StrokeRect { .. }
            | Command::StrokeRectStyled { .. }
            | Command::FillRoundedRect { .. }
            | Command::FillRoundedRectRadii { .. }
            | Command::StrokeRoundedRect { .. }
            | Command::StrokeRoundedRectRadii { .. }
            | Command::FillEllipse { .. }
            | Command::StrokeEllipse { .. }
            | Command::StrokeEllipseStyled { .. }
            | Command::Line { .. }
            | Command::LineStyled { .. }
            | Command::GradientRect { .. }
            | Command::Blit { .. }
            | Command::BlitAffine { .. }
            | Command::MaskBlend { .. }
            | Command::FillPath { .. }
            | Command::StrokePath { .. }
            | Command::StrokePathStyled { .. }
    )
}

fn command_dirty_bounds(command: &Command, target: &Surface) -> Rect {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer => Rect::default(),
        Command::Clear { .. }
        | Command::DrawVertices { .. }
        | Command::DrawMesh { .. }
        | Command::DrawVerticesMaterial { .. }
        | Command::DrawMeshMaterial { .. }
        | Command::DrawVerticesTransform { .. }
        | Command::DrawMeshTransform { .. }
        | Command::DrawVerticesMaterialTransform { .. }
        | Command::DrawMeshMaterialTransform { .. }
        | Command::DrawVertexArray { .. }
        | Command::DrawVertexArrayMaterial { .. }
        | Command::DrawVertexArrayTransform { .. }
        | Command::DrawVertexArrayMaterialTransform { .. } => target.bounds(),
        Command::FillRect { rect, .. }
        | Command::FillRoundedRect { rect, .. }
        | Command::FillRoundedRectRadii { rect, .. }
        | Command::FillEllipse { rect, .. }
        | Command::GradientRect { rect, .. } => *rect,
        Command::StrokeRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRectStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeRoundedRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRoundedRectRadii { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeEllipse {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeEllipseStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::Line { x0, y0, x1, y1, .. } => line_bounds(*x0, *y0, *x1, *y1),
        Command::LineStyled {
            x0,
            y0,
            x1,
            y1,
            style,
            ..
        } => inflate_rect(
            line_bounds(*x0, *y0, *x1, *y1),
            stroke_style_inflate(*style),
        ),
        Command::Blit { dst_rect, .. } | Command::MaskBlend { dst_rect, .. } => *dst_rect,
        Command::BlitAffine { dst_bounds, .. } => *dst_bounds,
        Command::FillPath { points, .. } | Command::StrokePath { points, .. } => {
            points_bounds(points)
        }
        Command::StrokePathStyled { points, style, .. } => {
            inflate_rect(points_bounds(points), stroke_style_inflate(*style))
        }
    }
}

fn effective_viewport(target: &Surface, state: &RenderState3d) -> Rect {
    let viewport = if state.viewport.w <= 0 || state.viewport.h <= 0 {
        target.bounds()
    } else {
        Rect::new(
            state.viewport.x,
            state.viewport.y,
            state.viewport.w,
            state.viewport.h,
        )
    };

    viewport.intersection(target.bounds())
}

fn mvp_is_identity(mvp: &[f32; 16]) -> bool {
    *mvp == IDENTITY_MVP
}

fn sampler_is_default(sampler: &SamplerState) -> bool {
    *sampler == SamplerState::default()
}

fn light_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if state.lights.len() > LIGHT_MAX || state.lights.len() as u32 > caps.max_lights {
        return false;
    }

    for light in &state.lights {
        match light.kind {
            LightType::Directional if !caps.directional_light => return false,
            LightType::Point if !caps.point_light || light.range <= 0.0 => return false,
            _ => {}
        }
    }

    true
}

fn material_lighting_supported_by_caps(
    material: &Material,
    state: &RenderState3d,
    caps: &Caps,
) -> bool {
    match material.shading {
        MaterialShading::Unlit => true,
        MaterialShading::Lambert => {
            caps.material_lighting
                && caps.vertex_normals
                && light_state_supported_by_caps(state, caps)
        }
    }
}

fn index_buffer_supported_by_caps(indices: Option<&IndexBuffer>, caps: &Caps) -> bool {
    match indices.map(IndexBuffer::index_type) {
        Some(IndexType::U16) => caps.index_u16,
        Some(IndexType::U32) => caps.index_u32,
        None => true,
    }
}

fn vertex_array_supported_by_caps(array: &VertexArray, caps: &Caps) -> bool {
    if !caps.vertex_layout || !caps.vertex_streams || array.validate().is_err() {
        return false;
    }
    if array.streams.len() as u32 > caps.max_vertex_streams
        || array.attributes.len() as u32 > caps.max_vertex_attributes
    {
        return false;
    }
    for attr in &array.attributes {
        match attr.format {
            VertexFormat::Float2 | VertexFormat::Float3 | VertexFormat::Float4
                if !caps.vertex_format_float =>
            {
                return false
            }
            VertexFormat::U8x4Unorm if !caps.vertex_format_unorm8 => return false,
            _ => {}
        }
    }
    index_buffer_supported_by_caps(array.index_buffer.as_ref(), caps)
}

fn render_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if !viewport_state_is_default(state) && !caps.viewport_3d {
        return false;
    }
    if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
        return false;
    }
    if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
        return false;
    }
    if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
        return caps.depth_stencil;
    }
    true
}

fn viewport_state_is_default(state: &RenderState3d) -> bool {
    state.viewport.is_default()
        && state.depth_min == 0.0
        && state.depth_max == 1.0
        && !state.depth_clip
}

fn command_dirty_bounds_state(command: &Command, target: &Surface, state: &PlannerState) -> Rect {
    if command_is_state(command) {
        if let Command::BeginLayer { bounds, .. } = command {
            return state
                .state
                .transform
                .rect_bounds(*bounds)
                .intersection(state.state.clip)
                .intersection(target.bounds());
        }
        return Rect::default();
    }
    let mut bounds = command_dirty_bounds(command, target);
    match command {
        Command::Clear { .. } => return bounds.intersection(target.bounds()),
        Command::DrawVertices {
            state: render_state,
            ..
        }
        | Command::DrawMesh {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterial {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVerticesTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshTransform {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArray {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            state: render_state,
            ..
        } => {
            return bounds
                .intersection(effective_viewport(target, render_state))
                .intersection(state.state.clip)
        }
        _ if command_is_2d_draw(command) => {
            if !state.invertible {
                return Rect::default();
            }
            bounds = state.state.transform.rect_bounds(bounds);
        }
        _ => {}
    }
    bounds
        .intersection(state.state.clip)
        .intersection(target.bounds())
}

fn command_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer => true,
        Command::Clear { .. } => caps.profile_2d && caps.clear,
        Command::FillRect { .. } => caps.profile_2d && caps.fill_rect,
        Command::StrokeRect { .. } => caps.profile_2d && caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            caps.profile_2d
                && caps.stroke_rect
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillRoundedRect { .. } | Command::StrokeRoundedRect { .. } => {
            caps.profile_2d && caps.rounded_rect
        }
        Command::FillRoundedRectRadii { .. } => {
            caps.profile_2d && caps.rounded_rect && caps.corner_radii
        }
        Command::StrokeRoundedRectRadii { style, .. } => {
            caps.profile_2d
                && caps.rounded_rect
                && caps.corner_radii
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => {
            caps.profile_2d && caps.ellipse
        }
        Command::StrokeEllipseStyled { style, .. } => {
            caps.profile_2d
                && caps.ellipse
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Line { .. } => caps.profile_2d && caps.line,
        Command::LineStyled { style, .. } => {
            caps.profile_2d
                && caps.line
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Blit {
            src_rect,
            dst_rect,
            filter,
            ..
        } => {
            caps.profile_2d
                && caps.blit
                && (caps.blit_scale || (src_rect.w == dst_rect.w && src_rect.h == dst_rect.h))
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::BlitAffine { filter, .. } => {
            caps.profile_2d
                && caps.blit
                && caps.blit_affine
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::GradientRect { .. } => caps.profile_2d && caps.gradient,
        Command::MaskBlend { .. } => caps.profile_2d && caps.mask,
        Command::FillPath { .. } | Command::StrokePath { .. } => caps.profile_2d && caps.path,
        Command::StrokePathStyled { style, .. } => {
            caps.profile_2d
                && caps.path
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::DrawVertices { mvp, state, .. } => {
            if !caps.profile_3d {
                return false;
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMesh {
            mesh, mvp, state, ..
        } => {
            if !caps.profile_3d || !caps.mesh_resource || mesh.validate().is_err() {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesMaterial {
            material,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.material_resource || material.validate().is_err() {
                return false;
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesTransform {
            transform, state, ..
        } => {
            if !caps.profile_3d || !caps.transform_3d || !caps.camera_3d {
                return false;
            }

            if !caps.mvp_matrix {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshTransform {
            mesh,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            if !caps.mvp_matrix {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesMaterialTransform {
            material,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || material.validate().is_err()
            {
                return false;
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVertexArray { array, mvp, state, .. } => {
            caps.profile_3d
                && vertex_array_supported_by_caps(array, caps)
                && (mvp_is_identity(mvp) || caps.mvp_matrix)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            (mvp_is_identity(mvp) || caps.mvp_matrix)
                && (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayTransform {
            array,
            transform,
            state,
            ..
        } => {
            caps.profile_3d
                && caps.transform_3d
                && caps.camera_3d
                && caps.mvp_matrix
                && vertex_array_supported_by_caps(array, caps)
                && (transform.normal_matrix.is_none() || caps.normal_matrix_3d)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            if (material.shading == MaterialShading::Lambert || transform.normal_matrix.is_some())
                && !caps.normal_matrix_3d
            {
                return false;
            }
            (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
    }
}

fn command_supported_by_caps_state(
    command: &Command,
    caps: &Caps,
    state: &PlannerState,
    target: &Surface,
) -> bool {
    if command_is_state(command) {
        return true;
    }
    if !command_supported_by_caps(command, caps) {
        return false;
    }
    if state.layer_depth > 0 && !caps.layer {
        return false;
    }
    if matches!(command, Command::Clear { .. }) {
        return true;
    }
    if state.state.clip != target.bounds() && !caps.clip {
        return false;
    }
    if command_is_2d_draw(command) {
        if state.state.transform != Transform2d::identity() && !caps.transform_2d {
            return false;
        }
        if state.state.opacity != 255 && !caps.opacity {
            return false;
        }
    }
    true
}

fn outcome_for_command(
    command: &Command,
    caps: &Caps,
    backend_kind: PlannedBackend,
    state: &PlannerState,
    target: &Surface,
) -> PlanOutcome {
    let backend_supported = command_supported_by_caps_state(command, caps, state, target);
    let soft_supported =
        command_supported_by_caps_state(command, &Caps::soft_reference(), state, target);

    if backend_supported && backend_kind == PlannedBackend::Native {
        PlanOutcome::NativeHardware
    } else if backend_supported && backend_kind == PlannedBackend::Soft {
        PlanOutcome::SoftwareOp
    } else if !backend_supported && soft_supported {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::Unsupported
    }
}

fn pass_kind_from_outcome(outcome: PlanOutcome) -> RenderPassKind {
    match outcome {
        PlanOutcome::NativeHardware => RenderPassKind::Native,
        PlanOutcome::Unsupported => RenderPassKind::Unsupported,
        _ => RenderPassKind::Software,
    }
}

fn command_has_bounded_fallback(command: &Command, bounds: Rect) -> bool {
    if bounds.is_empty() {
        return false;
    }

    match command {
        Command::GradientRect { .. }
        | Command::MaskBlend { .. }
        | Command::FillPath { .. }
        | Command::StrokePath { .. } => true,
        Command::BlitAffine { blend, .. } => matches!(blend, Blend::SrcOver | Blend::Add),
        _ => false,
    }
}

fn fallback_from_outcome(
    command: Option<&Command>,
    caps: &Caps,
    outcome: PlanOutcome,
    bounds: Rect,
    state: &PlannerState,
    target: &Surface,
) -> FallbackKind {
    if outcome != PlanOutcome::SoftwareFallback {
        return FallbackKind::None;
    }

    if matches!(
        command,
        Some(Command::FillPath { .. } | Command::StrokePath { .. })
    ) && (state.state.clip != target.bounds()
        || state.state.transform != Transform2d::identity()
        || state.state.opacity != 255)
    {
        return FallbackKind::OrderedDirectSoftware;
    }

    if caps.profile_2d
        && caps.blit
        && caps.filter_nearest
        && command.map(|cmd| command_has_bounded_fallback(cmd, bounds)) == Some(true)
    {
        FallbackKind::IndependentPrerender
    } else {
        FallbackKind::OrderedDirectSoftware
    }
}

fn access_for_pass_kind(kind: RenderPassKind) -> SurfaceState {
    match kind {
        RenderPassKind::Native => SurfaceState::GPU_WRITE,
        RenderPassKind::Software => SurfaceState::CPU_WRITE,
        RenderPassKind::Unsupported => SurfaceState::empty(),
    }
}

fn rect_area(rect: Rect) -> u64 {
    let rect = rect.normalize();
    if rect.is_empty() {
        0
    } else {
        rect.w as u64 * rect.h as u64
    }
}

fn estimate_pass_cost(
    outcome: PlanOutcome,
    op_count: u32,
    bounds: Rect,
    target: &Surface,
    barrier_count: u32,
    fallback: FallbackKind,
) -> CostEstimate {
    let area = rect_area(bounds);
    let bytes = area * target.format.bytes_per_pixel() as u64;
    let mut cost = CostEstimate {
        bus_bytes_read: bytes,
        bus_bytes_written: bytes,
        barrier_count,
        temporary_bytes: if fallback == FallbackKind::IndependentPrerender {
            bytes as u32
        } else {
            0
        },
        command_bytes: op_count * 32,
        ..CostEstimate::default()
    };

    match outcome {
        PlanOutcome::NativeHardware => {
            cost.cpu_cycles = op_count as u64 * 24;
            cost.gpu_cycles = op_count as u64 * 96 + area * 4;
            cost.submit_count = u32::from(op_count > 0);
        }
        PlanOutcome::Unsupported => {
            cost.quality_loss = 1;
        }
        _ => {
            cost.cpu_cycles = op_count as u64 * 96 + area * 10 + barrier_count as u64 * 64;
        }
    }

    cost
}

fn push_render_pass(
    passes: &mut Vec<RenderPass>,
    capacity: usize,
    pass: RenderPass,
    target: &Surface,
) -> bool {
    if let Some(last) = passes.last_mut() {
        if last.outcome == pass.outcome
            && last.fallback == pass.fallback
            && last.first_op + last.op_count == pass.first_op
        {
            last.op_count += pass.op_count;
            last.bounds = last.bounds.union(pass.bounds);
            last.barrier_count += pass.barrier_count;
            last.cost = estimate_pass_cost(
                last.outcome,
                last.op_count,
                last.bounds,
                target,
                last.barrier_count,
                last.fallback,
            );
            return false;
        }
    }

    if passes.len() == capacity {
        return true;
    }

    passes.push(pass);
    false
}

fn build_conservative_pass(
    list: &DisplayList,
    target: &Surface,
    dirty: &Region,
    barrier_count: u32,
    backend_kind: PlannedBackend,
) -> RenderPass {
    let outcome = if backend_kind == PlannedBackend::Native {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::SoftwareOp
    };
    let mut bounds = dirty.bounds();
    if bounds.is_empty() {
        bounds = target.bounds();
    }

    RenderPass {
        kind: pass_kind_from_outcome(outcome),
        outcome,
        first_op: 0,
        op_count: list.commands.len() as u32,
        bounds,
        cost: estimate_pass_cost(
            outcome,
            list.commands.len() as u32,
            bounds,
            target,
            barrier_count,
            FallbackKind::OrderedDirectSoftware,
        ),
        barrier_first: 0,
        barrier_count,
        fallback: if outcome == PlanOutcome::SoftwareFallback {
            FallbackKind::OrderedDirectSoftware
        } else {
            FallbackKind::None
        },
    }
}

fn build_render_passes(
    list: &DisplayList,
    target: &Surface,
    caps: &Caps,
    backend_kind: PlannedBackend,
    capacity: usize,
    dirty: &Region,
    planned_surface: &mut Surface,
    barriers: &mut BarrierPlan,
) -> (Vec<RenderPass>, bool) {
    let mut passes = if capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(capacity)
    };
    let mut pass_overflow = false;
    let mut current_access = SurfaceState::empty();
    let mut state = PlannerState::new(target);
    let mut state_stack = Vec::new();

    barriers.clear();
    for (index, command) in list.commands.iter().enumerate() {
        if command_is_state(command) {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
                current_access = SurfaceState::empty();
            }
            if state.apply(command, target, &mut state_stack).is_err() {
                pass_overflow = true;
                break;
            }
            continue;
        }

        let outcome = outcome_for_command(command, caps, backend_kind, &state, target);
        let kind = pass_kind_from_outcome(outcome);
        let desired_access = access_for_pass_kind(kind);
        let barrier_first;

        if current_access != desired_access {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
            }

            barrier_first = barriers.ops.len() as u32;
            planned_surface.prepare(desired_access, barriers);
            current_access = desired_access;
        } else {
            barrier_first = barriers.ops.len() as u32;
        }

        let bounds = command_dirty_bounds_state(command, target, &state);
        let fallback = fallback_from_outcome(Some(command), caps, outcome, bounds, &state, target);
        let pass = RenderPass {
            kind,
            outcome,
            first_op: index as u32,
            op_count: 1,
            bounds,
            cost: estimate_pass_cost(
                outcome,
                1,
                bounds,
                target,
                barriers.ops.len() as u32 - barrier_first,
                fallback,
            ),
            barrier_first,
            barrier_count: barriers.ops.len() as u32 - barrier_first,
            fallback,
        };

        if !pass_overflow && push_render_pass(&mut passes, capacity, pass, target) {
            pass_overflow = true;
        }
    }

    if current_access.0 != 0 {
        planned_surface.commit(current_access);
    }

    if pass_overflow {
        if capacity == 0 {
            passes.clear();
        } else {
            passes.clear();
            passes.push(build_conservative_pass(
                list,
                target,
                dirty,
                barriers.ops.len() as u32,
                backend_kind,
            ));
        }
    }

    (passes, pass_overflow)
}

fn command_blend(command: &Command) -> Blend {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer
        | Command::Clear { .. } => Blend::Replace,
        Command::FillRect { blend, .. }
        | Command::StrokeRect { blend, .. }
        | Command::StrokeRectStyled { blend, .. }
        | Command::FillRoundedRect { blend, .. }
        | Command::FillRoundedRectRadii { blend, .. }
        | Command::StrokeRoundedRect { blend, .. }
        | Command::StrokeRoundedRectRadii { blend, .. }
        | Command::FillEllipse { blend, .. }
        | Command::StrokeEllipse { blend, .. }
        | Command::StrokeEllipseStyled { blend, .. }
        | Command::Line { blend, .. }
        | Command::LineStyled { blend, .. }
        | Command::GradientRect { blend, .. }
        | Command::Blit { blend, .. }
        | Command::BlitAffine { blend, .. }
        | Command::MaskBlend { blend, .. }
        | Command::FillPath { blend, .. }
        | Command::StrokePath { blend, .. }
        | Command::StrokePathStyled { blend, .. } => *blend,
        Command::DrawVertices { state, .. }
        | Command::DrawMesh { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawMeshMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawMeshTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawMeshMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state.blend,
    }
}

const FNV64_OFFSET: u64 = 14_695_981_039_346_656_037;
const FNV64_PRIME: u64 = 1_099_511_628_211;

fn hash_byte(hash: u64, value: u8) -> u64 {
    (hash ^ value as u64).wrapping_mul(FNV64_PRIME)
}

fn hash_u32(mut hash: u64, value: u32) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

fn hash_u64(mut hash: u64, value: u64) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

fn hash_i32(hash: u64, value: i32) -> u64 {
    hash_u32(hash, value as u32)
}

fn hash_bool(hash: u64, value: bool) -> u64 {
    hash_byte(hash, u8::from(value))
}

fn hash_rect(mut hash: u64, rect: Rect) -> u64 {
    hash = hash_i32(hash, rect.x);
    hash = hash_i32(hash, rect.y);
    hash = hash_i32(hash, rect.w);
    hash_i32(hash, rect.h)
}

fn hash_color(mut hash: u64, color: Color) -> u64 {
    hash = hash_byte(hash, color.r);
    hash = hash_byte(hash, color.g);
    hash = hash_byte(hash, color.b);
    hash_byte(hash, color.a)
}

fn hash_points(mut hash: u64, points: &[Point]) -> u64 {
    hash = hash_u32(hash, points.len() as u32);
    for point in points {
        hash = hash_i32(hash, point.x);
        hash = hash_i32(hash, point.y);
    }
    hash
}

pub fn command_kind_id(command: &Command) -> u32 {
    match command {
        Command::PushState => 100,
        Command::PopState => 101,
        Command::ClipRect { .. } => 102,
        Command::SetTransform { .. } => 103,
        Command::ConcatTransform { .. } => 104,
        Command::ResetTransform => 105,
        Command::SetOpacity { .. } => 106,
        Command::BeginLayer { .. } => 107,
        Command::EndLayer => 108,
        Command::Clear { .. } => 0,
        Command::FillRect { .. } => 1,
        Command::StrokeRect { .. } => 2,
        Command::FillRoundedRect { .. } => 3,
        Command::StrokeRoundedRect { .. } => 4,
        Command::FillEllipse { .. } => 5,
        Command::StrokeEllipse { .. } => 6,
        Command::Line { .. } => 7,
        Command::GradientRect { .. } => 8,
        Command::Blit { .. } => 9,
        Command::MaskBlend { .. } => 10,
        Command::FillPath { .. } => 11,
        Command::StrokePath { .. } => 12,
        Command::DrawVertices { .. } => 13,
        Command::DrawMesh { .. } => 21,
        Command::DrawVerticesMaterial { .. } => 22,
        Command::DrawMeshMaterial { .. } => 23,
        Command::DrawVerticesTransform { .. } => 24,
        Command::DrawMeshTransform { .. } => 25,
        Command::DrawVerticesMaterialTransform { .. } => 26,
        Command::DrawMeshMaterialTransform { .. } => 27,
        Command::DrawVertexArray { .. } => 28,
        Command::DrawVertexArrayMaterial { .. } => 29,
        Command::DrawVertexArrayTransform { .. } => 30,
        Command::DrawVertexArrayMaterialTransform { .. } => 31,
        Command::BlitAffine { .. } => 14,
        Command::StrokeRectStyled { .. } => 15,
        Command::FillRoundedRectRadii { .. } => 16,
        Command::StrokeRoundedRectRadii { .. } => 17,
        Command::StrokeEllipseStyled { .. } => 18,
        Command::LineStyled { .. } => 19,
        Command::StrokePathStyled { .. } => 20,
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlanEncodeResult {
    Continue,
    PassConsumed,
    Abort,
}

pub trait PlanEncoder {
    fn frame_begin(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn caps(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn plan_summary(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn barrier(
        &mut self,
        _pass_index: usize,
        _barrier_index: usize,
        _barrier: BarrierOp,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn pass_begin(
        &mut self,
        _pass_index: usize,
        _pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn op(
        &mut self,
        _pass_index: usize,
        _op_index: usize,
        _pass: &RenderPass,
        _command: &Command,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn pass_end(
        &mut self,
        _pass_index: usize,
        _pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn fallback_surface(
        &mut self,
        _surface_index: usize,
        _surface: &FallbackSurface,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn synthetic_composite(
        &mut self,
        _composite_index: usize,
        _composite: &SyntheticComposite,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn frame_end(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }
}

fn encode_result(result: PlanEncodeResult) -> Result<PlanEncodeResult, &'static str> {
    if result == PlanEncodeResult::Abort {
        Err("plan encoder aborted")
    } else {
        Ok(result)
    }
}

pub fn encode_frame_plan<E: PlanEncoder + ?Sized>(
    encoder: &mut E,
    list: &DisplayList,
    target: &Surface,
    plan: &FramePlan,
) -> Result<(), &'static str> {
    encode_result(encoder.frame_begin(list, target, plan))?;
    encode_result(encoder.caps(list, target, plan))?;
    encode_result(encoder.plan_summary(list, target, plan))?;

    for (pass_index, pass) in plan.passes.iter().enumerate() {
        for barrier_index in pass.barrier_first..pass.barrier_first + pass.barrier_count {
            let Some(barrier) = plan.barriers.ops.get(barrier_index as usize).copied() else {
                break;
            };
            encode_result(encoder.barrier(
                pass_index,
                barrier_index as usize,
                barrier,
                list,
                target,
                plan,
            ))?;
        }

        let consumed = encode_result(encoder.pass_begin(pass_index, pass, list, target, plan))?
            == PlanEncodeResult::PassConsumed;

        if !consumed {
            for op_offset in 0..pass.op_count {
                let op_index = pass.first_op + op_offset;
                let Some(command) = list.commands.get(op_index as usize) else {
                    break;
                };
                encode_result(encoder.op(
                    pass_index,
                    op_index as usize,
                    pass,
                    command,
                    list,
                    target,
                    plan,
                ))?;
            }
        }

        encode_result(encoder.pass_end(pass_index, pass, list, target, plan))?;
    }

    for (surface_index, surface) in plan.fallback_surfaces.iter().enumerate() {
        encode_result(encoder.fallback_surface(surface_index, surface, list, target, plan))?;
    }

    for (composite_index, composite) in plan.synthetic_composites.iter().enumerate() {
        encode_result(encoder.synthetic_composite(composite_index, composite, list, target, plan))?;
    }

    encode_result(encoder.frame_end(list, target, plan))?;
    Ok(())
}

fn command_cache_hint(command: Option<&Command>) -> FallbackCacheHint {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => FallbackCacheHint::StaticCommand,
        Some(Command::MaskBlend { .. }) | Some(Command::BlitAffine { .. }) => {
            FallbackCacheHint::ExternalResourceDependent
        }
        _ => FallbackCacheHint::None,
    }
}

fn command_cache_key(command: Option<&Command>, bounds: Rect) -> u64 {
    let Some(command) = command else {
        return 0;
    };

    let mut hash = FNV64_OFFSET;
    hash = hash_u32(hash, command_kind_id(command));
    hash = hash_rect(hash, bounds);
    hash = hash_u32(hash, command_blend(command) as u32);

    match command {
        Command::GradientRect {
            rect,
            c0,
            c1,
            vertical,
            ..
        } => {
            hash = hash_rect(hash, *rect);
            hash = hash_color(hash, *c0);
            hash = hash_color(hash, *c1);
            hash = hash_bool(hash, *vertical);
        }
        Command::MaskBlend {
            mask,
            mask_rect,
            dst_rect,
            color,
            ..
        } => {
            if mask.has_resource_identity() {
                hash = hash_u64(hash, mask.resource_id);
                hash = hash_u64(hash, mask.generation);
            } else {
                hash = hash_u64(hash, mask.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, mask.width);
            hash = hash_u32(hash, mask.height);
            hash = hash_u32(hash, mask.stride);
            hash = hash_u32(hash, mask.format as u32);
            hash = hash_rect(hash, *mask_rect);
            hash = hash_rect(hash, *dst_rect);
            hash = hash_color(hash, *color);
        }
        Command::BlitAffine {
            src,
            src_rect,
            dst_bounds,
            dst_to_src,
            filter,
            alpha_mode,
            ..
        } => {
            if src.has_resource_identity() {
                hash = hash_u64(hash, src.resource_id);
                hash = hash_u64(hash, src.generation);
            } else {
                hash = hash_u64(hash, src.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, src.width);
            hash = hash_u32(hash, src.height);
            hash = hash_u32(hash, src.stride);
            hash = hash_u32(hash, src.format as u32);
            hash = hash_rect(hash, *src_rect);
            hash = hash_rect(hash, *dst_bounds);
            hash = hash_i32(hash, dst_to_src.m00);
            hash = hash_i32(hash, dst_to_src.m01);
            hash = hash_i32(hash, dst_to_src.m02);
            hash = hash_i32(hash, dst_to_src.m10);
            hash = hash_i32(hash, dst_to_src.m11);
            hash = hash_i32(hash, dst_to_src.m12);
            hash = hash_u32(hash, *filter as u32);
            hash = hash_u32(hash, *alpha_mode as u32);
        }
        Command::FillPath { points, color, .. } => {
            hash = hash_points(hash, points);
            hash = hash_color(hash, *color);
        }
        Command::StrokePath {
            points,
            closed,
            color,
            ..
        } => {
            hash = hash_points(hash, points);
            hash = hash_bool(hash, *closed);
            hash = hash_color(hash, *color);
        }
        _ => {}
    }

    if hash == 0 {
        1
    } else {
        hash
    }
}

fn command_cache_key_stable(command: Option<&Command>) -> bool {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => true,
        Some(Command::MaskBlend { mask, .. }) => mask.has_resource_identity(),
        Some(Command::BlitAffine { src, .. }) => src.has_resource_identity(),
        _ => false,
    }
}

fn command_dependent_resource_id(command: Option<&Command>) -> u64 {
    match command {
        Some(Command::MaskBlend { mask, .. }) if mask.has_resource_identity() => mask.resource_id,
        Some(Command::BlitAffine { src, .. }) if src.has_resource_identity() => src.resource_id,
        _ => 0,
    }
}

fn next_native_pass(passes: &[RenderPass], pass_index: usize) -> u32 {
    passes
        .iter()
        .enumerate()
        .skip(pass_index + 1)
        .find(|(_, pass)| pass.kind == RenderPassKind::Native)
        .map(|(index, _)| index as u32)
        .unwrap_or(pass_index as u32)
}

fn downgrade_fallback_pass(pass: &mut RenderPass, target: &Surface) {
    pass.fallback = FallbackKind::OrderedDirectSoftware;
    pass.cost = estimate_pass_cost(
        pass.outcome,
        pass.op_count,
        pass.bounds,
        target,
        pass.barrier_count,
        pass.fallback,
    );
}

fn build_virtual_fallbacks(
    list: &DisplayList,
    passes: &mut [RenderPass],
    target: &Surface,
    surface_capacity: usize,
    composite_capacity: usize,
) -> (Vec<FallbackSurface>, Vec<SyntheticComposite>, bool, bool) {
    let mut surfaces = if surface_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(surface_capacity)
    };
    let mut composites = if composite_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(composite_capacity)
    };
    let mut surface_overflow = false;
    let mut composite_overflow = false;

    for pass_index in 0..passes.len() {
        if passes[pass_index].fallback != FallbackKind::IndependentPrerender {
            continue;
        }

        if surfaces.len() == surface_capacity || composites.len() == composite_capacity {
            surface_overflow = true;
            composite_overflow = true;
            downgrade_fallback_pass(&mut passes[pass_index], target);
            continue;
        }

        let bounds = passes[pass_index].bounds.normalize();
        let stride = bounds.w.max(0) as u32 * target.format.bytes_per_pixel() as u32;
        let estimated_bytes = stride * bounds.h.max(0) as u32;
        let id = surfaces.len() as u32;
        let composite_pass_index = next_native_pass(passes, pass_index);
        let first_op = passes[pass_index].first_op;
        let op_count = passes[pass_index].op_count;
        let command = list.commands.get(first_op as usize);
        let blend = command.map(command_blend).unwrap_or(Blend::Replace);

        surfaces.push(FallbackSurface {
            id,
            bounds,
            format: target.format,
            stride,
            estimated_bytes,
            producer_pass_index: pass_index as u32,
            composite_pass_index,
            cache_hint: command_cache_hint(command),
            cache_key: command_cache_key(command, bounds),
            cache_key_stable: command_cache_key_stable(command),
            dependent_resource_id: command_dependent_resource_id(command),
        });
        composites.push(SyntheticComposite {
            source_surface_id: id,
            target_bounds: bounds,
            blend,
            insert_after_op: first_op + op_count - 1,
            eligible_backend: PlannedBackend::Native,
        });
    }

    (surfaces, composites, surface_overflow, composite_overflow)
}

pub fn region_area(region: &Region) -> u64 {
    region
        .rects
        .iter()
        .map(|rect| {
            let rect = rect.normalize();
            if rect.is_empty() {
                0
            } else {
                rect.w as u64 * rect.h as u64
            }
        })
        .sum()
}

pub fn build_tiles_into(dirty: &Region, target: &Surface, policy: TilePolicy, tiles: &mut Region) {
    let target_bounds = target.bounds();
    let tile_width = policy.tile_width.max(1) as i32;
    let tile_height = policy.tile_height.max(1) as i32;
    let fallback = dirty.bounds().intersection(target_bounds);

    tiles.clear();
    for rect in &dirty.rects {
        let rect = rect.intersection(target_bounds);
        if rect.is_empty() {
            continue;
        }

        let x_start = rect.x / tile_width * tile_width;
        let y_start = rect.y / tile_height * tile_height;
        let x_end = rect.x + rect.w;
        let y_end = rect.y + rect.h;
        let mut y = y_start;
        while y < y_end {
            let mut x = x_start;
            while x < x_end {
                let tile = Rect::new(x, y, tile_width, tile_height)
                    .intersection(rect)
                    .intersection(target_bounds);
                tiles.append_tile(tile, fallback);
                if tiles.overflow {
                    return;
                }
                x += tile_width;
            }
            y += tile_height;
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Caps {
    pub profile_2d: bool,
    pub profile_3d: bool,
    pub clip: bool,
    pub clear: bool,
    pub fill_rect: bool,
    pub stroke_rect: bool,
    pub stroke_style: bool,
    pub dash_stroke: bool,
    pub rounded_rect: bool,
    pub corner_radii: bool,
    pub ellipse: bool,
    pub line: bool,
    pub blit: bool,
    pub blit_scale: bool,
    pub blit_affine: bool,
    pub filter_nearest: bool,
    pub filter_bilinear: bool,
    pub mask: bool,
    pub path: bool,
    pub gradient: bool,
    pub transform_2d: bool,
    pub opacity: bool,
    pub layer: bool,
    pub depth_stencil: bool,
    pub viewport_3d: bool,
    pub sampler_state_3d: bool,
    pub mvp_matrix: bool,
    pub depth_clip_mode_3d: bool,
    pub mesh_resource: bool,
    pub index_u16: bool,
    pub index_u32: bool,
    pub texture_resource: bool,
    pub material_resource: bool,
    pub render_target: bool,
    pub texture_feedback: bool,
    pub material_solid_color: bool,
    pub material_textured: bool,
    pub vertex_normals: bool,
    pub material_lighting: bool,
    pub directional_light: bool,
    pub point_light: bool,
    pub max_lights: u32,
    pub transform_3d: bool,
    pub normal_matrix_3d: bool,
    pub camera_3d: bool,
    pub vertex_layout: bool,
    pub vertex_streams: bool,
    pub vertex_format_float: bool,
    pub vertex_format_unorm8: bool,
    pub max_vertex_streams: u32,
    pub max_vertex_attributes: u32,
    pub command_list: bool,
}

impl Caps {
    pub const fn soft_reference() -> Self {
        Self {
            profile_2d: true,
            profile_3d: true,
            clip: true,
            clear: true,
            fill_rect: true,
            stroke_rect: true,
            stroke_style: true,
            dash_stroke: true,
            rounded_rect: true,
            corner_radii: true,
            ellipse: true,
            line: true,
            blit: true,
            blit_scale: true,
            blit_affine: true,
            filter_nearest: true,
            filter_bilinear: true,
            mask: true,
            path: true,
            gradient: true,
            transform_2d: true,
            opacity: true,
            layer: true,
            depth_stencil: true,
            viewport_3d: true,
            sampler_state_3d: true,
            mvp_matrix: true,
            depth_clip_mode_3d: true,
            mesh_resource: true,
            index_u16: true,
            index_u32: true,
            texture_resource: true,
            material_resource: true,
            render_target: true,
            texture_feedback: true,
            material_solid_color: true,
            material_textured: true,
            vertex_normals: true,
            material_lighting: true,
            directional_light: true,
            point_light: true,
            max_lights: LIGHT_MAX as u32,
            transform_3d: true,
            normal_matrix_3d: true,
            camera_3d: true,
            vertex_layout: true,
            vertex_streams: true,
            vertex_format_float: true,
            vertex_format_unorm8: true,
            max_vertex_streams: VERTEX_STREAM_MAX as u32,
            max_vertex_attributes: VERTEX_ATTRIBUTE_MAX as u32,
            command_list: true,
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Diagnostics {
    pub op_count: u32,
    pub soft_ops: u32,
    pub unsupported_ops: u32,
    pub pixels_touched: u64,
}

pub trait Backend {
    fn name(&self) -> &'static str;
    fn caps(&self) -> Caps;
    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        CostEstimate::conservative(list, target, plan)
    }
    fn render(&self, list: &DisplayList, target: &mut Surface)
        -> Result<Diagnostics, &'static str>;
}

pub const IDENTITY_MVP: [f32; 16] = [
    1.0, 0.0, 0.0, 0.0, //
    0.0, 1.0, 0.0, 0.0, //
    0.0, 0.0, 1.0, 0.0, //
    0.0, 0.0, 0.0, 1.0,
];

#[cfg(test)]
mod tests {
    use super::*;

    struct TestBackend;
    struct LimitedBackend;
    struct NoCompositeBackend;

    impl Backend for TestBackend {
        fn name(&self) -> &'static str {
            "test-soft"
        }

        fn caps(&self) -> Caps {
            Caps::soft_reference()
        }

        fn render(
            &self,
            _list: &DisplayList,
            _target: &mut Surface,
        ) -> Result<Diagnostics, &'static str> {
            unreachable!("frame planner tests do not render")
        }
    }

    impl Backend for LimitedBackend {
        fn name(&self) -> &'static str {
            "limited-native"
        }

        fn caps(&self) -> Caps {
            Caps {
                profile_2d: true,
                clear: true,
                fill_rect: true,
                line: true,
                blit: true,
                filter_nearest: true,
                clip: true,
                command_list: true,
                ..Caps::default()
            }
        }

        fn render(
            &self,
            _list: &DisplayList,
            _target: &mut Surface,
        ) -> Result<Diagnostics, &'static str> {
            unreachable!("frame planner tests do not render")
        }
    }

    impl Backend for NoCompositeBackend {
        fn name(&self) -> &'static str {
            "no-composite-native"
        }

        fn caps(&self) -> Caps {
            Caps {
                command_list: true,
                ..Caps::default()
            }
        }

        fn render(
            &self,
            _list: &DisplayList,
            _target: &mut Surface,
        ) -> Result<Diagnostics, &'static str> {
            unreachable!("frame planner tests do not render")
        }
    }

    fn rgba(r: u8, g: u8, b: u8, a: u8) -> Color {
        Color::rgba(r, g, b, a)
    }

    #[test]
    fn rect_helpers_normalize_clip_and_union() {
        assert_eq!(Rect::new(10, 12, -4, -6).normalize(), Rect::new(6, 6, 4, 6));
        assert_eq!(
            Rect::new(4, 4, 8, 8).intersection(Rect::new(8, 2, 8, 8)),
            Rect::new(8, 4, 4, 6)
        );
        assert!(Rect::new(0, 0, 4, 4).touches_or_overlaps(Rect::new(4, 0, 4, 4)));
        assert_eq!(
            Rect::new(0, 0, 4, 4).union(Rect::new(8, 8, 2, 2)),
            Rect::new(0, 0, 10, 10)
        );
    }

    #[test]
    fn region_overflow_falls_back_to_union() {
        let mut region = Region::new(1);
        region.add_rect(Rect::new(0, 0, 4, 4));
        region.add_rect(Rect::new(10, 10, 2, 2));
        assert!(region.overflow);
        assert_eq!(region.rects, vec![Rect::new(0, 0, 12, 12)]);
    }

    #[test]
    fn dirty_analysis_uses_2d_bounds() {
        let target = Surface::new(128, 96, Format::Rgba8888);
        let src = Surface::new(4, 4, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(4, 5, 10, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.line(20, 20, 25, 22, rgba(0, 255, 0, 255), Blend::Replace);
        list.fill_path(
            vec![
                Point { x: 60, y: 10 },
                Point { x: 70, y: 10 },
                Point { x: 65, y: 20 },
            ],
            rgba(0, 0, 255, 255),
            Blend::Replace,
        );
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(90, 40, 20, 10),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let plan = list.analyze_limited(&target, TilePolicy::default(), 8, 64);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects.len(), 4);
        assert!(plan.dirty.rects.contains(&Rect::new(4, 5, 10, 8)));
        assert!(plan.dirty.rects.contains(&Rect::new(20, 20, 6, 3)));
        assert!(plan.dirty.rects.contains(&Rect::new(60, 10, 11, 11)));
        assert!(plan.dirty.rects.contains(&Rect::new(90, 40, 20, 10)));
    }

    #[test]
    fn dirty_analysis_replays_path_state() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.push_state().unwrap();
        list.clip_rect(Rect::new(8, 4, 4, 8));
        list.set_transform(Transform2d {
            m00: 65_536,
            m01: 0,
            m02: 4 * 65_536,
            m10: 0,
            m11: 65_536,
            m12: 2 * 65_536,
        });
        list.fill_path(
            vec![
                Point { x: 2, y: 2 },
                Point { x: 10, y: 2 },
                Point { x: 6, y: 10 },
            ],
            rgba(0, 0, 255, 255),
            Blend::Replace,
        );
        list.pop_state().unwrap();

        let plan = list.analyze_limited(&target, TilePolicy::default(), 4, 8);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects, vec![Rect::new(8, 4, 4, 8)]);
    }

    #[test]
    fn dirty_analysis_replays_shape_state() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.push_state().unwrap();
        list.set_transform(Transform2d {
            m00: 65_536,
            m01: 0,
            m02: 4 * 65_536,
            m10: 0,
            m11: 65_536,
            m12: 2 * 65_536,
        });
        list.clip_rect(Rect::new(8, 7, 10, 4));
        list.fill_rounded_rect(
            Rect::new(2, 3, 10, 7),
            3,
            rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        list.stroke_ellipse(
            Rect::new(40, 40, 8, 8),
            2,
            rgba(0, 255, 0, 255),
            Blend::Replace,
        );
        list.pop_state().unwrap();

        let plan = list.analyze_limited(&target, TilePolicy::default(), 4, 8);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects, vec![Rect::new(12, 9, 4, 3)]);
    }

    #[test]
    fn dirty_analysis_layer_uses_composite_bounds_only() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.begin_layer(Rect::new(12, 10, 16, 14), 192, Blend::SrcOver)
            .unwrap();
        list.fill_rect(
            Rect::new(0, 0, 64, 64),
            rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        list.begin_layer(Rect::new(16, 14, 4, 4), 128, Blend::SrcOver)
            .unwrap();
        list.fill_rect(
            Rect::new(16, 14, 4, 4),
            rgba(0, 255, 0, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        list.end_layer().unwrap();

        let plan = list.analyze_limited(&target, TilePolicy::default(), 4, 8);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects, vec![Rect::new(12, 10, 16, 14)]);
    }

    #[test]
    fn dirty_analysis_layer_replays_state_prefix() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.push_state().unwrap();
        list.clip_rect(Rect::new(10, 10, 12, 12));
        list.begin_layer(Rect::new(8, 8, 16, 16), 255, Blend::Replace)
            .unwrap();
        list.fill_rect(
            Rect::new(0, 0, 64, 64),
            rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        list.end_layer().unwrap();
        list.pop_state().unwrap();

        let plan = list.analyze_limited(&target, TilePolicy::default(), 4, 8);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects, vec![Rect::new(10, 10, 12, 12)]);

        let mut list = DisplayList::default();
        list.push_state().unwrap();
        list.set_transform(Transform2d {
            m00: 65_536,
            m01: 0,
            m02: 4 * 65_536,
            m10: 0,
            m11: 65_536,
            m12: 2 * 65_536,
        });
        list.begin_layer(Rect::new(4, 4, 8, 8), 255, Blend::Replace)
            .unwrap();
        list.fill_rect(Rect::new(4, 4, 8, 8), rgba(0, 255, 0, 255), Blend::Replace);
        list.end_layer().unwrap();
        list.pop_state().unwrap();

        let plan = list.analyze_limited(&target, TilePolicy::default(), 4, 8);
        assert!(!plan.dirty.overflow);
        assert_eq!(plan.dirty.rects, vec![Rect::new(8, 6, 8, 8)]);
    }

    #[test]
    fn tile_split_outputs_clipped_tiles() {
        let target = Surface::new(128, 96, Format::Rgba8888);
        let mut dirty = Region::new(1);
        let mut tiles = Region::new(4);

        dirty.add_rect(Rect::new(60, 60, 10, 10));
        build_tiles_into(
            &dirty,
            &target,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            &mut tiles,
        );
        assert!(!tiles.overflow);
        assert_eq!(tiles.rects.len(), 4);
        assert!(tiles.rects.contains(&Rect::new(60, 60, 4, 4)));
        assert!(tiles.rects.contains(&Rect::new(64, 60, 6, 4)));
        assert!(tiles.rects.contains(&Rect::new(60, 64, 4, 6)));
        assert!(tiles.rects.contains(&Rect::new(64, 64, 6, 6)));
    }

    #[test]
    fn tile_overflow_falls_back_to_dirty_union() {
        let target = Surface::new(128, 96, Format::Rgba8888);
        let mut dirty = Region::new(1);
        let mut tiles = Region::new(1);

        dirty.add_rect(Rect::new(20, 20, 40, 40));
        build_tiles_into(
            &dirty,
            &target,
            TilePolicy {
                tile_width: 16,
                tile_height: 16,
            },
            &mut tiles,
        );
        assert!(tiles.overflow);
        assert_eq!(tiles.rects, vec![Rect::new(20, 20, 40, 40)]);
    }

    #[test]
    fn resource_cpu_write_to_gpu_read_flushes_and_transfers() {
        let mut surface = Surface::new(16, 16, Format::Rgba8888);
        let mut plan = BarrierPlan::new(4);

        surface.set_resource(42, 7);
        surface.commit(SurfaceState::CPU_WRITE);
        assert!(surface.state.contains(SurfaceState::DIRTY_CPU));
        assert_eq!(surface.generation, 8);
        surface.prepare(SurfaceState::GPU_READ, &mut plan);

        assert_eq!(
            plan.ops,
            vec![BarrierOp::FlushCpu, BarrierOp::OwnershipTransfer]
        );
        assert!(!plan.overflow);
        assert!(surface.state.contains(SurfaceState::GPU_READ));
        assert!(!surface.state.contains(SurfaceState::DIRTY_CPU));
    }

    #[test]
    fn resource_gpu_write_to_cpu_read_waits_and_invalidates() {
        let mut surface = Surface::new(16, 16, Format::Rgba8888);
        let mut plan = BarrierPlan::new(4);

        surface.commit(SurfaceState::GPU_WRITE);
        surface.prepare(SurfaceState::CPU_READ, &mut plan);

        assert_eq!(
            plan.ops,
            vec![
                BarrierOp::WaitGpu,
                BarrierOp::InvalidateCpu,
                BarrierOp::OwnershipTransfer
            ]
        );
        assert!(!plan.overflow);
        assert!(surface.state.contains(SurfaceState::CPU_READ));
        assert!(!surface.state.contains(SurfaceState::DIRTY_GPU));
    }

    #[test]
    fn resource_identity_helpers_track_generation() {
        let mut surface = Surface::new(16, 16, Format::Rgba8888);

        assert!(!surface.has_resource_identity());
        surface.set_resource(123, 9);
        assert!(surface.has_resource_identity());
        assert_eq!(surface.resource_id, 123);
        assert_eq!(surface.generation, 9);
        surface.bump_generation();
        assert_eq!(surface.generation, 10);

        let surface = Surface::new(4, 4, Format::A8).with_resource(99, 3);
        assert_eq!(surface.resource_id, 99);
        assert_eq!(surface.generation, 3);
    }

    #[test]
    fn resource_registry_lifecycle_tracks_surfaces() {
        let mut registry = ResourceRegistry::new(1);
        let mut surface = Surface::new(16, 16, Format::Rgba8888);
        let mut other = Surface::new(8, 8, Format::A8);

        registry
            .register_surface(&mut surface, ResourceKind::Mask, 0)
            .unwrap();
        assert!(surface.has_resource_identity());
        assert_eq!(surface.resource_id, 1);
        assert_eq!(surface.generation, 1);
        assert_eq!(surface.resource_slot, Some(0));
        assert_eq!(registry.len(), 1);
        assert_eq!(
            registry.find(surface.resource_id).unwrap().kind,
            ResourceKind::Mask
        );
        registry
            .set_cache_policy(
                surface.resource_id,
                CacheClass::Mask,
                CachePriority::Pinned,
                256,
                0x55,
            )
            .unwrap();
        let entry = registry.find(surface.resource_id).unwrap();
        assert_eq!(entry.cache_class, Some(CacheClass::Mask));
        assert_eq!(entry.cache_priority, CachePriority::Pinned);
        assert_eq!(entry.cache_bytes, 256);
        assert_eq!(entry.cache_flags, 0x55);

        assert!(registry
            .register_surface(&mut other, ResourceKind::Surface, 0)
            .is_err());

        registry
            .commit_surface(&mut surface, SurfaceState::CPU_WRITE)
            .unwrap();
        assert_eq!(surface.generation, 2);
        assert_eq!(registry.find(surface.resource_id).unwrap().generation, 2);

        let resource_id = surface.resource_id;
        assert_eq!(registry.bump(resource_id), Some(3));
        let slot = surface.resource_slot.unwrap();
        registry.attach_surface(&mut surface, slot).unwrap();
        assert_eq!(surface.generation, 3);

        registry.release(resource_id).unwrap();
        assert!(registry.is_empty());
        assert!(registry.find(resource_id).is_none());
        assert!(registry.release(resource_id).is_err());
    }

    #[test]
    fn resource_cache_store_lookup_and_invalidate() {
        let mut surface = Surface::new(4, 2, Format::A8).with_resource(7, 3);
        surface.stride = 6;
        surface.pixels = vec![1, 2, 3, 4, 99, 99, 5, 6, 7, 8, 88, 88];
        let mut cache = ResourceCache::new(16, 2);

        assert_eq!(
            cache
                .store_surface(&surface, CacheClass::Mask, CachePriority::Normal)
                .unwrap(),
            CacheDecision::Store
        );
        assert_eq!(cache.entry_count(), 1);
        assert_eq!(cache.bytes_used(), 8);

        let cached = cache
            .lookup_surface(7, 3, CacheClass::Mask)
            .expect("cache hit");
        assert_eq!(cached.width, 4);
        assert_eq!(cached.height, 2);
        assert_eq!(cached.stride, 4);
        assert_eq!(cached.pixels, vec![1, 2, 3, 4, 5, 6, 7, 8]);
        assert!(cache.lookup_surface(7, 4, CacheClass::Mask).is_none());

        cache.invalidate_resource(7);
        assert!(cache.lookup_surface(7, 3, CacheClass::Mask).is_none());
    }

    #[test]
    fn resource_cache_policy_budget_and_pinned_protection() {
        let mut a = Surface::new(2, 2, Format::A8).with_resource(1, 1);
        let mut b = Surface::new(2, 2, Format::A8).with_resource(2, 1);
        a.pixels = vec![1, 2, 3, 4];
        b.pixels = vec![5, 6, 7, 8];

        let mut cache = ResourceCache::new(8, 2);
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::Mask,
            default_priority: CachePriority::Normal,
            byte_budget: 4,
            entry_budget: 1,
            allow_evict: true,
            allow_store: true,
        });

        assert_eq!(
            cache
                .store_surface(&a, CacheClass::Mask, CachePriority::Normal)
                .unwrap(),
            CacheDecision::Store
        );
        assert_eq!(
            cache
                .store_surface(&b, CacheClass::Mask, CachePriority::Normal)
                .unwrap(),
            CacheDecision::EvictAndStore
        );
        assert!(cache.lookup_surface(1, 1, CacheClass::Mask).is_none());
        assert!(cache.lookup_surface(2, 1, CacheClass::Mask).is_some());

        cache.clear();
        assert!(cache
            .store_surface(&a, CacheClass::Mask, CachePriority::Pinned)
            .is_ok());
        assert_eq!(
            cache
                .store_surface(&b, CacheClass::Mask, CachePriority::Normal)
                .unwrap(),
            CacheDecision::Bypass
        );

        cache.clear();
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::Mask,
            default_priority: CachePriority::Normal,
            byte_budget: 4,
            entry_budget: 1,
            allow_evict: true,
            allow_store: false,
        });
        assert_eq!(
            cache
                .store_surface(&a, CacheClass::Mask, CachePriority::Normal)
                .unwrap(),
            CacheDecision::Bypass
        );
        assert_eq!(cache.entry_count(), 0);

        cache.clear_policy();
        assert!(cache
            .store_surface(&a, CacheClass::GlyphAtlas, CachePriority::Normal)
            .is_ok());
        assert!(cache.lookup_surface(1, 1, CacheClass::GlyphAtlas).is_some());
    }

    #[test]
    fn resource_cache_rejects_pixel_arena_shortage() {
        let surface = Surface::new(4, 1, Format::A8).with_resource(11, 1);
        let mut cache = ResourceCache::new(3, 1);

        assert_eq!(
            cache
                .store_surface(&surface, CacheClass::Mask, CachePriority::Normal)
                .unwrap_err(),
            CacheDecision::Reject
        );
        assert_eq!(cache.entry_count(), 0);
    }

    #[test]
    fn glyph_atlas_allocates_uploads_and_exports_mask_surface() {
        let mut registry = ResourceRegistry::new(1);
        let mut atlas = GlyphAtlas::new(8, 4, 3);
        atlas.register(&mut registry, 0).unwrap();
        let atlas_resource_id = atlas.surface.resource_id;

        let rect = atlas.upload(10, 3, 2, &[1, 2, 3, 4, 5, 6], 3).unwrap();
        assert_eq!(rect, Rect::new(0, 0, 3, 2));
        assert_eq!(atlas.surface.generation, 2);
        atlas.sync_registry(&mut registry).unwrap();
        assert_eq!(
            registry.find(atlas_resource_id).unwrap().generation,
            atlas.surface.generation
        );
        assert_eq!(atlas.surface.pixels[0], 1);
        assert_eq!(atlas.surface.pixels[2], 3);
        assert_eq!(atlas.surface.pixels[8], 4);

        let rect = atlas
            .upload(11, 4, 2, &[7, 8, 9, 10, 11, 12, 13, 14], 4)
            .unwrap();
        assert_eq!(rect, Rect::new(3, 0, 4, 2));
        let rect = atlas
            .upload(12, 3, 2, &[15, 16, 17, 18, 19, 20], 3)
            .unwrap();
        assert_eq!(rect, Rect::new(0, 2, 3, 2));

        let (mask, mask_rect) = atlas.mask_surface(11).unwrap();
        assert_eq!(mask.width, 4);
        assert_eq!(mask.height, 2);
        assert_eq!(mask.stride, 4);
        assert_eq!(mask.pixels, vec![7, 8, 9, 10, 11, 12, 13, 14]);
        assert_eq!(mask.resource_id, atlas_resource_id);
        assert_eq!(mask.generation, atlas.surface.generation);
        assert_eq!(mask_rect, Rect::new(0, 0, 4, 2));
        assert!(atlas.allocate(13, 1, 1).is_err());
    }

    #[test]
    fn glyph_run_expands_to_mask_blend_commands() {
        let mut atlas = GlyphAtlas::new(8, 4, 2);
        atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
        atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();

        let mut list = DisplayList::default();
        list.clear(rgba(4, 5, 6, 255));
        list.glyph_run_mask_blend(
            &atlas,
            &[
                GlyphInstance {
                    glyph_id: 1,
                    x: 1,
                    y: 1,
                },
                GlyphInstance {
                    glyph_id: 2,
                    x: 4,
                    y: 2,
                },
            ],
            rgba(200, 20, 40, 255),
            Blend::SrcOver,
        )
        .unwrap();

        assert_eq!(list.commands.len(), 3);
        match &list.commands[1] {
            Command::MaskBlend {
                mask,
                mask_rect,
                dst_rect,
                ..
            } => {
                assert_eq!(*mask_rect, Rect::new(0, 0, 2, 2));
                assert_eq!(*dst_rect, Rect::new(1, 1, 2, 2));
                assert_eq!(mask.pixels, vec![255, 128, 64, 0]);
            }
            other => panic!("unexpected command: {other:?}"),
        }

        assert!(list
            .glyph_run_mask_blend(
                &atlas,
                &[GlyphInstance {
                    glyph_id: 99,
                    x: 0,
                    y: 0,
                }],
                rgba(0, 0, 0, 255),
                Blend::Replace,
            )
            .is_err());
    }

    #[test]
    fn text_layout_positions_preshaped_glyphs() {
        let glyphs = [
            TextGlyph {
                glyph_id: 1,
                advance_x: 3,
                offset_x: 1,
                offset_y: -1,
            },
            TextGlyph {
                glyph_id: 2,
                advance_x: 4,
                offset_x: 0,
                offset_y: 0,
            },
        ];
        let layout = TextLayout {
            baseline_x: 1,
            baseline_y: 2,
            glyphs: &glyphs,
            capacity: 2,
        };
        let instances = layout_glyphs(&layout).unwrap();
        assert_eq!(
            instances,
            vec![
                GlyphInstance {
                    glyph_id: 1,
                    x: 2,
                    y: 1,
                },
                GlyphInstance {
                    glyph_id: 2,
                    x: 4,
                    y: 2,
                },
            ]
        );

        let empty = TextLayout {
            baseline_x: 10,
            baseline_y: 20,
            glyphs: &[],
            capacity: 0,
        };
        assert!(layout_glyphs(&empty).unwrap().is_empty());

        let short = TextLayout {
            capacity: 1,
            ..layout
        };
        assert!(layout_glyphs(&short).is_err());
    }

    #[test]
    fn text_mask_blend_expands_layout_to_mask_blends() {
        let mut atlas = GlyphAtlas::new(8, 4, 2);
        atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
        atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();
        let glyphs = [
            TextGlyph {
                glyph_id: 1,
                advance_x: 3,
                offset_x: 1,
                offset_y: -1,
            },
            TextGlyph {
                glyph_id: 2,
                advance_x: 4,
                offset_x: 0,
                offset_y: 0,
            },
        ];
        let layout = TextLayout {
            baseline_x: 1,
            baseline_y: 2,
            glyphs: &glyphs,
            capacity: 2,
        };

        let mut list = DisplayList::default();
        list.text_mask_blend(&atlas, &layout, rgba(200, 20, 40, 255), Blend::SrcOver)
            .unwrap();
        assert_eq!(list.commands.len(), 2);
        match &list.commands[0] {
            Command::MaskBlend {
                mask_rect,
                dst_rect,
                ..
            } => {
                assert_eq!(*mask_rect, Rect::new(0, 0, 2, 2));
                assert_eq!(*dst_rect, Rect::new(2, 1, 2, 2));
            }
            other => panic!("unexpected command: {other:?}"),
        }

        let missing = [TextGlyph {
            glyph_id: 99,
            advance_x: 0,
            offset_x: 0,
            offset_y: 0,
        }];
        let missing_layout = TextLayout {
            baseline_x: 0,
            baseline_y: 0,
            glyphs: &missing,
            capacity: 1,
        };
        assert!(list
            .text_mask_blend(&atlas, &missing_layout, rgba(0, 0, 0, 255), Blend::Replace)
            .is_err());
    }

    #[test]
    fn surface_conversion_and_converted_cache_are_format_specific() {
        let mut source = Surface::new(2, 2, Format::Rgba8888).with_resource(70, 3);
        source.pixels = vec![
            255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 64, 255, 255, 255, 32,
        ];

        let rgb565 = convert_surface(&source, Format::Rgb565).unwrap();
        assert_eq!(
            rgb565.pixels,
            vec![0x00, 0xf8, 0xe0, 0x07, 0x1f, 0x00, 0xff, 0xff]
        );
        let alpha = convert_surface(&source, Format::A8).unwrap();
        assert_eq!(alpha.pixels, vec![255, 128, 64, 32]);

        let mut cache = ResourceCache::new(32, 3);
        assert_eq!(
            cache
                .store_converted(&source, &rgb565, CachePriority::Normal)
                .unwrap(),
            CacheDecision::Store
        );
        let cached = cache
            .lookup_converted(70, 3, Format::Rgb565)
            .expect("converted cache hit");
        assert_eq!(cached.format, Format::Rgb565);
        assert_eq!(cached.pixels, rgb565.pixels);
        assert!(cache.lookup_converted(70, 4, Format::Rgb565).is_none());
        assert!(cache.lookup_converted(70, 3, Format::A8).is_none());

        cache
            .store_converted(&source, &alpha, CachePriority::Normal)
            .unwrap();
        let cached = cache
            .lookup_converted(70, 3, Format::A8)
            .expect("A8 converted cache hit");
        assert_eq!(cached.stride, 2);
        assert_eq!(cached.pixels, alpha.pixels);
    }

    #[test]
    fn image_decode_cached_hits_misses_and_ignores_store_failure() {
        let calls = std::cell::Cell::new(0u8);
        let decode = |desc: &ImageDecodeDesc<'_>, surface: &mut Surface| {
            calls.set(calls.get() + 1);
            if desc.format != Format::Rgba8888 {
                return Err("unsupported format");
            }

            for y in 0..surface.height as usize {
                for x in 0..surface.width as usize {
                    let offset = y * surface.stride as usize + x * 4;
                    surface.pixels[offset] = 10 + calls.get();
                    surface.pixels[offset + 1] = 20 + x as u8;
                    surface.pixels[offset + 2] = 30 + y as u8;
                    surface.pixels[offset + 3] = 255;
                }
            }

            Ok(())
        };
        let mut cache = ResourceCache::new(16, 1);
        let mut output = Surface::new(2, 2, Format::Rgba8888);
        let desc = ImageDecodeDesc {
            resource_id: 99,
            generation: 1,
            width: 2,
            height: 2,
            format: Format::Rgba8888,
            priority: CachePriority::Normal,
            decode: &decode,
        };

        assert_eq!(
            decode_image_cached(Some(&mut cache), &desc, &mut output).unwrap(),
            CacheDecision::Store
        );
        assert_eq!(calls.get(), 1);
        assert_eq!(output.pixels[0], 11);

        let mut second = Surface::new(2, 2, Format::Rgba8888);
        assert_eq!(
            decode_image_cached(Some(&mut cache), &desc, &mut second).unwrap(),
            CacheDecision::Bypass
        );
        assert_eq!(calls.get(), 1);
        assert_eq!(second.pixels, output.pixels);

        let next_desc = ImageDecodeDesc {
            generation: 2,
            ..desc
        };
        let mut third = Surface::new(2, 2, Format::Rgba8888);
        decode_image_cached(Some(&mut cache), &next_desc, &mut third).unwrap();
        assert_eq!(calls.get(), 2);
        assert_eq!(third.pixels[0], 12);

        cache.clear();
        cache.set_policy(CachePolicy {
            cache_class: CacheClass::DecodedImage,
            default_priority: CachePriority::Normal,
            byte_budget: 1,
            entry_budget: 1,
            allow_evict: true,
            allow_store: true,
        });
        let reject_desc = ImageDecodeDesc {
            generation: 3,
            ..desc
        };
        let mut rejected = Surface::new(2, 2, Format::Rgba8888);
        assert_eq!(
            decode_image_cached(Some(&mut cache), &reject_desc, &mut rejected).unwrap(),
            CacheDecision::Reject
        );
        assert_eq!(calls.get(), 3);
        assert_eq!(rejected.pixels[0], 13);

        let fail = |_desc: &ImageDecodeDesc<'_>, _surface: &mut Surface| Err("decode failed");
        let fail_desc = ImageDecodeDesc {
            decode: &fail,
            generation: 4,
            ..desc
        };
        let mut failed = Surface::new(2, 2, Format::Rgba8888);
        assert_eq!(
            decode_image_cached(Some(&mut cache), &fail_desc, &mut failed),
            Err("decode failed")
        );
    }

    #[test]
    fn resource_cpu_write_to_display_read_flushes_and_syncs() {
        let mut surface = Surface::new(16, 16, Format::Rgba8888);
        let mut plan = BarrierPlan::new(4);

        surface.commit(SurfaceState::CPU_WRITE);
        surface.prepare(SurfaceState::DISPLAY_READ, &mut plan);

        assert_eq!(
            plan.ops,
            vec![
                BarrierOp::FlushCpu,
                BarrierOp::DisplaySync,
                BarrierOp::OwnershipTransfer
            ]
        );
        assert!(!plan.overflow);
        assert!(surface.state.contains(SurfaceState::DISPLAY_READ));
        assert!(!surface.state.contains(SurfaceState::DIRTY_CPU));
    }

    #[test]
    fn resource_overflow_marks_conservative_barrier_plan() {
        let mut surface = Surface::new(16, 16, Format::Rgba8888);
        let mut plan = BarrierPlan::new(1);

        surface.commit(SurfaceState::GPU_WRITE);
        surface.prepare(SurfaceState::CPU_READ, &mut plan);

        assert!(plan.overflow);
        assert_eq!(plan.ops, vec![BarrierOp::WaitGpu]);
        assert!(surface.state.contains(SurfaceState::CPU_READ));
    }

    #[test]
    fn frame_plan_collects_dirty_tiles_barriers_and_stats() {
        let mut target = Surface::new(128, 96, Format::Rgba8888);
        target.state = SurfaceState::GPU_WRITE | SurfaceState::DIRTY_GPU;
        let original_state = target.state;
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(4, 5, 10, 8), rgba(255, 0, 0, 255), Blend::Replace);

        let plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 16,
                barrier_capacity: 4,
                pass_capacity: 4,
                fallback_surface_capacity: 4,
                composite_capacity: 4,
            },
        );

        assert_eq!(target.state, original_state);
        assert_eq!(plan.backend_kind, PlannedBackend::Soft);
        assert_eq!(plan.stats.op_count, 1);
        assert_eq!(plan.stats.soft_ops, 1);
        assert_eq!(plan.stats.native_ops, 0);
        assert_eq!(plan.stats.unsupported_ops, 0);
        assert_eq!(plan.stats.submit_count, 1);
        assert_eq!(plan.stats.barrier_count, 3);
        assert_eq!(plan.stats.estimated_submit_count, 1);
        assert_eq!(plan.stats.estimated_barrier_count, 3);
        assert!(!plan.stats.dirty_overflow);
        assert!(!plan.stats.tile_overflow);
        assert!(!plan.stats.barrier_overflow);
        assert_eq!(plan.outcomes.software_op, 1);
        assert_eq!(plan.outcomes.native_hardware, 0);
        assert_eq!(plan.outcomes.software_fallback, 0);
        assert_eq!(plan.outcomes.unsupported, 0);
        assert!(plan.cost.cpu_cycles > 0);
        assert_eq!(plan.cost.gpu_cycles, 0);
        assert!(plan.cost.bus_bytes_written > 0);
        assert_eq!(plan.cost.submit_count, 1);
        assert_eq!(plan.cost.barrier_count, 3);
        assert_eq!(plan.cost.command_bytes, 32);
        assert_eq!(plan.stats.pass_count, 1);
        assert!(!plan.stats.pass_overflow);
        assert_eq!(plan.passes.len(), 1);
        assert_eq!(plan.passes[0].kind, RenderPassKind::Software);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::SoftwareOp);
        assert_eq!(plan.passes[0].first_op, 0);
        assert_eq!(plan.passes[0].op_count, 1);
        assert_eq!(plan.passes[0].fallback, FallbackKind::None);
        assert_eq!(plan.dirty.rects, vec![Rect::new(4, 5, 10, 8)]);
        assert!(!plan.tiles.rects.is_empty());
        assert_eq!(
            plan.barriers.ops,
            vec![
                BarrierOp::WaitGpu,
                BarrierOp::InvalidateCpu,
                BarrierOp::OwnershipTransfer
            ]
        );
        assert!(plan.planned_surface_state.contains(SurfaceState::CPU_WRITE));
        assert!(!plan.planned_surface_state.contains(SurfaceState::DIRTY_GPU));
    }

    #[test]
    fn frame_plan_capacity_overflow_flags() {
        let mut target = Surface::new(128, 96, Format::Rgba8888);
        target.state = SurfaceState::GPU_WRITE | SurfaceState::DIRTY_GPU;
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.fill_rect(
            Rect::new(80, 80, 12, 12),
            rgba(0, 255, 0, 255),
            Blend::Replace,
        );

        let plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy {
                tile_width: 16,
                tile_height: 16,
            },
            FramePlanLimits {
                dirty_capacity: 1,
                tile_capacity: 1,
                barrier_capacity: 1,
                pass_capacity: 1,
                fallback_surface_capacity: 1,
                composite_capacity: 1,
            },
        );

        assert!(plan.stats.dirty_overflow);
        assert!(plan.stats.tile_overflow);
        assert!(plan.stats.barrier_overflow);
        assert_eq!(plan.stats.barrier_count, 1);
        assert_eq!(plan.cost.barrier_count, 1);
        assert_eq!(plan.barriers.ops, vec![BarrierOp::WaitGpu]);
        assert!(!plan.stats.pass_overflow);
        assert_eq!(plan.passes.len(), 1);
        assert_eq!(plan.passes[0].op_count, 2);
    }

    #[test]
    fn frame_plan_default_estimate_and_software_fallback() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.commands.push(Command::GradientRect {
            rect: Rect::new(16, 16, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 4,
                fallback_surface_capacity: 4,
                composite_capacity: 4,
            },
        );

        assert_eq!(plan.backend_kind, PlannedBackend::Mixed);
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 1);
        assert_eq!(plan.stats.unsupported_ops, 0);
        assert_eq!(plan.outcomes.native_hardware, 1);
        assert_eq!(plan.outcomes.software_fallback, 1);
        assert_eq!(plan.outcomes.software_op, 0);
        assert_eq!(plan.outcomes.unsupported, 0);
        assert!(plan.cost.cpu_cycles > 0);
        assert_eq!(plan.cost.command_bytes, 64);
        assert_eq!(plan.cost.submit_count, 1);
        assert_eq!(plan.stats.pass_count, 2);
        assert_eq!(plan.passes.len(), 2);
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::NativeHardware);
        assert_eq!(plan.passes[0].first_op, 0);
        assert_eq!(plan.passes[0].op_count, 1);
        assert!(plan.passes[0].cost.gpu_cycles > 0);
        assert_eq!(plan.passes[1].kind, RenderPassKind::Software);
        assert_eq!(plan.passes[1].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[1].fallback, FallbackKind::IndependentPrerender);
        assert!(plan.passes[1].cost.temporary_bytes > 0);
        assert_eq!(plan.passes[1].first_op, 1);
        assert_eq!(plan.passes[1].op_count, 1);
        assert!(plan.passes[1].barrier_count >= 2);
        assert_eq!(plan.stats.fallback_independent, 1);
        assert_eq!(plan.stats.fallback_ordered_direct, 0);
        assert_eq!(plan.stats.fallback_readback, 0);
        assert_eq!(plan.stats.fallback_surface_count, 1);
        assert_eq!(plan.stats.synthetic_composite_count, 1);
        assert!(!plan.stats.fallback_surface_overflow);
        assert!(!plan.stats.synthetic_composite_overflow);
        assert_eq!(plan.fallback_surfaces.len(), 1);
        assert_eq!(plan.fallback_surfaces[0].id, 0);
        assert_eq!(plan.fallback_surfaces[0].bounds, plan.passes[1].bounds);
        assert_eq!(plan.fallback_surfaces[0].format, Format::Rgba8888);
        assert_eq!(plan.fallback_surfaces[0].stride, 32);
        assert_eq!(plan.fallback_surfaces[0].estimated_bytes, 256);
        assert_eq!(plan.fallback_surfaces[0].producer_pass_index, 1);
        assert_eq!(plan.fallback_surfaces[0].composite_pass_index, 1);
        assert_eq!(plan.synthetic_composites.len(), 1);
        assert_eq!(plan.synthetic_composites[0].source_surface_id, 0);
        assert_eq!(
            plan.synthetic_composites[0].target_bounds,
            plan.passes[1].bounds
        );
        assert_eq!(plan.synthetic_composites[0].blend, Blend::Replace);
        assert_eq!(plan.synthetic_composites[0].insert_after_op, 1);
        assert_eq!(
            plan.synthetic_composites[0].eligible_backend,
            PlannedBackend::Native
        );
    }

    #[test]
    fn frame_plan_groups_mixed_render_islands() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let original_state = target.state;
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.line(2, 16, 8, 16, rgba(255, 255, 255, 255), Blend::Replace);
        list.commands.push(Command::GradientRect {
            rect: Rect::new(16, 16, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: true,
            blend: Blend::Replace,
        });
        list.fill_rect(
            Rect::new(32, 32, 8, 8),
            rgba(0, 0, 255, 255),
            Blend::Replace,
        );

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 8,
                tile_capacity: 16,
                barrier_capacity: 8,
                pass_capacity: 4,
                fallback_surface_capacity: 4,
                composite_capacity: 4,
            },
        );

        assert_eq!(target.state, original_state);
        assert_eq!(plan.backend_kind, PlannedBackend::Mixed);
        assert_eq!(plan.stats.pass_count, 3);
        assert!(!plan.stats.pass_overflow);
        assert_eq!(plan.passes.len(), 3);
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::NativeHardware);
        assert_eq!(plan.passes[0].first_op, 0);
        assert_eq!(plan.passes[0].op_count, 2);
        assert!(plan.passes[0].cost.gpu_cycles > 0);
        assert_eq!(plan.passes[1].kind, RenderPassKind::Software);
        assert_eq!(plan.passes[1].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[1].fallback, FallbackKind::IndependentPrerender);
        assert!(plan.passes[1].cost.temporary_bytes > 0);
        assert_eq!(plan.passes[1].first_op, 2);
        assert_eq!(plan.passes[1].op_count, 1);
        assert!(plan.passes[1].barrier_count >= 2);
        assert_eq!(plan.passes[2].kind, RenderPassKind::Native);
        assert_eq!(plan.passes[2].outcome, PlanOutcome::NativeHardware);
        assert_eq!(plan.passes[2].first_op, 3);
        assert_eq!(plan.passes[2].op_count, 1);
        assert!(plan.barriers.ops.len() >= 4);
        assert_eq!(plan.stats.fallback_independent, 1);
        assert_eq!(plan.stats.fallback_ordered_direct, 0);
        assert_eq!(plan.stats.fallback_readback, 0);
        assert_eq!(plan.stats.fallback_surface_count, 1);
        assert_eq!(plan.stats.synthetic_composite_count, 1);
        assert_eq!(plan.fallback_surfaces.len(), 1);
        assert_eq!(plan.fallback_surfaces[0].bounds, plan.passes[1].bounds);
        assert_eq!(plan.fallback_surfaces[0].producer_pass_index, 1);
        assert_eq!(plan.fallback_surfaces[0].composite_pass_index, 2);
        assert_eq!(plan.synthetic_composites.len(), 1);
        assert_eq!(plan.synthetic_composites[0].insert_after_op, 2);
        assert!(plan.planned_surface_state.contains(SurfaceState::GPU_WRITE));
        assert!(plan.planned_surface_state.contains(SurfaceState::DIRTY_GPU));
    }

    #[test]
    fn frame_plan_pass_overflow_uses_conservative_fallback() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.commands.push(Command::GradientRect {
            rect: Rect::new(16, 16, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: true,
            blend: Blend::Replace,
        });
        list.fill_rect(
            Rect::new(32, 32, 8, 8),
            rgba(0, 0, 255, 255),
            Blend::Replace,
        );

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 8,
                tile_capacity: 16,
                barrier_capacity: 8,
                pass_capacity: 1,
                fallback_surface_capacity: 1,
                composite_capacity: 1,
            },
        );

        assert!(plan.stats.pass_overflow);
        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.passes.len(), 1);
        assert_eq!(plan.passes[0].first_op, 0);
        assert_eq!(plan.passes[0].op_count, 3);
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert_eq!(plan.fallback_surfaces.len(), 0);
        assert_eq!(plan.synthetic_composites.len(), 0);
    }

    #[test]
    fn frame_plan_fallback_without_composite_is_ordered() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.commands.push(Command::GradientRect {
            rect: Rect::new(16, 16, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let plan = list.plan_for_backend(
            &target,
            &NoCompositeBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 2,
                fallback_surface_capacity: 2,
                composite_capacity: 2,
            },
        );

        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert_eq!(plan.passes[0].cost.temporary_bytes, 0);
        assert_eq!(plan.stats.fallback_independent, 0);
        assert_eq!(plan.stats.fallback_ordered_direct, 1);
        assert_eq!(plan.fallback_surfaces.len(), 0);
        assert_eq!(plan.synthetic_composites.len(), 0);
    }

    #[test]
    fn frame_plan_shape_fallback_is_ordered() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.fill_rounded_rect(
            Rect::new(4, 4, 12, 10),
            4,
            rgba(255, 0, 0, 255),
            Blend::Replace,
        );
        list.stroke_ellipse(
            Rect::new(24, 6, 12, 14),
            2,
            rgba(0, 255, 0, 255),
            Blend::Replace,
        );

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 2,
                fallback_surface_capacity: 2,
                composite_capacity: 2,
            },
        );

        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.stats.soft_ops, 2);
        assert_eq!(plan.outcomes.software_fallback, 2);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert_eq!(plan.passes[0].cost.temporary_bytes, 0);
        assert_eq!(plan.stats.fallback_independent, 0);
        assert_eq!(plan.stats.fallback_ordered_direct, 1);
        assert_eq!(plan.fallback_surfaces.len(), 0);
        assert_eq!(plan.synthetic_composites.len(), 0);
    }

    #[test]
    fn frame_plan_3d_fallback_is_ordered() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();
        let vertices = vec![
            Vertex::new(-0.8, -0.8, 0.2, rgba(255, 0, 0, 255)),
            Vertex::new(0.8, -0.8, 0.2, rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.8, 0.2, rgba(0, 0, 255, 255)),
        ];

        list.commands.push(Command::DrawVertices {
            primitive: Primitive::Triangles,
            vertices,
            indices: Vec::new(),
            texture: None,
            mvp: IDENTITY_MVP,
            state: RenderState3d::default(),
        });

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 2,
                fallback_surface_capacity: 2,
                composite_capacity: 2,
            },
        );

        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert_eq!(plan.passes[0].cost.temporary_bytes, 0);
        assert_eq!(plan.stats.fallback_independent, 0);
        assert_eq!(plan.stats.fallback_ordered_direct, 1);
        assert_eq!(plan.fallback_surfaces.len(), 0);
        assert_eq!(plan.synthetic_composites.len(), 0);
    }

    #[test]
    fn frame_plan_fallback_surface_capacity_overflow_downgrades() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let mut list = DisplayList::default();

        list.commands.push(Command::GradientRect {
            rect: Rect::new(16, 16, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: true,
            blend: Blend::Replace,
        });

        let plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy {
                tile_width: 32,
                tile_height: 32,
            },
            FramePlanLimits {
                dirty_capacity: 4,
                tile_capacity: 8,
                barrier_capacity: 4,
                pass_capacity: 2,
                fallback_surface_capacity: 0,
                composite_capacity: 0,
            },
        );

        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.passes[0].outcome, PlanOutcome::SoftwareFallback);
        assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
        assert_eq!(plan.passes[0].cost.temporary_bytes, 0);
        assert_eq!(plan.stats.fallback_independent, 0);
        assert_eq!(plan.stats.fallback_ordered_direct, 1);
        assert_eq!(plan.stats.fallback_surface_count, 0);
        assert_eq!(plan.stats.synthetic_composite_count, 0);
        assert!(plan.stats.fallback_surface_overflow);
        assert!(plan.stats.synthetic_composite_overflow);
        assert!(plan.fallback_surfaces.is_empty());
        assert!(plan.synthetic_composites.is_empty());
    }

    #[derive(Debug, PartialEq, Eq)]
    enum MockEncodeEvent {
        FrameBegin,
        Caps,
        Summary,
        Barrier,
        PassBegin,
        Op(u32),
        PassEnd,
        Fallback,
        Composite,
        FrameEnd,
    }

    #[derive(Default)]
    struct MockPlanEncoder {
        events: Vec<MockEncodeEvent>,
        consume_pass: bool,
        abort_on_op: bool,
    }

    impl PlanEncoder for MockPlanEncoder {
        fn frame_begin(
            &mut self,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::FrameBegin);
            PlanEncodeResult::Continue
        }

        fn caps(
            &mut self,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::Caps);
            PlanEncodeResult::Continue
        }

        fn plan_summary(
            &mut self,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::Summary);
            PlanEncodeResult::Continue
        }

        fn barrier(
            &mut self,
            _pass_index: usize,
            _barrier_index: usize,
            _barrier: BarrierOp,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::Barrier);
            PlanEncodeResult::Continue
        }

        fn pass_begin(
            &mut self,
            _pass_index: usize,
            _pass: &RenderPass,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::PassBegin);
            if self.consume_pass {
                PlanEncodeResult::PassConsumed
            } else {
                PlanEncodeResult::Continue
            }
        }

        fn op(
            &mut self,
            _pass_index: usize,
            op_index: usize,
            _pass: &RenderPass,
            _command: &Command,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            if self.abort_on_op {
                PlanEncodeResult::Abort
            } else {
                self.events.push(MockEncodeEvent::Op(op_index as u32));
                PlanEncodeResult::Continue
            }
        }

        fn pass_end(
            &mut self,
            _pass_index: usize,
            _pass: &RenderPass,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::PassEnd);
            PlanEncodeResult::Continue
        }

        fn fallback_surface(
            &mut self,
            _surface_index: usize,
            _surface: &FallbackSurface,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::Fallback);
            PlanEncodeResult::Continue
        }

        fn synthetic_composite(
            &mut self,
            _composite_index: usize,
            _composite: &SyntheticComposite,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::Composite);
            PlanEncodeResult::Continue
        }

        fn frame_end(
            &mut self,
            _list: &DisplayList,
            _target: &Surface,
            _plan: &FramePlan,
        ) -> PlanEncodeResult {
            self.events.push(MockEncodeEvent::FrameEnd);
            PlanEncodeResult::Continue
        }
    }

    fn encoder_contract_list() -> DisplayList {
        let mut list = DisplayList::default();
        list.clear(rgba(1, 2, 3, 255));
        list.fill_rect(Rect::new(1, 1, 4, 4), rgba(4, 5, 6, 255), Blend::Replace);
        list
    }

    fn encoder_contract_plan(kind: RenderPassKind, op_count: u32) -> FramePlan {
        FramePlan {
            dirty: Region::new(0),
            tiles: Region::new(0),
            barriers: BarrierPlan {
                ops: vec![BarrierOp::WaitGpu, BarrierOp::FlushCpu],
                capacity: 2,
                overflow: false,
            },
            passes: vec![RenderPass {
                kind,
                outcome: PlanOutcome::SoftwareOp,
                first_op: 0,
                op_count,
                bounds: Rect::new(0, 0, 16, 16),
                cost: CostEstimate::default(),
                barrier_first: 0,
                barrier_count: 2,
                fallback: FallbackKind::OrderedDirectSoftware,
            }],
            fallback_surfaces: vec![FallbackSurface {
                id: 9,
                bounds: Rect::new(1, 1, 8, 8),
                format: Format::Rgba8888,
                stride: 8 * 4,
                estimated_bytes: 8 * 8 * 4,
                producer_pass_index: 0,
                composite_pass_index: 0,
                cache_hint: FallbackCacheHint::StaticCommand,
                cache_key: 123,
                cache_key_stable: true,
                dependent_resource_id: 0,
            }],
            synthetic_composites: vec![SyntheticComposite {
                source_surface_id: 9,
                target_bounds: Rect::new(1, 1, 8, 8),
                blend: Blend::SrcOver,
                insert_after_op: 0,
                eligible_backend: PlannedBackend::Native,
            }],
            caps: Caps::default(),
            backend_kind: PlannedBackend::Mixed,
            stats: FramePlanStats::default(),
            planned_surface_state: SurfaceState::empty(),
            cost: CostEstimate::default(),
            outcomes: PlanOutcomeCounts::default(),
        }
    }

    #[test]
    fn encoder_contract_orders_callbacks_and_consumes_pass() {
        let list = encoder_contract_list();
        let target = Surface::new(16, 16, Format::Rgba8888);
        let plan = encoder_contract_plan(RenderPassKind::Software, 2);
        let mut encoder = MockPlanEncoder {
            consume_pass: true,
            ..MockPlanEncoder::default()
        };

        encode_frame_plan(&mut encoder, &list, &target, &plan).unwrap();
        assert_eq!(
            encoder.events,
            vec![
                MockEncodeEvent::FrameBegin,
                MockEncodeEvent::Caps,
                MockEncodeEvent::Summary,
                MockEncodeEvent::Barrier,
                MockEncodeEvent::Barrier,
                MockEncodeEvent::PassBegin,
                MockEncodeEvent::PassEnd,
                MockEncodeEvent::Fallback,
                MockEncodeEvent::Composite,
                MockEncodeEvent::FrameEnd,
            ]
        );
    }

    #[test]
    fn encoder_contract_visits_ops_when_pass_continues() {
        let list = encoder_contract_list();
        let target = Surface::new(16, 16, Format::Rgba8888);
        let plan = encoder_contract_plan(RenderPassKind::Native, 2);
        let mut encoder = MockPlanEncoder::default();

        encode_frame_plan(&mut encoder, &list, &target, &plan).unwrap();
        assert!(encoder.events.contains(&MockEncodeEvent::Op(0)));
        assert!(encoder.events.contains(&MockEncodeEvent::Op(1)));
        assert_eq!(encoder.events.last(), Some(&MockEncodeEvent::FrameEnd));
    }

    #[test]
    fn encoder_contract_aborts_walk() {
        let list = encoder_contract_list();
        let target = Surface::new(16, 16, Format::Rgba8888);
        let plan = encoder_contract_plan(RenderPassKind::Native, 1);
        let mut encoder = MockPlanEncoder {
            abort_on_op: true,
            ..MockPlanEncoder::default()
        };

        assert!(encode_frame_plan(&mut encoder, &list, &target, &plan).is_err());
        assert_eq!(encoder.events.last(), Some(&MockEncodeEvent::PassBegin));
    }

    #[test]
    fn geometry_resource_registry_tracks_meshes() {
        let vertices = vec![
            Vertex::new(-0.5, -0.5, 0.2, rgba(255, 0, 0, 255)),
            Vertex::new(0.5, -0.5, 0.2, rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.5, 0.2, rgba(0, 0, 255, 255)),
        ];
        let mut vertex_buffer = VertexBuffer::new(vertices.clone());
        let mut index_buffer = IndexBuffer::u16(vec![0, 1, 2]);
        let mut mesh = Mesh::new(Primitive::Triangles, vertices, Some(index_buffer.clone()));
        let mut registry = ResourceRegistry::new(3);

        registry
            .register_vertex_buffer(&mut vertex_buffer, 0)
            .unwrap();
        assert!(vertex_buffer.has_resource_identity());
        assert_eq!(
            registry.find(vertex_buffer.resource_id).unwrap().kind,
            ResourceKind::VertexBuffer
        );

        registry
            .register_index_buffer(&mut index_buffer, 0)
            .unwrap();
        assert!(index_buffer.has_resource_identity());
        assert_eq!(
            registry.find(index_buffer.resource_id).unwrap().kind,
            ResourceKind::IndexBuffer
        );

        registry.register_mesh(&mut mesh, 0).unwrap();
        assert!(mesh.has_resource_identity());
        assert_eq!(
            registry.find(mesh.resource_id).unwrap().kind,
            ResourceKind::Mesh
        );

        registry.bump(mesh.resource_id).unwrap();
        let entry = registry.find(mesh.resource_id).unwrap();
        mesh.generation = entry.generation;
        assert_eq!(mesh.generation, 2);
    }

    #[test]
    fn texture_material_resource_registry_tracks_lifetime() {
        let mut registry = ResourceRegistry::new(2);
        let surface = Surface::new(2, 2, Format::Rgba8888);
        let mut texture = Texture::new(surface);
        registry.register_texture(&mut texture, 0).unwrap();
        assert!(texture.has_resource_identity());
        assert_eq!(
            registry.find(texture.resource_id).unwrap().kind,
            ResourceKind::Texture
        );

        let mut material = Material::new(
            MaterialMode::Textured,
            rgba(128, 255, 128, 255),
            Some(texture.clone()),
        );
        registry.register_material(&mut material, 0).unwrap();
        assert!(material.has_resource_identity());
        assert_eq!(
            registry.find(material.resource_id).unwrap().kind,
            ResourceKind::Material
        );

        registry.bump(texture.resource_id).unwrap();
        let slot = texture.resource_slot.unwrap();
        registry.attach_texture(&mut texture, slot).unwrap();
        assert_eq!(texture.generation, 2);

        assert!(registry.release(material.resource_id).is_ok());
        assert!(registry.find(material.resource_id).is_none());
    }

    #[test]
    fn render_target_texture_feedback_tracks_generation() {
        let mut registry = ResourceRegistry::new(1);
        let mut target = Surface::new(2, 2, Format::Rgba8888);
        registry.register_render_target(&mut target, 0).unwrap();
        assert!(target.has_resource_identity());
        assert_eq!(
            registry.find(target.resource_id).unwrap().kind,
            ResourceKind::RenderTarget
        );

        registry
            .commit_surface(&mut target, SurfaceState::CPU_WRITE)
            .unwrap();
        assert_eq!(target.generation, 2);
        assert_eq!(registry.find(target.resource_id).unwrap().generation, 2);

        let mut texture = Texture::from_render_target(&target).unwrap();
        assert!(texture.has_resource_identity());
        assert_eq!(texture.resource_id, target.resource_id);
        assert_eq!(texture.generation, target.generation);
        assert_eq!(texture.surface.as_ref().unwrap().pixels, target.pixels);

        target.pixels[0] = 77;
        registry
            .commit_surface(&mut target, SurfaceState::CPU_WRITE)
            .unwrap();
        texture.refresh_from_render_target(&target).unwrap();
        assert_eq!(texture.generation, target.generation);
        assert_eq!(texture.surface.as_ref().unwrap().pixels[0], 77);
    }

    #[test]
    fn material_draw_validation_and_planner_caps() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mesh = Mesh::new(
            Primitive::Triangles,
            vec![
                Vertex::new(-0.5, -0.5, 0.2, rgba(255, 0, 0, 255)),
                Vertex::new(0.5, -0.5, 0.2, rgba(0, 255, 0, 255)),
                Vertex::new(0.0, 0.5, 0.2, rgba(0, 0, 255, 255)),
            ],
            Some(IndexBuffer::u16(vec![0, 1, 2])),
        );
        let material = Material::new(MaterialMode::SolidColor, rgba(64, 80, 96, 255), None);
        let mut list = DisplayList::default();
        list.draw_mesh_material(mesh, material, IDENTITY_MVP, RenderState3d::default())
            .unwrap();

        let native_plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(native_plan.outcomes.software_op, 1);

        let fallback_plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(fallback_plan.outcomes.software_fallback, 1);
        assert_eq!(
            fallback_plan.passes[0].fallback,
            FallbackKind::OrderedDirectSoftware
        );

        let invalid = Material::new(MaterialMode::Textured, rgba(255, 255, 255, 255), None);
        let mut bad_list = DisplayList::default();
        assert!(bad_list
            .draw_vertices_material(
                Primitive::Triangles,
                vec![
                    Vertex::new(-0.5, -0.5, 0.2, rgba(255, 255, 255, 255)),
                    Vertex::new(0.5, -0.5, 0.2, rgba(255, 255, 255, 255)),
                    Vertex::new(0.0, 0.5, 0.2, rgba(255, 255, 255, 255)),
                ],
                Vec::new(),
                invalid,
                IDENTITY_MVP,
                RenderState3d::default(),
            )
            .is_err());
    }

    #[test]
    fn transform3d_draw_validation_and_planner_caps() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let vertices = vec![
            Vertex::new(-0.5, -0.5, 0.2, rgba(255, 0, 0, 255)),
            Vertex::new(0.5, -0.5, 0.2, rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.5, 0.2, rgba(0, 0, 255, 255)),
        ];

        let mut transform = Transform3d::identity();
        transform.model[12] = 0.25;
        assert_eq!(transform.compose_mvp()[12], 0.25);

        let mut list = DisplayList::default();
        list.draw_vertices_transform(
            Primitive::Triangles,
            vertices.clone(),
            Vec::new(),
            None,
            transform.clone(),
            RenderState3d::default(),
        )
        .unwrap();

        let native_plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(native_plan.outcomes.software_op, 1);

        let fallback_plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(fallback_plan.outcomes.software_fallback, 1);

        let mut lit = Material::new(MaterialMode::SolidColor, rgba(64, 80, 96, 255), None);
        lit.shading = MaterialShading::Lambert;
        let mut singular = Transform3d::identity();
        singular.model[0] = 0.0;
        assert!(list
            .draw_vertices_material_transform(
                Primitive::Triangles,
                vertices,
                Vec::new(),
                lit,
                singular,
                RenderState3d::default(),
            )
            .is_err());
    }

    #[test]
    fn frame_plan_draw_mesh_uses_3d_fallback_and_index_caps() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let mesh = Mesh::new(
            Primitive::Triangles,
            vec![
                Vertex::new(-0.5, -0.5, 0.2, rgba(255, 0, 0, 255)),
                Vertex::new(0.5, -0.5, 0.2, rgba(0, 255, 0, 255)),
                Vertex::new(0.0, 0.5, 0.2, rgba(0, 0, 255, 255)),
            ],
            Some(IndexBuffer::u32(vec![0, 1, 2])),
        );
        let mut list = DisplayList::default();
        list.draw_mesh(mesh, None, IDENTITY_MVP, RenderState3d::default())
            .unwrap();

        let native_plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(native_plan.outcomes.software_op, 1);

        let fallback_plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(fallback_plan.outcomes.software_fallback, 1);
        assert_eq!(
            fallback_plan.passes[0].fallback,
            FallbackKind::OrderedDirectSoftware
        );
    }

    #[test]
    fn draw_mesh_rejects_out_of_range_indices() {
        let mesh = Mesh::new(
            Primitive::Triangles,
            vec![
                Vertex::new(-0.5, -0.5, 0.2, rgba(255, 0, 0, 255)),
                Vertex::new(0.5, -0.5, 0.2, rgba(0, 255, 0, 255)),
                Vertex::new(0.0, 0.5, 0.2, rgba(0, 0, 255, 255)),
            ],
            Some(IndexBuffer::u16(vec![0, 1, 4])),
        );
        let mut list = DisplayList::default();
        assert!(mesh.validate().is_err());
        assert!(list
            .draw_mesh(mesh, None, IDENTITY_MVP, RenderState3d::default())
            .is_err());
    }

    #[test]
    fn vertex_array_validates_decodes_and_uses_caps() {
        let mut positions = Vec::new();
        for value in [-0.5f32, -0.5, 0.2, 0.5, -0.5, 0.2, 0.0, 0.5, 0.2] {
            positions.extend_from_slice(&value.to_le_bytes());
        }
        let colors = vec![
            255u8, 0, 0, 255,
            255, 0, 0, 255,
            255, 0, 0, 255,
        ];
        let array = VertexArray::new(
            Primitive::Triangles,
            vec![
                VertexStream::new(positions, 12),
                VertexStream::new(colors, 4),
            ],
            vec![
                VertexAttributeDesc {
                    attribute: VertexAttribute::Position,
                    format: VertexFormat::Float3,
                    stream_index: 0,
                    offset: 0,
                },
                VertexAttributeDesc {
                    attribute: VertexAttribute::Color0,
                    format: VertexFormat::U8x4Unorm,
                    stream_index: 1,
                    offset: 0,
                },
            ],
            3,
            Some(IndexBuffer::u16(vec![0, 1, 2])),
        );
        let decoded = array.decode_vertices().unwrap();
        assert_eq!(decoded[0].color, rgba(255, 0, 0, 255));

        let mut list = DisplayList::default();
        list.draw_vertex_array(array.clone(), None, IDENTITY_MVP, RenderState3d::default())
            .unwrap();
        let target = Surface::new(32, 32, Format::Rgba8888);
        let native_plan = list.plan_for_backend(
            &target,
            &TestBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(native_plan.outcomes.software_op, 1);

        let fallback_plan = list.plan_for_backend(
            &target,
            &LimitedBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(fallback_plan.outcomes.software_fallback, 1);

        let missing_position = VertexArray::new(
            Primitive::Triangles,
            array.streams,
            vec![VertexAttributeDesc {
                attribute: VertexAttribute::Color0,
                format: VertexFormat::U8x4Unorm,
                stream_index: 1,
                offset: 0,
            }],
            3,
            None,
        );
        assert!(missing_position.validate().is_err());
    }
}
