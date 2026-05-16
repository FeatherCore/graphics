#![forbid(unsafe_code)]
//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use fgfx_core::{
    command_kind_id, AlphaMode, Backend, BarrierPlan, Blend, CacheClass, CachePolicy,
    CachePriority, Caps, Color, ColorWriteMask, Command, CompareFunc, CornerRadii, CostEstimate,
    Cull, DepthClipMode, DepthFunc, Diagnostics, DisplayList, FallbackCacheHint, FallbackKind,
    FallbackSurface, FgfxError, FgfxResult, FgfxStatus, Filter, Format, FramePlan, FramePlanLimits,
    LightType, Material, MaterialMode, MaterialShading, PlanOutcomeCounts, PlannedBackend, Point,
    Primitive, Rect, RenderPass, RenderPassKind, RenderState2d, RenderState3d, SamplerState,
    StencilOp, StencilState, StrokeCap, StrokeJoin, StrokeStyle, Surface, SurfaceState,
    TextureWrap, TilePolicy, Transform2d, Transform3d, Vertex, FGFX_LAYER_STACK_MAX,
    FGFX_STATE_STACK_MAX,
};

mod common;
mod fallback;
mod frame_graph;
mod ops2d;
mod ops3d;
mod render;

#[cfg(test)]
mod generated_vector_tests;
#[cfg(test)]
mod tests;

pub use common::{read_pixel, write_pixel_raw, LayerWorkspace};
pub use fallback::{ExecutorStats, FallbackCache, FallbackCacheEntry, PlannedRenderError};
pub use frame_graph::{
    FrameGraph, FrameGraphAccessKind, FrameGraphBarrierPlan, FrameGraphDependency,
    FrameGraphDependencyPlan, FrameGraphHazard, FrameGraphHazardKind, FrameGraphHazardReport,
    FrameGraphPass, FrameGraphPassCallback, FrameGraphPassPlan, FrameGraphPlan,
    FrameGraphPlanStats, FrameGraphResourceAccess, FrameGraphResourceTransition,
    FrameGraphSchedulePlan, FrameGraphScheduleStep, FrameGraphStats, FrameTarget,
};

use common::*;
use ops2d::*;
use ops3d::*;

#[derive(Default)]
pub struct SoftBackend;
