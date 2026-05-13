//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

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
            return Err(FgfxError::invalid("invalid stroke style"));
        }

        if self.dash_count > 0 && (self.dash_count & 1) != 0 {
            return Err(FgfxError::invalid("invalid dash pattern"));
        }

        for length in self.dash.iter().take(self.dash_count) {
            if *length <= 0 {
                return Err(FgfxError::invalid("invalid dash length"));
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
        // Fixed four-corner array: min/max unwraps cannot see an empty iterator.
        //
        // 固定四角数组：min/max 的 unwrap 不会遇到空 iterator。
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

/// Analysis-only command-chain kind.
///
/// Command chains mirror the C ABI contract: they describe ordered spans that
/// one backend role could encode, but they never reorder work or imply submit.
///
/// 纯分析的 command-chain 类型。
///
/// Command chain 与 C ABI 契约保持一致：它描述同一后端角色可编码的有序片段，
/// 但不会重排工作，也不代表 submit。
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandChainKind {
    NativeHardware,
    SoftwareFallback,
    SoftwareOp,
    Unsupported,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandChainBreakReason {
    None,
    OutcomeChange,
    FallbackKindChange,
    BarrierRequired,
    StateNotEncodable,
    SoftwareFallback,
    OrderedSoftware,
    Unsupported,
    SourcePlanOverflow,
    ChainCapacityOverflow,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandChain {
    pub graph_pass_index: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub kind: CommandChainKind,
    pub break_reason: CommandChainBreakReason,
    pub fallback: FallbackKind,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub estimated_submit_count: u32,
    pub estimated_context_restart_count: u32,
    pub cost: CostEstimate,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandChainPlan {
    pub chains: Vec<CommandChain>,
    pub capacity: usize,
    pub native_hardware_count: u32,
    pub software_fallback_count: u32,
    pub software_op_count: u32,
    pub unsupported_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub estimated_submit_count: u32,
    pub estimated_context_restart_count: u32,
    pub chain_overflow: bool,
    pub source_pass_overflow: bool,
}

impl CommandChainPlan {
    pub fn new(capacity: usize) -> Self {
        let chains = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            chains,
            capacity,
            native_hardware_count: 0,
            software_fallback_count: 0,
            software_op_count: 0,
            unsupported_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            estimated_submit_count: 0,
            estimated_context_restart_count: 0,
            chain_overflow: false,
            source_pass_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.chains.clear();
        self.native_hardware_count = 0;
        self.software_fallback_count = 0;
        self.software_op_count = 0;
        self.unsupported_count = 0;
        self.fallback_surface_count = 0;
        self.synthetic_composite_count = 0;
        self.estimated_submit_count = 0;
        self.estimated_context_restart_count = 0;
        self.chain_overflow = false;
        self.source_pass_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandIslandBreakReason {
    None,
    OrderedSoftware,
    ReadbackRequired,
    BarrierRequired,
    Unsupported,
    MissingBridge,
    FallbackOverflow,
    ChainOverflow,
    SourcePlanOverflow,
    IslandCapacityOverflow,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandIsland {
    pub graph_pass_index: u32,
    pub first_chain: u32,
    pub chain_count: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub native_chain_count: u32,
    pub bridged_fallback_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub barrier_count: u32,
    pub estimated_submit_count: u32,
    pub estimated_context_restart_count: u32,
    pub cost: CostEstimate,
    pub break_reason: CommandIslandBreakReason,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandIslandPlan {
    pub islands: Vec<CommandIsland>,
    pub capacity: usize,
    pub native_island_count: u32,
    pub bridged_island_count: u32,
    pub bridged_fallback_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub barrier_count: u32,
    pub estimated_submit_count: u32,
    pub estimated_context_restart_count: u32,
    pub island_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
    pub fallback_surface_overflow: bool,
    pub synthetic_composite_overflow: bool,
}

impl CommandIslandPlan {
    pub fn new(capacity: usize) -> Self {
        let islands = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            islands,
            capacity,
            native_island_count: 0,
            bridged_island_count: 0,
            bridged_fallback_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            barrier_count: 0,
            estimated_submit_count: 0,
            estimated_context_restart_count: 0,
            island_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
            fallback_surface_overflow: false,
            synthetic_composite_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.islands.clear();
        self.native_island_count = 0;
        self.bridged_island_count = 0;
        self.bridged_fallback_count = 0;
        self.fallback_surface_count = 0;
        self.synthetic_composite_count = 0;
        self.barrier_count = 0;
        self.estimated_submit_count = 0;
        self.estimated_context_restart_count = 0;
        self.island_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
        self.fallback_surface_overflow = false;
        self.synthetic_composite_overflow = false;
    }
}

/// Detailed break vocabulary used to explain why a chain stopped growing.
///
/// These labels are diagnostics, not planning behavior; the coarse pass outcome
/// remains the source of truth for rendering.
///
/// 用于解释 chain 为什么停止增长的细化断链词汇。
///
/// 这些标签只用于诊断，不改变 planner 行为；粗粒度 pass outcome 仍是渲染的
/// 来源事实。
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandChainBreakDetail {
    None,
    UnsupportedOp,
    StateNotEncodable,
    ResourceGenerationMismatch,
    RequiresCpuReadback,
    BarrierRequired,
    TargetSwitch,
    CommandCapacity,
    FallbackWorkspaceShortage,
    SemanticOrderDependency,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct CommandChainCostPressure {
    pub submit: u32,
    pub context_restart: u32,
    pub target_switch: u32,
    pub resource_bind: u32,
    pub state_change: u32,
    pub barrier_cache_ownership: u32,
    pub fallback_allocation: u32,
    pub fallback_composite: u32,
    pub command_capacity: u32,
}

/// Backend-neutral cost policy used only for diagnostics and scorecards.
///
/// Hardware-specific weights stay outside FGFX until a concrete chip/IP target
/// is selected; this policy only applies conservative integer ceilings.
///
/// 仅用于诊断和 scorecard 的后端中性 cost policy。
///
/// 未选择具体芯片/IP 目标前，硬件特定权重不进入 FGFX；这里仅使用保守整数上限。
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CostPolicy {
    pub max_submit: u32,
    pub max_context_restart: u32,
    pub max_target_switch: u32,
    pub max_resource_bind: u32,
    pub max_state_change: u32,
    pub max_barrier_cache_ownership: u32,
    pub max_fallback_allocation: u32,
    pub max_fallback_composite: u32,
    pub max_command_capacity: u32,
    pub hardware_candidate: bool,
    pub allow_missing_upload_handle: bool,
    pub allow_required_barrier: bool,
    pub allow_readback_risk: bool,
    pub allow_fallback_bridge_dependency: bool,
}

impl CostPolicy {
    pub fn conservative_default() -> Self {
        Self {
            max_submit: 1,
            max_context_restart: 1,
            max_target_switch: 0,
            max_resource_bind: 0,
            max_state_change: u32::MAX,
            max_barrier_cache_ownership: 0,
            max_fallback_allocation: 0,
            max_fallback_composite: 0,
            max_command_capacity: 0,
            hardware_candidate: true,
            allow_missing_upload_handle: false,
            allow_required_barrier: false,
            allow_readback_risk: false,
            allow_fallback_bridge_dependency: false,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CostPolicyReason {
    None,
    RoleExcluded,
    NotNative,
    NotSubmitCandidate,
    MissingUploadHandle,
    BarrierRequired,
    ReadbackRisk,
    FallbackBridgeRequired,
    CostSubmit,
    CostContextRestart,
    CostTargetSwitch,
    CostResourceBind,
    CostStateChange,
    CostBarrierCacheOwnership,
    CostFallbackAllocation,
    CostFallbackComposite,
    CostCommandCapacity,
    ReadinessOverflow,
    ResourceRequirementOverflow,
    ChainOverflow,
    SourcePlanOverflow,
}

impl CostPolicyReason {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CostPolicyDecision {
    pub chain_index: u32,
    pub graph_pass_index: u32,
    pub original_submit_candidate: bool,
    pub accepted: bool,
    pub primary_reason: CostPolicyReason,
    pub reason_mask: u32,
    pub needs_upload_handle: bool,
    pub needs_barrier: bool,
    pub has_readback_risk: bool,
    pub fallback_bridgeable: bool,
    pub resource_requirement_count: u32,
    pub cost_pressure: CommandChainCostPressure,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CostPolicyReport {
    pub decisions: Vec<CostPolicyDecision>,
    pub capacity: usize,
    pub accepted_count: u32,
    pub blocked_count: u32,
    pub role_excluded_count: u32,
    pub not_native_count: u32,
    pub not_submit_candidate_count: u32,
    pub missing_upload_handle_count: u32,
    pub barrier_required_count: u32,
    pub readback_risk_count: u32,
    pub fallback_bridge_required_count: u32,
    pub cost_submit_count: u32,
    pub cost_context_restart_count: u32,
    pub cost_target_switch_count: u32,
    pub cost_resource_bind_count: u32,
    pub cost_state_change_count: u32,
    pub cost_barrier_cache_ownership_count: u32,
    pub cost_fallback_allocation_count: u32,
    pub cost_fallback_composite_count: u32,
    pub cost_command_capacity_count: u32,
    pub readiness_overflow_count: u32,
    pub resource_requirement_overflow_count: u32,
    pub chain_overflow_count: u32,
    pub source_plan_overflow_count: u32,
    pub decision_overflow: bool,
    pub readiness_overflow: bool,
    pub requirement_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
}

impl CostPolicyReport {
    pub fn new(capacity: usize) -> Self {
        let decisions = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            decisions,
            capacity,
            accepted_count: 0,
            blocked_count: 0,
            role_excluded_count: 0,
            not_native_count: 0,
            not_submit_candidate_count: 0,
            missing_upload_handle_count: 0,
            barrier_required_count: 0,
            readback_risk_count: 0,
            fallback_bridge_required_count: 0,
            cost_submit_count: 0,
            cost_context_restart_count: 0,
            cost_target_switch_count: 0,
            cost_resource_bind_count: 0,
            cost_state_change_count: 0,
            cost_barrier_cache_ownership_count: 0,
            cost_fallback_allocation_count: 0,
            cost_fallback_composite_count: 0,
            cost_command_capacity_count: 0,
            readiness_overflow_count: 0,
            resource_requirement_overflow_count: 0,
            chain_overflow_count: 0,
            source_plan_overflow_count: 0,
            decision_overflow: false,
            readiness_overflow: false,
            requirement_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.decisions.clear();
        self.accepted_count = 0;
        self.blocked_count = 0;
        self.role_excluded_count = 0;
        self.not_native_count = 0;
        self.not_submit_candidate_count = 0;
        self.missing_upload_handle_count = 0;
        self.barrier_required_count = 0;
        self.readback_risk_count = 0;
        self.fallback_bridge_required_count = 0;
        self.cost_submit_count = 0;
        self.cost_context_restart_count = 0;
        self.cost_target_switch_count = 0;
        self.cost_resource_bind_count = 0;
        self.cost_state_change_count = 0;
        self.cost_barrier_cache_ownership_count = 0;
        self.cost_fallback_allocation_count = 0;
        self.cost_fallback_composite_count = 0;
        self.cost_command_capacity_count = 0;
        self.readiness_overflow_count = 0;
        self.resource_requirement_overflow_count = 0;
        self.chain_overflow_count = 0;
        self.source_plan_overflow_count = 0;
        self.decision_overflow = false;
        self.readiness_overflow = false;
        self.requirement_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DryRunEncodeStatus {
    Skipped,
    Encoded,
    Blocked,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DryRunEncodeBlocker {
    None,
    RoleExcluded,
    NotNative,
    CostPolicyBlocked,
    MissingUploadHandle,
    BarrierRequired,
    ReadbackRisk,
    FallbackBridgeRequired,
    CapabilityBlocker,
    ResourceRequirementBlocker,
    CommandListUnavailable,
    CommandCapacity,
    StateNotEncodable,
    UnsupportedOp,
    ValidationFailed,
    SourceOverflow,
    ReportOverflow,
}

impl DryRunEncodeBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DryRunEncodeItem {
    pub chain_index: u32,
    pub graph_pass_index: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub status: DryRunEncodeStatus,
    pub primary_blocker: DryRunEncodeBlocker,
    pub blocker_mask: u32,
    pub cost_policy_accepted: bool,
    pub cost_policy_reason_mask: u32,
    pub capability_blocker_mask: u32,
    pub resource_requirement_count: u32,
    pub estimated_command_count: u32,
    pub estimated_command_bytes: u32,
    pub cost_pressure: CommandChainCostPressure,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DryRunEncodeReport {
    pub items: Vec<DryRunEncodeItem>,
    pub capacity: usize,
    pub encoded_count: u32,
    pub blocked_count: u32,
    pub skipped_count: u32,
    pub role_excluded_count: u32,
    pub not_native_count: u32,
    pub cost_policy_blocked_count: u32,
    pub missing_upload_handle_count: u32,
    pub barrier_required_count: u32,
    pub readback_risk_count: u32,
    pub fallback_bridge_required_count: u32,
    pub capability_blocker_count: u32,
    pub resource_requirement_blocker_count: u32,
    pub command_list_unavailable_count: u32,
    pub command_capacity_count: u32,
    pub state_not_encodable_count: u32,
    pub unsupported_op_count: u32,
    pub validation_failed_count: u32,
    pub source_overflow_count: u32,
    pub report_overflow_count: u32,
    pub estimated_command_count: u32,
    pub estimated_command_bytes: u32,
    pub item_overflow: bool,
    pub readiness_overflow: bool,
    pub requirement_overflow: bool,
    pub capability_rule_overflow: bool,
    pub cost_policy_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
}

impl DryRunEncodeReport {
    pub fn new(capacity: usize) -> Self {
        let items = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            items,
            capacity,
            encoded_count: 0,
            blocked_count: 0,
            skipped_count: 0,
            role_excluded_count: 0,
            not_native_count: 0,
            cost_policy_blocked_count: 0,
            missing_upload_handle_count: 0,
            barrier_required_count: 0,
            readback_risk_count: 0,
            fallback_bridge_required_count: 0,
            capability_blocker_count: 0,
            resource_requirement_blocker_count: 0,
            command_list_unavailable_count: 0,
            command_capacity_count: 0,
            state_not_encodable_count: 0,
            unsupported_op_count: 0,
            validation_failed_count: 0,
            source_overflow_count: 0,
            report_overflow_count: 0,
            estimated_command_count: 0,
            estimated_command_bytes: 0,
            item_overflow: false,
            readiness_overflow: false,
            requirement_overflow: false,
            capability_rule_overflow: false,
            cost_policy_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.items.clear();
        self.encoded_count = 0;
        self.blocked_count = 0;
        self.skipped_count = 0;
        self.role_excluded_count = 0;
        self.not_native_count = 0;
        self.cost_policy_blocked_count = 0;
        self.missing_upload_handle_count = 0;
        self.barrier_required_count = 0;
        self.readback_risk_count = 0;
        self.fallback_bridge_required_count = 0;
        self.capability_blocker_count = 0;
        self.resource_requirement_blocker_count = 0;
        self.command_list_unavailable_count = 0;
        self.command_capacity_count = 0;
        self.state_not_encodable_count = 0;
        self.unsupported_op_count = 0;
        self.validation_failed_count = 0;
        self.source_overflow_count = 0;
        self.report_overflow_count = 0;
        self.estimated_command_count = 0;
        self.estimated_command_bytes = 0;
        self.item_overflow = false;
        self.readiness_overflow = false;
        self.requirement_overflow = false;
        self.capability_rule_overflow = false;
        self.cost_policy_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandChainReadiness {
    pub chain_index: u32,
    pub graph_pass_index: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub kind: CommandChainKind,
    pub break_reason: CommandChainBreakReason,
    pub break_detail: CommandChainBreakDetail,
    pub needs_gpu_read_resource: bool,
    pub needs_gpu_write_target: bool,
    pub needs_upload_handle: bool,
    pub needs_barrier: bool,
    pub has_readback_risk: bool,
    pub fallback_bridgeable: bool,
    pub submit_candidate: bool,
    pub cost_pressure: CommandChainCostPressure,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandChainReadinessPlan {
    pub items: Vec<CommandChainReadiness>,
    pub capacity: usize,
    pub submit_candidate_count: u32,
    pub fallback_bridgeable_count: u32,
    pub needs_gpu_read_resource_count: u32,
    pub needs_gpu_write_target_count: u32,
    pub needs_upload_handle_count: u32,
    pub needs_barrier_count: u32,
    pub readback_risk_count: u32,
    pub unsupported_break_count: u32,
    pub command_capacity_pressure_count: u32,
    pub readiness_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
}

impl CommandChainReadinessPlan {
    pub fn new(capacity: usize) -> Self {
        let items = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            items,
            capacity,
            submit_candidate_count: 0,
            fallback_bridgeable_count: 0,
            needs_gpu_read_resource_count: 0,
            needs_gpu_write_target_count: 0,
            needs_upload_handle_count: 0,
            needs_barrier_count: 0,
            readback_risk_count: 0,
            unsupported_break_count: 0,
            command_capacity_pressure_count: 0,
            readiness_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.items.clear();
        self.submit_candidate_count = 0;
        self.fallback_bridgeable_count = 0;
        self.needs_gpu_read_resource_count = 0;
        self.needs_gpu_write_target_count = 0;
        self.needs_upload_handle_count = 0;
        self.needs_barrier_count = 0;
        self.readback_risk_count = 0;
        self.unsupported_break_count = 0;
        self.command_capacity_pressure_count = 0;
        self.readiness_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ResourceRequirementKind {
    GpuReadResource,
    GpuWriteTarget,
    UploadHandle,
    Barrier,
    FallbackSurface,
    SyntheticComposite,
    ReadbackRisk,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceRequirement {
    pub chain_index: u32,
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub kind: ResourceRequirementKind,
    pub resource_id: u64,
    pub generation: u64,
    pub anonymous: bool,
    pub desired_access: SurfaceState,
    pub completed_access: SurfaceState,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ResourceRequirementManifest {
    pub items: Vec<ResourceRequirement>,
    pub capacity: usize,
    pub gpu_read_resource_count: u32,
    pub gpu_write_target_count: u32,
    pub upload_handle_count: u32,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub readback_risk_count: u32,
    pub anonymous_count: u32,
    pub requirement_overflow: bool,
    pub readiness_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
    pub fallback_surface_overflow: bool,
    pub synthetic_composite_overflow: bool,
}

impl ResourceRequirementManifest {
    pub fn new(capacity: usize) -> Self {
        let items = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            items,
            capacity,
            gpu_read_resource_count: 0,
            gpu_write_target_count: 0,
            upload_handle_count: 0,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            readback_risk_count: 0,
            anonymous_count: 0,
            requirement_overflow: false,
            readiness_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
            fallback_surface_overflow: false,
            synthetic_composite_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.items.clear();
        self.gpu_read_resource_count = 0;
        self.gpu_write_target_count = 0;
        self.upload_handle_count = 0;
        self.barrier_count = 0;
        self.fallback_surface_count = 0;
        self.synthetic_composite_count = 0;
        self.readback_risk_count = 0;
        self.anonymous_count = 0;
        self.requirement_overflow = false;
        self.readiness_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
        self.fallback_surface_overflow = false;
        self.synthetic_composite_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandIslandContractBlocker {
    None,
    MissingUploadHandle,
    BarrierRequired,
    ReadbackRisk,
    MissingFallbackBridge,
    FallbackBridgeOverflow,
    RequirementOverflow,
    IslandOverflow,
    ChainOverflow,
    SourcePlanOverflow,
    ContractCapacityOverflow,
    RequirementCapacityOverflow,
}

impl CommandIslandContractBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandIslandResourceRequirement {
    pub source_requirement_index: u32,
    pub island_index: u32,
    pub chain_index: u32,
    pub graph_pass_index: u32,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub kind: ResourceRequirementKind,
    pub resource_id: u64,
    pub generation: u64,
    pub anonymous: bool,
    pub desired_access: SurfaceState,
    pub completed_access: SurfaceState,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandIslandResourceContract {
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_chain: u32,
    pub chain_count: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub first_requirement: u32,
    pub requirement_count: u32,
    pub gpu_read_resource_count: u32,
    pub gpu_write_target_count: u32,
    pub upload_handle_count: u32,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub readback_risk_count: u32,
    pub anonymous_count: u32,
    pub blocker_mask: u32,
    pub bridge_satisfied: bool,
    pub submit_precondition_satisfied: bool,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandIslandResourceContractPlan {
    pub contracts: Vec<CommandIslandResourceContract>,
    pub capacity: usize,
    pub requirements: Vec<CommandIslandResourceRequirement>,
    pub requirement_capacity: usize,
    pub gpu_read_resource_count: u32,
    pub gpu_write_target_count: u32,
    pub upload_handle_count: u32,
    pub barrier_count: u32,
    pub fallback_surface_count: u32,
    pub synthetic_composite_count: u32,
    pub readback_risk_count: u32,
    pub anonymous_count: u32,
    pub bridge_satisfied_count: u32,
    pub submit_precondition_satisfied_count: u32,
    pub unassigned_requirement_count: u32,
    pub contract_overflow: bool,
    pub requirement_overflow: bool,
    pub source_requirement_overflow: bool,
    pub island_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
    pub fallback_bridge_overflow: bool,
}

impl CommandIslandResourceContractPlan {
    pub fn new(contract_capacity: usize, requirement_capacity: usize) -> Self {
        let contracts = if contract_capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(contract_capacity)
        };
        let requirements = if requirement_capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(requirement_capacity)
        };
        Self {
            contracts,
            capacity: contract_capacity,
            requirements,
            requirement_capacity,
            gpu_read_resource_count: 0,
            gpu_write_target_count: 0,
            upload_handle_count: 0,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            readback_risk_count: 0,
            anonymous_count: 0,
            bridge_satisfied_count: 0,
            submit_precondition_satisfied_count: 0,
            unassigned_requirement_count: 0,
            contract_overflow: false,
            requirement_overflow: false,
            source_requirement_overflow: false,
            island_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
            fallback_bridge_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.contracts.clear();
        self.requirements.clear();
        self.gpu_read_resource_count = 0;
        self.gpu_write_target_count = 0;
        self.upload_handle_count = 0;
        self.barrier_count = 0;
        self.fallback_surface_count = 0;
        self.synthetic_composite_count = 0;
        self.readback_risk_count = 0;
        self.anonymous_count = 0;
        self.bridge_satisfied_count = 0;
        self.submit_precondition_satisfied_count = 0;
        self.unassigned_requirement_count = 0;
        self.contract_overflow = false;
        self.requirement_overflow = false;
        self.source_requirement_overflow = false;
        self.island_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
        self.fallback_bridge_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AbstractCommandPacketKind {
    BindTarget,
    BindResource,
    Barrier,
    Command,
    FallbackSurface,
    FallbackComposite,
    ReadbackBlocker,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AbstractCommandListStatus {
    Ready,
    Blocked,
    Skipped,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AbstractCommandListBlocker {
    None,
    RoleExcluded,
    DryRunNotEncoded,
    MissingUploadHandle,
    BarrierRequired,
    ReadbackRisk,
    FallbackBridgeRequired,
    CapabilityBlocker,
    ResourceContractBlocker,
    CommandListUnavailable,
    CommandCapacity,
    SourceOverflow,
    ListCapacityOverflow,
    PacketCapacityOverflow,
}

impl AbstractCommandListBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AbstractCommandPacket {
    pub list_index: u32,
    pub island_index: u32,
    pub chain_index: u32,
    pub graph_pass_index: u32,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub source_requirement_index: u32,
    pub kind: AbstractCommandPacketKind,
    pub resource_id: u64,
    pub generation: u64,
    pub anonymous: bool,
    pub desired_access: SurfaceState,
    pub completed_access: SurfaceState,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AbstractCommandList {
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_chain: u32,
    pub chain_count: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub first_packet: u32,
    pub packet_count: u32,
    pub status: AbstractCommandListStatus,
    pub primary_blocker: AbstractCommandListBlocker,
    pub blocker_mask: u32,
    pub ready_for_future_submit: bool,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AbstractCommandListManifest {
    pub lists: Vec<AbstractCommandList>,
    pub list_capacity: usize,
    pub packets: Vec<AbstractCommandPacket>,
    pub packet_capacity: usize,
    pub ready_count: u32,
    pub blocked_count: u32,
    pub skipped_count: u32,
    pub ready_for_future_submit_count: u32,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
    pub role_excluded_count: u32,
    pub dry_run_not_encoded_count: u32,
    pub missing_upload_handle_count: u32,
    pub barrier_required_count: u32,
    pub readback_risk_count: u32,
    pub fallback_bridge_required_count: u32,
    pub capability_blocker_count: u32,
    pub resource_contract_blocker_count: u32,
    pub command_list_unavailable_count: u32,
    pub command_capacity_count: u32,
    pub source_overflow_count: u32,
    pub list_capacity_overflow_count: u32,
    pub packet_capacity_overflow_count: u32,
    pub list_overflow: bool,
    pub packet_overflow: bool,
    pub contract_overflow: bool,
    pub dry_run_overflow: bool,
    pub chain_overflow: bool,
    pub source_plan_overflow: bool,
}

impl AbstractCommandListManifest {
    pub fn new(list_capacity: usize, packet_capacity: usize) -> Self {
        let lists = if list_capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(list_capacity)
        };
        let packets = if packet_capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(packet_capacity)
        };
        Self {
            lists,
            list_capacity,
            packets,
            packet_capacity,
            ready_count: 0,
            blocked_count: 0,
            skipped_count: 0,
            ready_for_future_submit_count: 0,
            bind_target_count: 0,
            bind_resource_count: 0,
            barrier_count: 0,
            command_count: 0,
            fallback_surface_count: 0,
            fallback_composite_count: 0,
            readback_blocker_count: 0,
            estimated_packet_count: 0,
            estimated_packet_bytes: 0,
            role_excluded_count: 0,
            dry_run_not_encoded_count: 0,
            missing_upload_handle_count: 0,
            barrier_required_count: 0,
            readback_risk_count: 0,
            fallback_bridge_required_count: 0,
            capability_blocker_count: 0,
            resource_contract_blocker_count: 0,
            command_list_unavailable_count: 0,
            command_capacity_count: 0,
            source_overflow_count: 0,
            list_capacity_overflow_count: 0,
            packet_capacity_overflow_count: 0,
            list_overflow: false,
            packet_overflow: false,
            contract_overflow: false,
            dry_run_overflow: false,
            chain_overflow: false,
            source_plan_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.lists.clear();
        self.packets.clear();
        self.ready_count = 0;
        self.blocked_count = 0;
        self.skipped_count = 0;
        self.ready_for_future_submit_count = 0;
        self.bind_target_count = 0;
        self.bind_resource_count = 0;
        self.barrier_count = 0;
        self.command_count = 0;
        self.fallback_surface_count = 0;
        self.fallback_composite_count = 0;
        self.readback_blocker_count = 0;
        self.estimated_packet_count = 0;
        self.estimated_packet_bytes = 0;
        self.role_excluded_count = 0;
        self.dry_run_not_encoded_count = 0;
        self.missing_upload_handle_count = 0;
        self.barrier_required_count = 0;
        self.readback_risk_count = 0;
        self.fallback_bridge_required_count = 0;
        self.capability_blocker_count = 0;
        self.resource_contract_blocker_count = 0;
        self.command_list_unavailable_count = 0;
        self.command_capacity_count = 0;
        self.source_overflow_count = 0;
        self.list_capacity_overflow_count = 0;
        self.packet_capacity_overflow_count = 0;
        self.list_overflow = false;
        self.packet_overflow = false;
        self.contract_overflow = false;
        self.dry_run_overflow = false;
        self.chain_overflow = false;
        self.source_plan_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum FallbackPlacementKind {
    #[default]
    None,
    OrderedDirect,
    IndependentPrerender,
    BridgedPrerender,
    CacheReuseCandidate,
    Blocked,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FallbackPlacementBlocker {
    None,
    RoleExcluded,
    NotSoftwareFallback,
    OrderedDependency,
    ReadbackRequired,
    MissingFallbackSurface,
    MissingSyntheticComposite,
    BridgeTargetMismatch,
    WorkspaceCapacity,
    BarrierRequired,
    ResourceContractBlocker,
    AbstractListNotReady,
    SourcePlanOverflow,
    PlacementCapacityOverflow,
}

impl FallbackPlacementBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackPlacement {
    pub chain_index: u32,
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub fallback: FallbackKind,
    pub fallback_surface_index: u32,
    pub synthetic_composite_index: u32,
    pub cache_hint: FallbackCacheHint,
    pub cache_key_stable: bool,
    pub bridgeable: bool,
    pub pre_renderable: bool,
    pub cacheable: bool,
    pub preserves_island: bool,
    pub estimated_temporary_bytes: u32,
    pub synthetic_composite_count: u32,
    pub kind: FallbackPlacementKind,
    pub primary_blocker: FallbackPlacementBlocker,
    pub blocker_mask: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackPlacementPlan {
    pub placements: Vec<FallbackPlacement>,
    pub capacity: usize,
    pub non_fallback_chain_count: u32,
    pub ordered_direct_count: u32,
    pub independent_prerender_count: u32,
    pub bridged_prerender_count: u32,
    pub cache_reuse_candidate_count: u32,
    pub blocked_count: u32,
    pub bridgeable_count: u32,
    pub pre_renderable_count: u32,
    pub cacheable_count: u32,
    pub preserves_island_count: u32,
    pub estimated_temporary_bytes: u32,
    pub synthetic_composite_count: u32,
    pub role_excluded_count: u32,
    pub not_software_fallback_count: u32,
    pub ordered_dependency_count: u32,
    pub readback_required_count: u32,
    pub missing_fallback_surface_count: u32,
    pub missing_synthetic_composite_count: u32,
    pub bridge_target_mismatch_count: u32,
    pub workspace_capacity_count: u32,
    pub barrier_required_count: u32,
    pub resource_contract_blocker_count: u32,
    pub abstract_list_not_ready_count: u32,
    pub source_plan_overflow_count: u32,
    pub placement_capacity_overflow_count: u32,
    pub placement_overflow: bool,
    pub source_plan_overflow: bool,
    pub chain_overflow: bool,
    pub island_overflow: bool,
    pub requirement_overflow: bool,
    pub contract_overflow: bool,
    pub abstract_list_overflow: bool,
}

impl FallbackPlacementPlan {
    pub fn new(capacity: usize) -> Self {
        let placements = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            placements,
            capacity,
            non_fallback_chain_count: 0,
            ordered_direct_count: 0,
            independent_prerender_count: 0,
            bridged_prerender_count: 0,
            cache_reuse_candidate_count: 0,
            blocked_count: 0,
            bridgeable_count: 0,
            pre_renderable_count: 0,
            cacheable_count: 0,
            preserves_island_count: 0,
            estimated_temporary_bytes: 0,
            synthetic_composite_count: 0,
            role_excluded_count: 0,
            not_software_fallback_count: 0,
            ordered_dependency_count: 0,
            readback_required_count: 0,
            missing_fallback_surface_count: 0,
            missing_synthetic_composite_count: 0,
            bridge_target_mismatch_count: 0,
            workspace_capacity_count: 0,
            barrier_required_count: 0,
            resource_contract_blocker_count: 0,
            abstract_list_not_ready_count: 0,
            source_plan_overflow_count: 0,
            placement_capacity_overflow_count: 0,
            placement_overflow: false,
            source_plan_overflow: false,
            chain_overflow: false,
            island_overflow: false,
            requirement_overflow: false,
            contract_overflow: false,
            abstract_list_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        let capacity = self.capacity;
        *self = Self::new(capacity);
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FallbackWorkspaceBudgetPolicy {
    pub max_temporary_bytes: u32,
    pub max_synthetic_composites: u32,
}

impl FallbackWorkspaceBudgetPolicy {
    pub const fn conservative_default() -> Self {
        Self {
            max_temporary_bytes: u32::MAX,
            max_synthetic_composites: u32::MAX,
        }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum FallbackWorkspaceBudgetStatus {
    #[default]
    Skipped,
    Fit,
    Blocked,
    OverBudget,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FallbackWorkspaceBudgetBlocker {
    None,
    OrderedDirect,
    NotWorkspaceCandidate,
    PlacementBlocked,
    TemporaryBytes,
    SyntheticComposites,
    SourcePlacementOverflow,
    SourcePlanOverflow,
    ChainOverflow,
    IslandOverflow,
    RequirementOverflow,
    ContractOverflow,
    AbstractListOverflow,
    ReportCapacityOverflow,
}

impl FallbackWorkspaceBudgetBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackWorkspaceBudgetItem {
    pub source_placement_index: u32,
    pub chain_index: u32,
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub fallback: FallbackKind,
    pub placement_kind: FallbackPlacementKind,
    pub placement_primary_blocker: FallbackPlacementBlocker,
    pub placement_blocker_mask: u32,
    pub fallback_surface_index: u32,
    pub synthetic_composite_index: u32,
    pub cache_hint: FallbackCacheHint,
    pub cache_key_stable: bool,
    pub bridgeable: bool,
    pub pre_renderable: bool,
    pub cacheable: bool,
    pub preserves_island: bool,
    pub estimated_temporary_bytes: u32,
    pub synthetic_composite_count: u32,
    pub status: FallbackWorkspaceBudgetStatus,
    pub primary_blocker: FallbackWorkspaceBudgetBlocker,
    pub blocker_mask: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FallbackWorkspaceBudgetReport {
    pub items: Vec<FallbackWorkspaceBudgetItem>,
    pub capacity: usize,
    pub fit_count: u32,
    pub blocked_count: u32,
    pub skipped_count: u32,
    pub over_budget_count: u32,
    pub bridgeable_count: u32,
    pub pre_renderable_count: u32,
    pub cacheable_count: u32,
    pub preserves_island_count: u32,
    pub estimated_temporary_bytes: u32,
    pub synthetic_composite_count: u32,
    pub ordered_direct_count: u32,
    pub not_workspace_candidate_count: u32,
    pub placement_blocked_count: u32,
    pub temporary_bytes_over_budget_count: u32,
    pub synthetic_composite_over_budget_count: u32,
    pub source_placement_overflow_count: u32,
    pub source_plan_overflow_count: u32,
    pub chain_overflow_count: u32,
    pub island_overflow_count: u32,
    pub requirement_overflow_count: u32,
    pub contract_overflow_count: u32,
    pub abstract_list_overflow_count: u32,
    pub report_capacity_overflow_count: u32,
    pub report_overflow: bool,
    pub source_placement_overflow: bool,
    pub source_plan_overflow: bool,
    pub chain_overflow: bool,
    pub island_overflow: bool,
    pub requirement_overflow: bool,
    pub contract_overflow: bool,
    pub abstract_list_overflow: bool,
}

impl FallbackWorkspaceBudgetReport {
    pub fn new(capacity: usize) -> Self {
        let items = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            items,
            capacity,
            fit_count: 0,
            blocked_count: 0,
            skipped_count: 0,
            over_budget_count: 0,
            bridgeable_count: 0,
            pre_renderable_count: 0,
            cacheable_count: 0,
            preserves_island_count: 0,
            estimated_temporary_bytes: 0,
            synthetic_composite_count: 0,
            ordered_direct_count: 0,
            not_workspace_candidate_count: 0,
            placement_blocked_count: 0,
            temporary_bytes_over_budget_count: 0,
            synthetic_composite_over_budget_count: 0,
            source_placement_overflow_count: 0,
            source_plan_overflow_count: 0,
            chain_overflow_count: 0,
            island_overflow_count: 0,
            requirement_overflow_count: 0,
            contract_overflow_count: 0,
            abstract_list_overflow_count: 0,
            report_capacity_overflow_count: 0,
            report_overflow: false,
            source_placement_overflow: false,
            source_plan_overflow: false,
            chain_overflow: false,
            island_overflow: false,
            requirement_overflow: false,
            contract_overflow: false,
            abstract_list_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        let capacity = self.capacity;
        *self = Self::new(capacity);
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CommandListCapacityPolicy {
    pub max_packets: u32,
    pub max_command_packets: u32,
    pub max_barrier_packets: u32,
    pub max_bind_packets: u32,
    pub max_fallback_bridge_packets: u32,
    pub max_estimated_bytes: u32,
}

impl CommandListCapacityPolicy {
    pub const fn conservative_default() -> Self {
        Self {
            max_packets: u32::MAX,
            max_command_packets: u32::MAX,
            max_barrier_packets: u32::MAX,
            max_bind_packets: u32::MAX,
            max_fallback_bridge_packets: u32::MAX,
            max_estimated_bytes: u32::MAX,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandListSplitStatus {
    Ready,
    Blocked,
    Skipped,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandListSplitReason {
    None,
    SourceBlocked,
    SourceSkipped,
    PacketCapacity,
    CommandCapacity,
    BarrierCapacity,
    BindCapacity,
    FallbackBridgeCapacity,
    ByteCapacity,
    InvalidPolicy,
    SourceOverflow,
    SegmentCapacityOverflow,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandListSplitBlocker {
    None,
    SourceBlocked,
    SourceSkipped,
    InvalidPolicy,
    SourceOverflow,
    SegmentCapacityOverflow,
}

impl CommandListSplitBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandListSplitSegment {
    pub source_list_index: u32,
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_chain: u32,
    pub chain_count: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub first_packet: u32,
    pub packet_count: u32,
    pub status: CommandListSplitStatus,
    pub split_reason: CommandListSplitReason,
    pub primary_blocker: CommandListSplitBlocker,
    pub blocker_mask: u32,
    pub ready_for_future_submit: bool,
    pub continuation_index: u32,
    pub rebind_target_needed: bool,
    pub rebind_resources_needed: bool,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CommandListSplitPlan {
    pub segments: Vec<CommandListSplitSegment>,
    pub capacity: usize,
    pub ready_count: u32,
    pub blocked_count: u32,
    pub skipped_count: u32,
    pub ready_for_future_submit_count: u32,
    pub split_count: u32,
    pub continuation_count: u32,
    pub rebind_target_count: u32,
    pub rebind_resources_count: u32,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
    pub source_blocked_count: u32,
    pub source_skipped_count: u32,
    pub packet_capacity_split_count: u32,
    pub command_capacity_split_count: u32,
    pub barrier_capacity_split_count: u32,
    pub bind_capacity_split_count: u32,
    pub fallback_bridge_capacity_split_count: u32,
    pub byte_capacity_split_count: u32,
    pub invalid_policy_count: u32,
    pub source_overflow_count: u32,
    pub segment_capacity_overflow_count: u32,
    pub segment_overflow: bool,
    pub source_list_overflow: bool,
    pub source_packet_overflow: bool,
    pub source_contract_overflow: bool,
    pub source_dry_run_overflow: bool,
    pub source_chain_overflow: bool,
    pub source_plan_overflow: bool,
}

impl CommandListSplitPlan {
    pub fn new(capacity: usize) -> Self {
        let segments = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            segments,
            capacity,
            ready_count: 0,
            blocked_count: 0,
            skipped_count: 0,
            ready_for_future_submit_count: 0,
            split_count: 0,
            continuation_count: 0,
            rebind_target_count: 0,
            rebind_resources_count: 0,
            bind_target_count: 0,
            bind_resource_count: 0,
            barrier_count: 0,
            command_count: 0,
            fallback_surface_count: 0,
            fallback_composite_count: 0,
            readback_blocker_count: 0,
            estimated_packet_count: 0,
            estimated_packet_bytes: 0,
            source_blocked_count: 0,
            source_skipped_count: 0,
            packet_capacity_split_count: 0,
            command_capacity_split_count: 0,
            barrier_capacity_split_count: 0,
            bind_capacity_split_count: 0,
            fallback_bridge_capacity_split_count: 0,
            byte_capacity_split_count: 0,
            invalid_policy_count: 0,
            source_overflow_count: 0,
            segment_capacity_overflow_count: 0,
            segment_overflow: false,
            source_list_overflow: false,
            source_packet_overflow: false,
            source_contract_overflow: false,
            source_dry_run_overflow: false,
            source_chain_overflow: false,
            source_plan_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.segments.clear();
        self.ready_count = 0;
        self.blocked_count = 0;
        self.skipped_count = 0;
        self.ready_for_future_submit_count = 0;
        self.split_count = 0;
        self.continuation_count = 0;
        self.rebind_target_count = 0;
        self.rebind_resources_count = 0;
        self.bind_target_count = 0;
        self.bind_resource_count = 0;
        self.barrier_count = 0;
        self.command_count = 0;
        self.fallback_surface_count = 0;
        self.fallback_composite_count = 0;
        self.readback_blocker_count = 0;
        self.estimated_packet_count = 0;
        self.estimated_packet_bytes = 0;
        self.source_blocked_count = 0;
        self.source_skipped_count = 0;
        self.packet_capacity_split_count = 0;
        self.command_capacity_split_count = 0;
        self.barrier_capacity_split_count = 0;
        self.bind_capacity_split_count = 0;
        self.fallback_bridge_capacity_split_count = 0;
        self.byte_capacity_split_count = 0;
        self.invalid_policy_count = 0;
        self.source_overflow_count = 0;
        self.segment_capacity_overflow_count = 0;
        self.segment_overflow = false;
        self.source_list_overflow = false;
        self.source_packet_overflow = false;
        self.source_contract_overflow = false;
        self.source_dry_run_overflow = false;
        self.source_chain_overflow = false;
        self.source_plan_overflow = false;
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AbstractEncodeResult {
    Continue,
    Reject,
    Unsupported,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum EncodeAdapterStatus {
    Accepted,
    Blocked,
    Skipped,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum EncodeAdapterBlocker {
    None,
    SourceBlocked,
    SourceSkipped,
    MissingCallback,
    AdapterRejected,
    UnsupportedPacket,
    CommandListUnavailable,
    SourceOverflow,
    ReportCapacityOverflow,
}

impl EncodeAdapterBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct EncodeAdapterItem {
    pub source_list_index: u32,
    pub segment_index: u32,
    pub island_index: u32,
    pub graph_pass_index: u32,
    pub first_chain: u32,
    pub chain_count: u32,
    pub first_pass: u32,
    pub pass_count: u32,
    pub first_op: u32,
    pub op_count: u32,
    pub first_packet: u32,
    pub packet_count: u32,
    pub status: EncodeAdapterStatus,
    pub primary_blocker: EncodeAdapterBlocker,
    pub blocker_mask: u32,
    pub ready_for_future_submit: bool,
    pub continuation_index: u32,
    pub rebind_target_needed: bool,
    pub rebind_resources_needed: bool,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct EncodeAdapterReport {
    pub items: Vec<EncodeAdapterItem>,
    pub capacity: usize,
    pub accepted_count: u32,
    pub blocked_count: u32,
    pub skipped_count: u32,
    pub ready_for_future_submit_count: u32,
    pub continuation_count: u32,
    pub rebind_target_count: u32,
    pub rebind_resources_count: u32,
    pub bind_target_count: u32,
    pub bind_resource_count: u32,
    pub barrier_count: u32,
    pub command_count: u32,
    pub fallback_surface_count: u32,
    pub fallback_composite_count: u32,
    pub readback_blocker_count: u32,
    pub estimated_packet_count: u32,
    pub estimated_packet_bytes: u32,
    pub source_blocked_count: u32,
    pub source_skipped_count: u32,
    pub missing_callback_count: u32,
    pub adapter_rejected_count: u32,
    pub unsupported_packet_count: u32,
    pub command_list_unavailable_count: u32,
    pub source_overflow_count: u32,
    pub report_capacity_overflow_count: u32,
    pub report_overflow: bool,
    pub source_list_overflow: bool,
    pub source_packet_overflow: bool,
    pub source_contract_overflow: bool,
    pub source_dry_run_overflow: bool,
    pub source_chain_overflow: bool,
    pub source_plan_overflow: bool,
    pub source_split_overflow: bool,
}

impl EncodeAdapterReport {
    pub fn new(capacity: usize) -> Self {
        let items = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            items,
            capacity,
            accepted_count: 0,
            blocked_count: 0,
            skipped_count: 0,
            ready_for_future_submit_count: 0,
            continuation_count: 0,
            rebind_target_count: 0,
            rebind_resources_count: 0,
            bind_target_count: 0,
            bind_resource_count: 0,
            barrier_count: 0,
            command_count: 0,
            fallback_surface_count: 0,
            fallback_composite_count: 0,
            readback_blocker_count: 0,
            estimated_packet_count: 0,
            estimated_packet_bytes: 0,
            source_blocked_count: 0,
            source_skipped_count: 0,
            missing_callback_count: 0,
            adapter_rejected_count: 0,
            unsupported_packet_count: 0,
            command_list_unavailable_count: 0,
            source_overflow_count: 0,
            report_capacity_overflow_count: 0,
            report_overflow: false,
            source_list_overflow: false,
            source_packet_overflow: false,
            source_contract_overflow: false,
            source_dry_run_overflow: false,
            source_chain_overflow: false,
            source_plan_overflow: false,
            source_split_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        let capacity = self.capacity;
        *self = Self::new(capacity);
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CapabilityBlocker {
    None,
    ProfileDisabled,
    OpUnsupported,
    SourceFormatUnsupported,
    TargetFormatUnsupported,
    BlendModeUnsupported,
    StateNotEncodable,
    ResourceNotEncodable,
    ThreeDStateUnsupported,
    MaterialUnsupported,
    VertexLayoutUnsupported,
    ValidationFailed,
    TextureFeedbackUnsupported,
    CommandListUnavailable,
}

impl CapabilityBlocker {
    pub const fn bit(self) -> u32 {
        match self {
            Self::None => 0,
            _ => 1u32 << self as u32,
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CapabilityRule {
    pub graph_pass_index: u32,
    pub pass_index: u32,
    pub op_index: u32,
    pub command_kind: u32,
    pub planned_outcome: PlanOutcome,
    pub native_supported: bool,
    pub soft_supported: bool,
    pub state_command: bool,
    pub primary_blocker: CapabilityBlocker,
    pub blocker_mask: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct CapabilityRuleReport {
    pub rules: Vec<CapabilityRule>,
    pub capacity: usize,
    pub native_supported_count: u32,
    pub soft_supported_count: u32,
    pub state_command_count: u32,
    pub planned_native_count: u32,
    pub planned_software_count: u32,
    pub planned_unsupported_count: u32,
    pub no_blocker_count: u32,
    pub profile_disabled_count: u32,
    pub op_unsupported_count: u32,
    pub source_format_unsupported_count: u32,
    pub target_format_unsupported_count: u32,
    pub blend_mode_unsupported_count: u32,
    pub state_not_encodable_count: u32,
    pub resource_not_encodable_count: u32,
    pub three_d_state_unsupported_count: u32,
    pub material_unsupported_count: u32,
    pub vertex_layout_unsupported_count: u32,
    pub validation_failed_count: u32,
    pub texture_feedback_unsupported_count: u32,
    pub command_list_unavailable_count: u32,
    pub rule_overflow: bool,
    pub source_pass_overflow: bool,
}

impl CapabilityRuleReport {
    pub fn new(capacity: usize) -> Self {
        let rules = if capacity == usize::MAX {
            Vec::new()
        } else {
            Vec::with_capacity(capacity)
        };
        Self {
            rules,
            capacity,
            native_supported_count: 0,
            soft_supported_count: 0,
            state_command_count: 0,
            planned_native_count: 0,
            planned_software_count: 0,
            planned_unsupported_count: 0,
            no_blocker_count: 0,
            profile_disabled_count: 0,
            op_unsupported_count: 0,
            source_format_unsupported_count: 0,
            target_format_unsupported_count: 0,
            blend_mode_unsupported_count: 0,
            state_not_encodable_count: 0,
            resource_not_encodable_count: 0,
            three_d_state_unsupported_count: 0,
            material_unsupported_count: 0,
            vertex_layout_unsupported_count: 0,
            validation_failed_count: 0,
            texture_feedback_unsupported_count: 0,
            command_list_unavailable_count: 0,
            rule_overflow: false,
            source_pass_overflow: false,
        }
    }

    pub fn clear(&mut self) {
        self.rules.clear();
        self.native_supported_count = 0;
        self.soft_supported_count = 0;
        self.state_command_count = 0;
        self.planned_native_count = 0;
        self.planned_software_count = 0;
        self.planned_unsupported_count = 0;
        self.no_blocker_count = 0;
        self.profile_disabled_count = 0;
        self.op_unsupported_count = 0;
        self.source_format_unsupported_count = 0;
        self.target_format_unsupported_count = 0;
        self.blend_mode_unsupported_count = 0;
        self.state_not_encodable_count = 0;
        self.resource_not_encodable_count = 0;
        self.three_d_state_unsupported_count = 0;
        self.material_unsupported_count = 0;
        self.vertex_layout_unsupported_count = 0;
        self.validation_failed_count = 0;
        self.texture_feedback_unsupported_count = 0;
        self.command_list_unavailable_count = 0;
        self.rule_overflow = false;
        self.source_pass_overflow = false;
    }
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
            return Err(FgfxError::invalid("invalid 3d viewport or depth range"));
        }
        if self.lights.len() > LIGHT_MAX {
            return Err(FgfxError::invalid("too many lights"));
        }
        for light in &self.lights {
            if light.kind == LightType::Point && light.range <= 0.0 {
                return Err(FgfxError::invalid("point light range must be positive"));
            }
        }
        Ok(())
    }
}
