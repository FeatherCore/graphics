#![forbid(unsafe_code)]

use fgfx_core::{
    command_kind_id, AlphaMode, Backend, BarrierPlan, Blend, CacheClass, CachePolicy,
    CachePriority, Caps, Color, ColorWriteMask, Command, CompareFunc, CornerRadii, CostEstimate,
    Cull, DepthClipMode, DepthFunc, Diagnostics, DisplayList, FallbackCacheHint, FallbackKind,
    FallbackSurface, FgfxError, FgfxResult, FgfxStatus, Filter, Format, FramePlan, FramePlanLimits,
    LightType, Material, MaterialMode, MaterialShading, PlanOutcomeCounts, Point, Primitive, Rect,
    RenderPass, RenderPassKind, RenderState2d, RenderState3d, SamplerState, StencilOp,
    StencilState, StrokeCap, StrokeJoin, StrokeStyle, Surface, SurfaceState, TextureWrap,
    TilePolicy, Transform2d, Transform3d, Vertex, FGFX_LAYER_STACK_MAX, FGFX_STATE_STACK_MAX,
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
    FrameGraph, FrameGraphAccessKind, FrameGraphBarrierPlan, FrameGraphHazard,
    FrameGraphHazardKind, FrameGraphHazardReport, FrameGraphPass, FrameGraphPassCallback,
    FrameGraphPassPlan, FrameGraphPlan, FrameGraphPlanStats, FrameGraphResourceAccess,
    FrameGraphResourceTransition, FrameGraphStats, FrameTarget,
};

use common::*;
use ops2d::*;
use ops3d::*;

#[derive(Default)]
pub struct SoftBackend;
