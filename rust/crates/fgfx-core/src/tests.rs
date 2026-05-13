//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;

// These fake backends are planning fixtures, not renderers. Their caps isolate
// individual planner decisions so Rust parity can be checked against C.
//
// 这些 fake backend 是计划层 fixture，不是渲染器。它们用 caps 隔离单个 planner
// 决策，从而检查 Rust 与 C 的语义一致性。
struct TestBackend;
struct LimitedBackend;
struct NoClipBackend;
struct NoCompositeBackend;
struct RgbaTextureBackend;
struct ReplaceOnlyBackend;

impl Backend for TestBackend {
    fn name(&self) -> &'static str {
        "test-soft"
    }

    fn caps(&self) -> Caps {
        Caps::soft_reference()
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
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
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888) | Caps::format_bit(Format::A8),
            blend_modes: Caps::all_blends(),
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

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        unreachable!("frame planner tests do not render")
    }
}

impl Backend for NoClipBackend {
    fn name(&self) -> &'static str {
        "no-clip-native"
    }

    fn caps(&self) -> Caps {
        Caps {
            clip: false,
            ..LimitedBackend.caps()
        }
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        unreachable!("frame planner tests do not render")
    }
}

impl Backend for NoCompositeBackend {
    fn name(&self) -> &'static str {
        "no-composite-native"
    }

    fn caps(&self) -> Caps {
        Caps {
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::blend_bit(Blend::Replace),
            command_list: true,
            ..Caps::default()
        }
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        unreachable!("frame planner tests do not render")
    }
}

impl Backend for RgbaTextureBackend {
    fn name(&self) -> &'static str {
        "rgba-texture-native"
    }

    fn caps(&self) -> Caps {
        Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::all_blends(),
            clear: true,
            fill_rect: true,
            blit: true,
            filter_nearest: true,
            clip: true,
            command_list: true,
            ..Caps::default()
        }
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        unreachable!("frame planner tests do not render")
    }
}

impl Backend for ReplaceOnlyBackend {
    fn name(&self) -> &'static str {
        "replace-only-native"
    }

    fn caps(&self) -> Caps {
        Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::blend_bit(Blend::Replace),
            clear: true,
            fill_rect: true,
            blit: true,
            filter_nearest: true,
            clip: true,
            command_list: true,
            ..Caps::default()
        }
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        unreachable!("frame planner tests do not render")
    }
}

fn rgba(r: u8, g: u8, b: u8, a: u8) -> Color {
    Color::rgba(r, g, b, a)
}

#[test]
fn display_list_2d_helpers_match_command_shapes() {
    let src = Surface::new(4, 4, Format::Rgba8888);
    let mask = Surface::new(4, 4, Format::A8);
    let mut list = DisplayList::default();

    list.gradient_rect(
        Rect::new(4, 5, 6, 7),
        rgba(1, 2, 3, 255),
        rgba(8, 9, 10, 255),
        true,
        Blend::Add,
    );
    list.blit(
        src.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(10, 11, 5, 6),
        Filter::Bilinear,
        Blend::SrcOver,
        AlphaMode::Premultiplied,
    )
    .unwrap();
    list.mask_blend(
        mask.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(12, 13, 4, 4),
        rgba(20, 30, 40, 200),
        Blend::SrcOver,
    )
    .unwrap();

    assert!(matches!(
        &list.commands[0],
        Command::GradientRect {
            rect,
            c0,
            c1,
            vertical: true,
            blend: Blend::Add,
        } if *rect == Rect::new(4, 5, 6, 7)
            && *c0 == rgba(1, 2, 3, 255)
            && *c1 == rgba(8, 9, 10, 255)
    ));
    assert!(matches!(
        &list.commands[1],
        Command::Blit {
            src_rect,
            dst_rect,
            filter: Filter::Bilinear,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Premultiplied,
            ..
        } if *src_rect == Rect::new(0, 0, 4, 4)
            && *dst_rect == Rect::new(10, 11, 5, 6)
    ));
    assert!(matches!(
        &list.commands[2],
        Command::MaskBlend {
            mask_rect,
            dst_rect,
            color,
            blend: Blend::SrcOver,
            ..
        } if *mask_rect == Rect::new(0, 0, 4, 4)
            && *dst_rect == Rect::new(12, 13, 4, 4)
            && *color == rgba(20, 30, 40, 200)
    ));

    let mut bad_src = Surface::new(1, 1, Format::Rgba8888);
    bad_src.pixels.clear();
    let err = list
        .blit(
            bad_src,
            Rect::new(0, 0, 1, 1),
            Rect::new(0, 0, 1, 1),
            Filter::Nearest,
            Blend::Replace,
            AlphaMode::Straight,
        )
        .unwrap_err();
    assert_eq!(err.status, FgfxStatus::Invalid);

    let mut bad_mask = Surface::new(1, 1, Format::A8);
    bad_mask.pixels.clear();
    let err = list
        .mask_blend(
            bad_mask,
            Rect::new(0, 0, 1, 1),
            Rect::new(0, 0, 1, 1),
            rgba(255, 255, 255, 255),
            Blend::Replace,
        )
        .unwrap_err();
    assert_eq!(err.status, FgfxStatus::Invalid);
}

#[test]
fn display_list_draw_vertices_helper_validates() {
    let mut list = DisplayList::default();

    let err = list
        .draw_vertices(
            Primitive::Points,
            Vec::new(),
            Vec::new(),
            None,
            IDENTITY_MVP,
            RenderState3d::default(),
        )
        .unwrap_err();
    assert_eq!(err.status, FgfxStatus::Invalid);

    let mut invalid_state = RenderState3d {
        depth_min: 1.0,
        depth_max: 0.0,
        ..RenderState3d::default()
    };
    let err = list
        .draw_vertices(
            Primitive::Points,
            vec![Vertex::new(0.0, 0.0, 0.5, rgba(255, 0, 0, 255))],
            Vec::new(),
            None,
            IDENTITY_MVP,
            invalid_state.clone(),
        )
        .unwrap_err();
    assert_eq!(err.status, FgfxStatus::Invalid);

    invalid_state.depth_min = 0.0;
    invalid_state.depth_max = 1.0;
    list.draw_vertices(
        Primitive::Points,
        vec![Vertex::new(0.0, 0.0, 0.5, rgba(255, 0, 0, 255))],
        Vec::new(),
        None,
        IDENTITY_MVP,
        invalid_state,
    )
    .unwrap();

    assert!(matches!(
        &list.commands[0],
        Command::DrawVertices {
            primitive: Primitive::Points,
            vertices,
            indices,
            texture: None,
            mvp,
            state,
        } if vertices.len() == 1
            && indices.is_empty()
            && *mvp == IDENTITY_MVP
            && *state == RenderState3d::default()
    ));
}

#[test]
fn public_error_paths_report_typed_statuses() {
    let mut list = DisplayList::default();
    assert_eq!(list.pop_state().unwrap_err().status, FgfxStatus::Invalid);
    for _ in 0..FGFX_STATE_STACK_MAX {
        list.push_state().unwrap();
    }
    assert_eq!(list.push_state().unwrap_err().status, FgfxStatus::Overflow);

    let invalid_style = StrokeStyle {
        thickness: 0,
        ..StrokeStyle::default()
    };
    assert_eq!(
        invalid_style.validate().unwrap_err().status,
        FgfxStatus::Invalid
    );

    let mut registry = ResourceRegistry::new(0);
    let mut surface = Surface::new(1, 1, Format::Rgba8888);
    assert_eq!(
        registry
            .register_surface(&mut surface, ResourceKind::Surface, 0)
            .unwrap_err()
            .status,
        FgfxStatus::NoMem
    );

    let array = VertexArray::new(Primitive::Triangles, Vec::new(), Vec::new(), 0, None);
    assert_eq!(array.validate().unwrap_err().status, FgfxStatus::Invalid);
}

fn planner_contract_limits() -> FramePlanLimits {
    FramePlanLimits {
        dirty_capacity: 4,
        tile_capacity: 8,
        barrier_capacity: 4,
        pass_capacity: 4,
        fallback_surface_capacity: 2,
        composite_capacity: 2,
    }
}

#[derive(Clone, Copy)]
enum ContractBackend {
    Limited,
    NoComposite,
}

struct FallbackContractContext {
    mask: Surface,
    src: Surface,
    points: Vec<Point>,
}

impl FallbackContractContext {
    fn new() -> Self {
        Self {
            mask: Surface::new(4, 4, Format::A8).with_resource(55, 2),
            src: Surface::new(4, 4, Format::Rgba8888).with_resource(66, 3),
            points: vec![
                Point { x: 8, y: 8 },
                Point { x: 18, y: 8 },
                Point { x: 14, y: 18 },
            ],
        }
    }
}

struct FallbackContractCase {
    name: &'static str,
    backend: ContractBackend,
    limits: FramePlanLimits,
    build: fn(&mut DisplayList, &FallbackContractContext),
    fallback: FallbackKind,
    surface_count: usize,
    composite_count: usize,
    cache_hint: Option<FallbackCacheHint>,
    cache_key_stable: bool,
    dependent_resource_id: u64,
    overflow: bool,
}

fn build_contract_gradient(list: &mut DisplayList, _ctx: &FallbackContractContext) {
    list.gradient_rect(
        Rect::new(8, 8, 10, 6),
        rgba(10, 20, 30, 255),
        rgba(200, 180, 90, 255),
        true,
        Blend::SrcOver,
    );
}

fn build_contract_mask(list: &mut DisplayList, ctx: &FallbackContractContext) {
    list.mask_blend(
        ctx.mask.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(12, 10, 8, 8),
        rgba(220, 80, 40, 192),
        Blend::SrcOver,
    )
    .unwrap();
}

fn build_contract_fill_path(list: &mut DisplayList, ctx: &FallbackContractContext) {
    list.fill_path(ctx.points.clone(), rgba(20, 200, 120, 255), Blend::SrcOver);
}

fn build_contract_stroke_path(list: &mut DisplayList, ctx: &FallbackContractContext) {
    list.stroke_path(
        ctx.points.clone(),
        true,
        rgba(20, 120, 220, 255),
        Blend::Add,
    );
}

fn build_contract_affine(list: &mut DisplayList, ctx: &FallbackContractContext) {
    list.blit_affine(
        ctx.src.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(10, 10, 8, 8),
        Transform2d::identity(),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );
}

fn push_contract_state(list: &mut DisplayList) {
    list.push_state().unwrap();
    list.clip_rect(Rect::new(8, 8, 8, 8));
    list.set_opacity(128);
    list.set_transform(Transform2d {
        m00: 65_536,
        m01: 0,
        m02: 2 * 65_536,
        m10: 0,
        m11: 65_536,
        m12: 65_536,
    });
}

fn pop_contract_state(list: &mut DisplayList) {
    list.pop_state().unwrap();
}

fn build_contract_stateful_gradient(list: &mut DisplayList, ctx: &FallbackContractContext) {
    push_contract_state(list);
    build_contract_gradient(list, ctx);
    pop_contract_state(list);
}

fn build_contract_stateful_mask(list: &mut DisplayList, ctx: &FallbackContractContext) {
    push_contract_state(list);
    build_contract_mask(list, ctx);
    pop_contract_state(list);
}

fn build_contract_stateful_affine(list: &mut DisplayList, ctx: &FallbackContractContext) {
    push_contract_state(list);
    build_contract_affine(list, ctx);
    pop_contract_state(list);
}

fn build_contract_stateful_path(list: &mut DisplayList, ctx: &FallbackContractContext) {
    push_contract_state(list);
    list.fill_path(ctx.points.clone(), rgba(200, 60, 30, 255), Blend::SrcOver);
    pop_contract_state(list);
}

fn build_contract_replace_affine(list: &mut DisplayList, ctx: &FallbackContractContext) {
    list.blit_affine(
        ctx.src.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(10, 10, 8, 8),
        Transform2d::identity(),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    );
}

fn build_contract_shape(list: &mut DisplayList, _ctx: &FallbackContractContext) {
    list.fill_rounded_rect(
        Rect::new(6, 6, 12, 10),
        4,
        rgba(255, 120, 40, 255),
        Blend::SrcOver,
    );
}

fn build_contract_3d(list: &mut DisplayList, _ctx: &FallbackContractContext) {
    list.draw_vertices(
        Primitive::Triangles,
        vec![
            Vertex::new(-0.8, -0.8, 0.2, rgba(255, 0, 0, 255)),
            Vertex::new(0.8, -0.8, 0.2, rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.8, 0.2, rgba(0, 0, 255, 255)),
        ],
        Vec::new(),
        None,
        IDENTITY_MVP,
        RenderState3d::default(),
    )
    .unwrap();
}

#[test]
fn backend_neutral_fallback_contract_cases() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let full_limits = FramePlanLimits {
        dirty_capacity: 4,
        tile_capacity: 8,
        barrier_capacity: 8,
        pass_capacity: 4,
        fallback_surface_capacity: 2,
        composite_capacity: 2,
    };
    let no_surface_limits = FramePlanLimits {
        fallback_surface_capacity: 0,
        composite_capacity: 0,
        ..full_limits
    };
    let cases = [
        FallbackContractCase {
            name: "gradient independent",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_gradient,
            fallback: FallbackKind::IndependentPrerender,
            surface_count: 1,
            composite_count: 1,
            cache_hint: Some(FallbackCacheHint::StaticCommand),
            cache_key_stable: true,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "mask independent resource dependent",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_mask,
            fallback: FallbackKind::IndependentPrerender,
            surface_count: 1,
            composite_count: 1,
            cache_hint: Some(FallbackCacheHint::ExternalResourceDependent),
            cache_key_stable: true,
            dependent_resource_id: 55,
            overflow: false,
        },
        FallbackContractCase {
            name: "fill path independent",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_fill_path,
            fallback: FallbackKind::IndependentPrerender,
            surface_count: 1,
            composite_count: 1,
            cache_hint: Some(FallbackCacheHint::StaticCommand),
            cache_key_stable: true,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "stroke path independent",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_stroke_path,
            fallback: FallbackKind::IndependentPrerender,
            surface_count: 1,
            composite_count: 1,
            cache_hint: Some(FallbackCacheHint::StaticCommand),
            cache_key_stable: true,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "affine independent resource dependent",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_affine,
            fallback: FallbackKind::IndependentPrerender,
            surface_count: 1,
            composite_count: 1,
            cache_hint: Some(FallbackCacheHint::ExternalResourceDependent),
            cache_key_stable: true,
            dependent_resource_id: 66,
            overflow: false,
        },
        FallbackContractCase {
            name: "stateful gradient ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_stateful_gradient,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "stateful mask ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_stateful_mask,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "stateful affine ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_stateful_affine,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "stateful path ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_stateful_path,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "replace affine ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_replace_affine,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "shape ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_shape,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "3d ordered",
            backend: ContractBackend::Limited,
            limits: full_limits,
            build: build_contract_3d,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "no composite ordered",
            backend: ContractBackend::NoComposite,
            limits: full_limits,
            build: build_contract_gradient,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: false,
        },
        FallbackContractCase {
            name: "capacity overflow ordered",
            backend: ContractBackend::Limited,
            limits: no_surface_limits,
            build: build_contract_gradient,
            fallback: FallbackKind::OrderedDirectSoftware,
            surface_count: 0,
            composite_count: 0,
            cache_hint: None,
            cache_key_stable: false,
            dependent_resource_id: 0,
            overflow: true,
        },
    ];

    for case in cases {
        let mut list = DisplayList::default();
        (case.build)(&mut list, &ctx);
        let backend: &dyn Backend = match case.backend {
            ContractBackend::Limited => &LimitedBackend,
            ContractBackend::NoComposite => &NoCompositeBackend,
        };
        let plan = list.plan_for_backend(&target, backend, TilePolicy::default(), case.limits);

        assert_eq!(plan.outcomes.software_fallback, 1, "{} outcome", case.name);
        assert_eq!(plan.outcomes.unsupported, 0, "{} unsupported", case.name);
        assert_eq!(
            plan.stats.unsupported_ops, 0,
            "{} unsupported ops",
            case.name
        );
        assert_eq!(plan.passes.len(), 1, "{} pass count", case.name);
        assert_eq!(
            plan.passes[0].outcome,
            PlanOutcome::SoftwareFallback,
            "{} pass outcome",
            case.name
        );
        assert_eq!(
            plan.passes[0].fallback, case.fallback,
            "{} fallback",
            case.name
        );
        assert_eq!(
            plan.fallback_surfaces.len(),
            case.surface_count,
            "{} surface count",
            case.name
        );
        assert_eq!(
            plan.synthetic_composites.len(),
            case.composite_count,
            "{} composite count",
            case.name
        );
        assert_eq!(
            plan.stats.fallback_surface_overflow, case.overflow,
            "{} surface overflow",
            case.name
        );
        assert_eq!(
            plan.stats.synthetic_composite_overflow, case.overflow,
            "{} composite overflow",
            case.name
        );

        if let Some(cache_hint) = case.cache_hint {
            let surface = &plan.fallback_surfaces[0];
            assert_eq!(surface.cache_hint, cache_hint, "{} cache hint", case.name);
            assert_eq!(
                surface.cache_key_stable, case.cache_key_stable,
                "{} stable cache key",
                case.name
            );
            assert_ne!(surface.cache_key, 0, "{} cache key", case.name);
            assert_eq!(
                surface.dependent_resource_id, case.dependent_resource_id,
                "{} dependent resource",
                case.name
            );
            assert_eq!(plan.synthetic_composites[0].source_surface_id, surface.id);
            assert_eq!(plan.synthetic_composites[0].target_bounds, surface.bounds);
        } else {
            assert_eq!(
                plan.stats.fallback_independent, 0,
                "{} independent stats",
                case.name
            );
            assert_eq!(
                plan.stats.fallback_ordered_direct, 1,
                "{} ordered stats",
                case.name
            );
        }
    }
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
fn resource_upload_desc_from_surface_prepares_gpu_read() {
    let backend = ResourceUploadBackend::new(1);
    let mut surface = Surface::new(4, 4, Format::Rgba8888).with_resource(55, 3);
    let mut barriers = BarrierPlan::new(4);

    surface.commit(SurfaceState::CPU_WRITE);
    let desc = ResourceUploadDesc::from_surface(
        backend,
        &mut surface,
        SurfaceState::GPU_READ,
        &mut barriers,
    )
    .unwrap();

    assert_eq!(desc.backend, backend);
    assert_eq!(desc.resource_id, 55);
    assert_eq!(desc.generation, 4);
    assert_eq!(desc.kind, ResourceKind::Surface);
    assert_eq!(desc.format, Format::Rgba8888);
    assert_eq!(desc.width, 4);
    assert_eq!(desc.height, 4);
    assert_eq!(desc.stride, 16);
    assert_eq!(desc.prepared_access, SurfaceState::GPU_READ);
    assert!(!desc.barrier_overflow);
    assert_eq!(
        barriers.ops,
        vec![BarrierOp::FlushCpu, BarrierOp::OwnershipTransfer]
    );
    assert!(surface.state.contains(SurfaceState::GPU_READ));
    assert!(!surface.state.contains(SurfaceState::DIRTY_CPU));
}

#[test]
fn resource_upload_desc_from_entry_uses_registry_metadata() {
    let backend = ResourceUploadBackend::new(2);
    let mut registry = ResourceRegistry::new(1);
    let mut target = Surface::new(2, 2, Format::Rgba8888);

    registry
        .register_render_target(&mut target, 0)
        .expect("render target resource");
    let entry = registry.find(target.resource_id).unwrap();
    let desc = ResourceUploadDesc::from_entry(backend, entry, SurfaceState::GPU_WRITE).unwrap();

    assert_eq!(desc.backend, backend);
    assert_eq!(desc.resource_id, target.resource_id);
    assert_eq!(desc.generation, target.generation);
    assert_eq!(desc.kind, ResourceKind::RenderTarget);
    assert_eq!(desc.width, 2);
    assert_eq!(desc.height, 2);
    assert_eq!(desc.prepared_access, SurfaceState::GPU_WRITE);
    assert!(!desc.barrier_overflow);
}

#[test]
fn resource_upload_desc_reports_barrier_overflow() {
    let backend = ResourceUploadBackend::new(1);
    let mut surface = Surface::new(4, 4, Format::Rgba8888).with_resource(56, 1);
    let mut barriers = BarrierPlan::new(1);

    surface.commit(SurfaceState::CPU_WRITE);
    let desc = ResourceUploadDesc::from_surface(
        backend,
        &mut surface,
        SurfaceState::GPU_READ,
        &mut barriers,
    )
    .unwrap();

    assert!(desc.barrier_overflow);
    assert_eq!(barriers.ops, vec![BarrierOp::FlushCpu]);
}

#[test]
fn resource_upload_cache_store_lookup_replace_and_invalidate() {
    let backend = ResourceUploadBackend::new(1);
    let other_backend = ResourceUploadBackend::new(2);
    let mut cache = ResourceUploadCache::new(2);
    let mut desc = ResourceUploadDesc {
        backend,
        resource_id: 70,
        generation: 3,
        kind: ResourceKind::Texture,
        format: Format::Rgba8888,
        width: 8,
        height: 4,
        stride: 32,
        prepared_access: SurfaceState::GPU_READ,
        barrier_overflow: false,
    };

    cache.store(desc, 900).unwrap();
    assert_eq!(cache.len(), 1);
    assert_eq!(
        cache
            .lookup(backend, 70, 3, SurfaceState::GPU_READ)
            .unwrap()
            .handle,
        900
    );
    assert!(cache
        .lookup(backend, 70, 4, SurfaceState::GPU_READ)
        .is_none());
    assert!(cache
        .lookup(other_backend, 70, 3, SurfaceState::GPU_READ)
        .is_none());
    assert!(cache
        .lookup(backend, 70, 3, SurfaceState::GPU_WRITE)
        .is_none());

    desc.generation = 4;
    cache.store(desc, 901).unwrap();
    assert_eq!(cache.len(), 1);
    assert!(cache
        .lookup(backend, 70, 3, SurfaceState::GPU_READ)
        .is_none());
    assert_eq!(
        cache
            .lookup(backend, 70, 4, SurfaceState::GPU_READ)
            .unwrap()
            .handle,
        901
    );

    cache.invalidate_resource(70);
    assert!(cache.is_empty());
    assert!(cache
        .lookup(backend, 70, 4, SurfaceState::GPU_READ)
        .is_none());
}

#[test]
fn resource_upload_rejects_invalid_inputs_and_capacity() {
    let backend = ResourceUploadBackend::new(1);
    let mut surface = Surface::new(2, 2, Format::Rgba8888);
    let mut barriers = BarrierPlan::new(2);

    assert!(ResourceUploadDesc::from_surface(
        backend,
        &mut surface,
        SurfaceState::GPU_READ,
        &mut barriers,
    )
    .is_err());

    surface.set_resource(80, 1);
    assert!(ResourceUploadDesc::from_surface(
        ResourceUploadBackend::new(0),
        &mut surface,
        SurfaceState::GPU_READ,
        &mut barriers,
    )
    .is_err());
    assert!(ResourceUploadDesc::from_surface(
        backend,
        &mut surface,
        SurfaceState::CPU_READ,
        &mut barriers,
    )
    .is_err());

    barriers.clear();
    let desc = ResourceUploadDesc::from_surface(
        backend,
        &mut surface,
        SurfaceState::GPU_READ,
        &mut barriers,
    )
    .unwrap();
    let mut cache = ResourceUploadCache::new(1);
    assert!(cache.store(desc, 0).is_err());
    cache.store(desc, 33).unwrap();

    let mut other = desc;
    other.resource_id = 81;
    assert_eq!(
        cache.store(other, 34).unwrap_err().status,
        FgfxStatus::NoMem
    );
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
            return Err(FgfxError::unsupported("unsupported format"));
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

    let fail = |_desc: &ImageDecodeDesc<'_>, _surface: &mut Surface| {
        Err(FgfxError::invalid("decode failed"))
    };
    let fail_desc = ImageDecodeDesc {
        decode: &fail,
        generation: 4,
        ..desc
    };
    let mut failed = Surface::new(2, 2, Format::Rgba8888);
    assert_eq!(
        decode_image_cached(Some(&mut cache), &fail_desc, &mut failed),
        Err(FgfxError::invalid("decode failed"))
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
fn planner_target_format_gap_uses_ordered_soft_fallback() {
    let target = Surface::new(32, 32, Format::Rgb565);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(2, 2, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );

    assert_eq!(plan.outcomes.native_hardware, 0);
    assert_eq!(plan.outcomes.software_fallback, 1);
    assert_eq!(plan.stats.unsupported_ops, 0);
    assert_eq!(plan.passes[0].kind, RenderPassKind::Software);
    assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
    assert!(plan.fallback_surfaces.is_empty());
}

#[test]
fn planner_source_format_gap_uses_ordered_soft_fallback() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let source = Surface::new(4, 4, Format::A8);
    let mut list = DisplayList::default();
    list.commands.push(Command::Blit {
        src: source,
        src_rect: Rect::new(0, 0, 4, 4),
        dst_rect: Rect::new(4, 4, 4, 4),
        filter: Filter::Nearest,
        blend: Blend::Replace,
        alpha_mode: AlphaMode::Straight,
    });

    let plan = list.plan_for_backend(
        &target,
        &RgbaTextureBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );

    assert_eq!(plan.outcomes.native_hardware, 0);
    assert_eq!(plan.outcomes.software_fallback, 1);
    assert_eq!(plan.stats.unsupported_ops, 0);
    assert_eq!(plan.passes[0].kind, RenderPassKind::Software);
    assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
    assert!(plan.fallback_surfaces.is_empty());
}

#[test]
fn planner_blend_gap_uses_ordered_soft_fallback() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(4, 4, 8, 8), rgba(0, 255, 0, 128), Blend::Add);

    let plan = list.plan_for_backend(
        &target,
        &ReplaceOnlyBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );

    assert_eq!(plan.outcomes.native_hardware, 0);
    assert_eq!(plan.outcomes.software_fallback, 1);
    assert_eq!(plan.stats.unsupported_ops, 0);
    assert_eq!(plan.passes[0].kind, RenderPassKind::Software);
    assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
    assert!(plan.fallback_surfaces.is_empty());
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

fn command_chain_test_pass(
    kind: RenderPassKind,
    outcome: PlanOutcome,
    first_op: u32,
    op_count: u32,
    fallback: FallbackKind,
) -> RenderPass {
    RenderPass {
        kind,
        outcome,
        first_op,
        op_count,
        bounds: Rect::new(0, 0, 8, 8),
        cost: CostEstimate {
            submit_count: 1,
            command_bytes: 32,
            ..CostEstimate::default()
        },
        barrier_first: 0,
        barrier_count: 0,
        fallback,
    }
}

fn command_chain_manual_plan(passes: Vec<RenderPass>, caps: Caps) -> FramePlan {
    FramePlan {
        dirty: Region::new(0),
        tiles: Region::new(0),
        barriers: BarrierPlan::new(0),
        passes,
        fallback_surfaces: Vec::new(),
        synthetic_composites: Vec::new(),
        caps,
        backend_kind: PlannedBackend::Native,
        stats: FramePlanStats::default(),
        planned_surface_state: SurfaceState::empty(),
        cost: CostEstimate::default(),
        outcomes: PlanOutcomeCounts::default(),
    }
}

#[test]
fn command_chain_merges_native_passes() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);

    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                1,
                1,
                FallbackKind::None,
            ),
        ],
        LimitedBackend.caps(),
    );

    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 1);
    assert_eq!(chains.native_hardware_count, 1);
    assert_eq!(chains.estimated_submit_count, 2);
    assert_eq!(chains.estimated_context_restart_count, 0);
    assert_eq!(chains.chains[0].kind, CommandChainKind::NativeHardware);
    assert_eq!(chains.chains[0].pass_count, 2);
    assert_eq!(chains.chains[0].op_count, 2);
    assert_eq!(chains.chains[0].break_reason, CommandChainBreakReason::None);
}

#[test]
fn command_chain_merges_encodable_state_gap() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.clip_rect(Rect::new(0, 0, 16, 16));
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    assert_eq!(plan.passes.len(), 2);

    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 1);
    assert_eq!(chains.chains[0].kind, CommandChainKind::NativeHardware);
    assert_eq!(chains.chains[0].pass_count, 2);
    assert_eq!(chains.chains[0].first_op, 0);
    assert_eq!(chains.chains[0].op_count, 3);
}

#[test]
fn command_chain_breaks_on_unencodable_state_gap() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.clip_rect(Rect::new(0, 0, 16, 16));
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &NoClipBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );

    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 2);
    assert_eq!(chains.chains[0].kind, CommandChainKind::NativeHardware);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::StateNotEncodable
    );
    assert_eq!(chains.chains[1].kind, CommandChainKind::SoftwareFallback);
}

#[test]
fn command_chain_breaks_for_fallback_and_ordered_software() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 3);
    assert_eq!(chains.software_fallback_count, 1);
    assert_eq!(chains.fallback_surface_count, 1);
    assert_eq!(chains.synthetic_composite_count, 1);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::SoftwareFallback
    );
    assert_eq!(
        chains.chains[1].fallback,
        FallbackKind::IndependentPrerender
    );

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_replace_affine(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 3);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::OrderedSoftware
    );
    assert_eq!(
        chains.chains[1].fallback,
        FallbackKind::OrderedDirectSoftware
    );
}

#[test]
fn command_chain_breaks_for_unsupported_and_barrier() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);

    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Unsupported,
                PlanOutcome::Unsupported,
                1,
                1,
                FallbackKind::None,
            ),
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 2);
    assert_eq!(chains.unsupported_count, 1);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::Unsupported
    );

    let mut blocked = command_chain_test_pass(
        RenderPassKind::Native,
        PlanOutcome::NativeHardware,
        1,
        1,
        FallbackKind::None,
    );
    blocked.barrier_count = 1;
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            blocked,
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 2);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::BarrierRequired
    );
}

#[test]
fn command_chain_capacity_and_source_overflow_flags() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list
        .build_command_chains_prepared_limited(&plan, 1)
        .unwrap();

    assert_eq!(chains.chains.len(), 1);
    assert!(chains.chain_overflow);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::ChainCapacityOverflow
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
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
    let chains = list
        .build_command_chains_prepared_limited(&plan, 1)
        .unwrap();

    assert!(chains.source_pass_overflow);
    assert_eq!(
        chains.chains[0].break_reason,
        CommandChainBreakReason::SourcePlanOverflow
    );
}

#[test]
fn command_island_stitches_independent_fallback() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    for chain in &mut chains.chains {
        chain.graph_pass_index = 7;
    }
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 3);
    assert_eq!(islands.islands.len(), 1);
    assert_eq!(islands.native_island_count, 1);
    assert_eq!(islands.bridged_island_count, 1);
    assert_eq!(islands.bridged_fallback_count, 1);
    assert_eq!(islands.estimated_submit_count, 1);
    assert_eq!(islands.estimated_context_restart_count, 0);
    assert_eq!(islands.islands[0].graph_pass_index, 7);
    assert_eq!(islands.islands[0].first_chain, 0);
    assert_eq!(islands.islands[0].chain_count, 3);
    assert_eq!(islands.islands[0].pass_count, 3);
    assert_eq!(islands.islands[0].op_count, 3);
    assert_eq!(islands.islands[0].native_chain_count, 2);
    assert_eq!(islands.islands[0].bridged_fallback_count, 1);
    assert_eq!(islands.islands[0].fallback_surface_count, 1);
    assert_eq!(islands.islands[0].synthetic_composite_count, 1);
    assert_eq!(islands.islands[0].estimated_submit_count, 1);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::None
    );
}

#[test]
fn command_island_repeated_fallback_bridge() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 6, 6), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(
        Rect::new(8, 0, 6, 6),
        rgba(255, 255, 0, 255),
        Blend::Replace,
    );
    list.fill_rect(Rect::new(18, 0, 6, 6), rgba(0, 255, 0, 255), Blend::Replace);
    list.fill_rect(
        Rect::new(24, 0, 6, 6),
        rgba(0, 255, 255, 255),
        Blend::Replace,
    );
    list.fill_rect(Rect::new(30, 0, 6, 6), rgba(0, 0, 255, 255), Blend::Replace);

    let mut plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Software,
                PlanOutcome::SoftwareFallback,
                1,
                1,
                FallbackKind::IndependentPrerender,
            ),
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                2,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Software,
                PlanOutcome::SoftwareFallback,
                3,
                1,
                FallbackKind::IndependentPrerender,
            ),
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                4,
                1,
                FallbackKind::None,
            ),
        ],
        LimitedBackend.caps(),
    );
    plan.fallback_surfaces.push(FallbackSurface {
        id: 0,
        bounds: Rect::new(8, 0, 6, 6),
        format: Format::Rgba8888,
        stride: 24,
        estimated_bytes: 144,
        producer_pass_index: 1,
        composite_pass_index: 2,
        cache_hint: FallbackCacheHint::StaticCommand,
        cache_key: 101,
        cache_key_stable: true,
        dependent_resource_id: 0,
    });
    plan.fallback_surfaces.push(FallbackSurface {
        id: 1,
        bounds: Rect::new(24, 0, 6, 6),
        format: Format::Rgba8888,
        stride: 24,
        estimated_bytes: 144,
        producer_pass_index: 3,
        composite_pass_index: 4,
        cache_hint: FallbackCacheHint::StaticCommand,
        cache_key: 102,
        cache_key_stable: true,
        dependent_resource_id: 0,
    });
    plan.synthetic_composites.push(SyntheticComposite {
        source_surface_id: 0,
        target_bounds: Rect::new(8, 0, 6, 6),
        blend: Blend::SrcOver,
        insert_after_op: 1,
        eligible_backend: PlannedBackend::Native,
    });
    plan.synthetic_composites.push(SyntheticComposite {
        source_surface_id: 1,
        target_bounds: Rect::new(24, 0, 6, 6),
        blend: Blend::SrcOver,
        insert_after_op: 3,
        eligible_backend: PlannedBackend::Native,
    });
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(chains.chains.len(), 5);
    assert_eq!(islands.islands.len(), 1);
    assert_eq!(islands.bridged_fallback_count, 2);
    assert_eq!(islands.fallback_surface_count, 2);
    assert_eq!(islands.synthetic_composite_count, 2);
    assert_eq!(islands.islands[0].native_chain_count, 3);
    assert_eq!(islands.islands[0].chain_count, 5);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::None
    );
}

#[test]
fn command_island_boundaries() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_replace_affine(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(islands.islands.len(), 2);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::OrderedSoftware
    );

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(8, 0, 4, 4), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Unsupported,
                PlanOutcome::Unsupported,
                1,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                2,
                1,
                FallbackKind::None,
            ),
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(islands.islands.len(), 2);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::Unsupported
    );

    let mut blocked = command_chain_test_pass(
        RenderPassKind::Native,
        PlanOutcome::NativeHardware,
        1,
        1,
        FallbackKind::None,
    );
    blocked.barrier_count = 1;
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            blocked,
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(islands.islands.len(), 2);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::BarrierRequired
    );
}

#[test]
fn command_island_missing_bridge_and_overflow() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let mut plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    plan.synthetic_composites.clear();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert_eq!(islands.islands.len(), 2);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::MissingBridge
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        FramePlanLimits {
            dirty_capacity: 8,
            tile_capacity: 16,
            barrier_capacity: 8,
            pass_capacity: 4,
            fallback_surface_capacity: 0,
            composite_capacity: 0,
        },
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();

    assert!(islands.fallback_surface_overflow);
    assert!(islands.synthetic_composite_overflow);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::FallbackOverflow
    );
}

#[test]
fn command_island_capacity_and_source_overflow_flags() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list
        .build_command_chains_prepared_limited(&plan, 1)
        .unwrap();
    let islands = chains.build_islands_prepared_limited(&plan, 1).unwrap();

    assert!(islands.chain_overflow);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::ChainOverflow
    );

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    let mut plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    plan.stats.pass_overflow = true;
    let chains = list
        .build_command_chains_prepared_limited(&plan, 1)
        .unwrap();
    let islands = chains.build_islands_prepared_limited(&plan, 1).unwrap();

    assert!(islands.source_plan_overflow);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::SourcePlanOverflow
    );

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(8, 0, 4, 4), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Unsupported,
                PlanOutcome::Unsupported,
                1,
                1,
                FallbackKind::None,
            ),
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                2,
                1,
                FallbackKind::None,
            ),
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared_limited(&plan, 1).unwrap();

    assert_eq!(islands.islands.len(), 1);
    assert!(islands.island_overflow);
    assert_eq!(
        islands.islands[0].break_reason,
        CommandIslandBreakReason::IslandCapacityOverflow
    );
}

#[test]
fn command_chain_readiness_native_and_resource_requirements() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    assert_eq!(readiness.items.len(), 1);
    assert_eq!(readiness.submit_candidate_count, 1);
    assert!(readiness.items[0].submit_candidate);
    assert!(readiness.items[0].needs_gpu_write_target);
    assert!(!readiness.items[0].needs_gpu_read_resource);
    assert!(!readiness.items[0].needs_upload_handle);
    assert_eq!(readiness.items[0].cost_pressure.submit, 1);

    let mut src = Surface::new(4, 4, Format::Rgba8888);
    src.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    assert_eq!(readiness.items.len(), 1);
    assert_eq!(readiness.submit_candidate_count, 0);
    assert_eq!(readiness.needs_gpu_read_resource_count, 1);
    assert_eq!(readiness.needs_upload_handle_count, 1);
    assert!(readiness.items[0].needs_gpu_read_resource);
    assert!(readiness.items[0].needs_upload_handle);
    assert_eq!(readiness.items[0].cost_pressure.resource_bind, 1);
}

#[test]
fn command_chain_readiness_barrier_and_capacity() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);
    let mut blocked = command_chain_test_pass(
        RenderPassKind::Native,
        PlanOutcome::NativeHardware,
        1,
        1,
        FallbackKind::None,
    );
    blocked.barrier_count = 1;
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            blocked,
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    assert_eq!(readiness.items.len(), 2);
    assert!(readiness.items[0].needs_barrier);
    assert_eq!(
        readiness.items[0].break_detail,
        CommandChainBreakDetail::BarrierRequired
    );
    assert!(!readiness.items[0].submit_candidate);
    assert!(readiness.items[1].needs_barrier);
    assert_eq!(readiness.needs_barrier_count, 2);

    let readiness = chains
        .build_readiness_prepared_limited(&plan, &list, &islands, 1)
        .unwrap();
    assert_eq!(readiness.items.len(), 1);
    assert!(readiness.readiness_overflow);
}

#[test]
fn command_chain_readiness_fallback_bridge_and_readback() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    assert_eq!(readiness.items.len(), 3);
    assert_eq!(readiness.fallback_bridgeable_count, 1);
    assert!(readiness.items[1].fallback_bridgeable);
    assert_eq!(readiness.items[1].cost_pressure.fallback_allocation, 1);
    assert_eq!(readiness.items[1].cost_pressure.fallback_composite, 1);
    assert!(!readiness.items[1].submit_candidate);

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Software,
            PlanOutcome::SoftwareFallback,
            0,
            1,
            FallbackKind::ReadbackRequired,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    assert_eq!(readiness.items.len(), 1);
    assert_eq!(readiness.readback_risk_count, 1);
    assert!(readiness.items[0].has_readback_risk);
    assert_eq!(
        readiness.items[0].break_detail,
        CommandChainBreakDetail::RequiresCpuReadback
    );
    assert!(!readiness.items[0].submit_candidate);
}

#[test]
fn resource_requirement_manifest_native_resource_and_overflow() {
    let mut src = Surface::new(4, 4, Format::Rgba8888);
    src.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    chains.chains[0].graph_pass_index = 3;
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();

    let manifest = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();

    assert_eq!(manifest.items.len(), 3);
    assert_eq!(manifest.gpu_write_target_count, 1);
    assert_eq!(manifest.gpu_read_resource_count, 1);
    assert_eq!(manifest.upload_handle_count, 1);
    assert_eq!(manifest.anonymous_count, 1);
    assert!(!manifest.requirement_overflow);
    assert_eq!(
        manifest.items[0].kind,
        ResourceRequirementKind::GpuWriteTarget
    );
    assert!(manifest.items[0].anonymous);
    assert_eq!(manifest.items[0].desired_access, SurfaceState::GPU_WRITE);
    assert_eq!(
        manifest.items[1].kind,
        ResourceRequirementKind::GpuReadResource
    );
    assert_eq!(manifest.items[1].resource_id, 77);
    assert_eq!(manifest.items[1].generation, 1);
    assert_eq!(manifest.items[1].graph_pass_index, 3);
    assert_eq!(manifest.items[1].island_index, 0);
    assert_eq!(
        manifest.items[2].kind,
        ResourceRequirementKind::UploadHandle
    );

    let manifest = chains
        .build_resource_requirements_prepared_limited(&plan, &list, &islands, &readiness, 2)
        .unwrap();
    assert_eq!(manifest.items.len(), 2);
    assert!(manifest.requirement_overflow);
}

#[test]
fn resource_requirement_manifest_barrier_fallback_readback() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let manifest = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();

    assert_eq!(manifest.fallback_surface_count, 1);
    assert_eq!(manifest.synthetic_composite_count, 1);
    assert!(manifest
        .items
        .iter()
        .any(|item| item.kind == ResourceRequirementKind::FallbackSurface));
    assert!(manifest
        .items
        .iter()
        .any(|item| item.kind == ResourceRequirementKind::SyntheticComposite));

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);
    let mut blocked = command_chain_test_pass(
        RenderPassKind::Native,
        PlanOutcome::NativeHardware,
        1,
        1,
        FallbackKind::None,
    );
    blocked.barrier_count = 1;
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            blocked,
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let manifest = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();

    assert_eq!(manifest.barrier_count, 2);
    assert_eq!(manifest.items[1].kind, ResourceRequirementKind::Barrier);
    assert_eq!(manifest.items[1].barrier_count, 1);

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Software,
            PlanOutcome::SoftwareFallback,
            0,
            1,
            FallbackKind::ReadbackRequired,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let manifest = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();

    assert_eq!(manifest.readback_risk_count, 1);
    assert_eq!(
        manifest.items[0].kind,
        ResourceRequirementKind::ReadbackRisk
    );
}

#[test]
fn island_resource_contracts_group_requirements() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    chains.chains[0].graph_pass_index = 5;
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();

    assert_eq!(contracts.contracts.len(), 1);
    assert_eq!(contracts.requirements.len(), 1);
    assert_eq!(contracts.gpu_write_target_count, 1);
    assert_eq!(contracts.contracts[0].graph_pass_index, 5);
    assert!(contracts.contracts[0].submit_precondition_satisfied);
    assert_eq!(contracts.contracts[0].blocker_mask, 0);

    let mut source = Surface::new(4, 4, Format::Rgba8888);
    source.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        source,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();

    assert_eq!(contracts.contracts.len(), 1);
    assert_eq!(contracts.gpu_read_resource_count, 1);
    assert_eq!(contracts.upload_handle_count, 1);
    assert!(!contracts.contracts[0].submit_precondition_satisfied);
    assert_ne!(
        contracts.contracts[0].blocker_mask
            & CommandIslandContractBlocker::MissingUploadHandle.bit(),
        0
    );

    let overflow = islands
        .build_resource_contracts_prepared_limited(&chains, &requirements, 1, 0)
        .unwrap();
    assert_eq!(overflow.contracts.len(), 1);
    assert!(overflow.requirement_overflow);
    assert_ne!(
        overflow.contracts[0].blocker_mask
            & CommandIslandContractBlocker::RequirementCapacityOverflow.bit(),
        0
    );

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Software,
            PlanOutcome::SoftwareFallback,
            0,
            1,
            FallbackKind::ReadbackRequired,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();

    assert!(contracts.contracts.is_empty());
    assert_eq!(contracts.unassigned_requirement_count, 1);
}

#[test]
fn cost_policy_accepts_native_and_excludes_roles() {
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    chains.chains[0].graph_pass_index = 4;
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let policy = CostPolicy::conservative_default();
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();

    assert_eq!(report.decisions.len(), 1);
    assert_eq!(report.accepted_count, 1);
    assert_eq!(report.blocked_count, 0);
    assert!(report.decisions[0].accepted);
    assert_eq!(report.decisions[0].graph_pass_index, 4);
    assert_eq!(report.decisions[0].resource_requirement_count, 1);

    let mut excluded = policy;
    excluded.hardware_candidate = false;
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &excluded)
        .unwrap();
    assert_eq!(report.accepted_count, 0);
    assert_eq!(report.blocked_count, 1);
    assert_eq!(report.role_excluded_count, 1);
    assert_eq!(
        report.decisions[0].primary_reason,
        CostPolicyReason::RoleExcluded
    );

    let report = chains
        .evaluate_cost_policy_prepared_limited(&islands, &readiness, &requirements, &excluded, 0)
        .unwrap();
    assert!(report.decision_overflow);
    assert!(report.decisions.is_empty());
}

#[test]
fn cost_policy_blocks_upload_barrier_readback_and_bridge() {
    let policy = CostPolicy::conservative_default();

    let mut src = Surface::new(4, 4, Format::Rgba8888);
    src.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    assert_eq!(report.accepted_count, 0);
    assert_eq!(report.missing_upload_handle_count, 1);
    assert!(report.decisions[0].needs_upload_handle);

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    list.fill_rect(Rect::new(4, 0, 4, 4), rgba(0, 255, 0, 255), Blend::Replace);
    let mut blocked = command_chain_test_pass(
        RenderPassKind::Native,
        PlanOutcome::NativeHardware,
        1,
        1,
        FallbackKind::None,
    );
    blocked.barrier_count = 1;
    let plan = command_chain_manual_plan(
        vec![
            command_chain_test_pass(
                RenderPassKind::Native,
                PlanOutcome::NativeHardware,
                0,
                1,
                FallbackKind::None,
            ),
            blocked,
        ],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    assert_eq!(report.barrier_required_count, 2);
    assert!(report.decisions[0].needs_barrier);

    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Software,
            PlanOutcome::SoftwareFallback,
            0,
            1,
            FallbackKind::ReadbackRequired,
        )],
        LimitedBackend.caps(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    assert_eq!(report.readback_risk_count, 1);
    assert_eq!(report.not_native_count, 1);

    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    assert_eq!(report.fallback_bridge_required_count, 1);
    assert_eq!(report.cost_fallback_allocation_count, 1);
    assert_eq!(report.cost_fallback_composite_count, 1);
}

#[test]
fn dry_run_encode_contract() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    chains.chains[0].graph_pass_index = 3;
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let rules = list
        .build_capability_rules_prepared(&plan, &target, 3)
        .unwrap();
    let policy = CostPolicy::conservative_default();
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();

    assert_eq!(dry_run.items.len(), 1);
    assert_eq!(dry_run.encoded_count, 1);
    assert_eq!(dry_run.blocked_count, 0);
    assert_eq!(dry_run.items[0].status, DryRunEncodeStatus::Encoded);
    assert_eq!(dry_run.items[0].graph_pass_index, 3);
    assert!(dry_run.items[0].estimated_command_count > 0);

    let mut excluded = policy;
    excluded.hardware_candidate = false;
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &excluded)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    assert_eq!(dry_run.encoded_count, 0);
    assert_eq!(dry_run.skipped_count, 1);
    assert_eq!(dry_run.role_excluded_count, 1);

    let mut src = Surface::new(4, 4, Format::Rgba8888);
    src.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let rules = list
        .build_capability_rules_prepared(&plan, &target, 0)
        .unwrap();
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    assert_eq!(dry_run.encoded_count, 0);
    assert_eq!(dry_run.blocked_count, 1);
    assert_eq!(dry_run.missing_upload_handle_count, 1);
    assert_eq!(dry_run.resource_requirement_blocker_count, 1);

    let dry_run = chains
        .dry_run_encode_prepared_limited(
            &islands,
            &readiness,
            &requirements,
            &rules,
            &policy_report,
            0,
        )
        .unwrap();
    assert!(dry_run.item_overflow);
    assert!(dry_run.items.is_empty());
}

#[derive(Default)]
struct MockAbstractEncodeAdapter {
    begin_count: u32,
    end_count: u32,
    packet_count: u32,
    packet_available: bool,
    command_list_available: bool,
    reject_packets: bool,
    unsupported_packets: bool,
}

impl MockAbstractEncodeAdapter {
    fn available() -> Self {
        Self {
            packet_available: true,
            command_list_available: true,
            ..Self::default()
        }
    }
}

impl AbstractEncodeAdapter for MockAbstractEncodeAdapter {
    fn command_list_available(&self) -> bool {
        self.command_list_available
    }

    fn has_packet(&self) -> bool {
        self.packet_available
    }

    fn segment_begin(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
        self.begin_count += 1;
        AbstractEncodeResult::Continue
    }

    fn packet(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
        _packet_index: u32,
        _packet: &AbstractCommandPacket,
    ) -> AbstractEncodeResult {
        self.packet_count += 1;
        if self.unsupported_packets {
            AbstractEncodeResult::Unsupported
        } else if self.reject_packets {
            AbstractEncodeResult::Reject
        } else {
            AbstractEncodeResult::Continue
        }
    }

    fn segment_end(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
        self.end_count += 1;
        AbstractEncodeResult::Continue
    }
}

#[test]
fn abstract_command_list_manifest() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);
    let plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    chains.chains[0].graph_pass_index = 6;
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();
    let rules = list
        .build_capability_rules_prepared(&plan, &target, 6)
        .unwrap();
    let mut policy = CostPolicy::conservative_default();
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    let manifest = islands
        .build_abstract_command_lists_prepared(&list, &chains, &contracts, &dry_run)
        .unwrap();

    assert_eq!(manifest.lists.len(), 1);
    assert_eq!(manifest.ready_count, 1);
    assert_eq!(manifest.blocked_count, 0);
    assert_eq!(manifest.lists[0].status, AbstractCommandListStatus::Ready);
    assert!(manifest.lists[0].ready_for_future_submit);
    assert_eq!(manifest.lists[0].graph_pass_index, 6);
    assert_eq!(manifest.packets.len(), 2);
    assert_eq!(
        manifest.packets[0].kind,
        AbstractCommandPacketKind::BindTarget
    );
    assert_eq!(manifest.packets[1].kind, AbstractCommandPacketKind::Command);
    assert_eq!(manifest.packets[1].op_index, 0);

    let split_policy = CommandListCapacityPolicy::conservative_default();
    let splits = manifest
        .build_capacity_splits_prepared(&split_policy)
        .unwrap();
    assert_eq!(splits.segments.len(), 1);
    assert_eq!(splits.ready_count, 1);
    assert_eq!(splits.split_count, 0);
    assert!(splits.segments[0].ready_for_future_submit);
    assert_eq!(splits.segments[0].packet_count, 2);
    assert_eq!(splits.segments[0].graph_pass_index, 6);

    let mut adapter = MockAbstractEncodeAdapter::available();
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.items.len(), 1);
    assert_eq!(encode.accepted_count, 1);
    assert_eq!(encode.blocked_count, 0);
    assert_eq!(encode.items[0].status, EncodeAdapterStatus::Accepted);
    assert!(encode.items[0].ready_for_future_submit);
    assert_eq!(encode.items[0].graph_pass_index, 6);
    assert_eq!(encode.items[0].packet_count, 2);
    assert_eq!(encode.ready_for_future_submit_count, 1);
    assert_eq!(adapter.begin_count, 1);
    assert_eq!(adapter.packet_count, 2);
    assert_eq!(adapter.end_count, 1);

    let mut adapter = MockAbstractEncodeAdapter {
        packet_available: false,
        command_list_available: true,
        ..MockAbstractEncodeAdapter::default()
    };
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.blocked_count, 1);
    assert_eq!(encode.missing_callback_count, 1);
    assert_eq!(adapter.packet_count, 0);

    let mut adapter = MockAbstractEncodeAdapter {
        packet_available: true,
        command_list_available: false,
        ..MockAbstractEncodeAdapter::default()
    };
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.blocked_count, 1);
    assert_eq!(encode.command_list_unavailable_count, 1);
    assert_eq!(adapter.packet_count, 0);

    let mut adapter = MockAbstractEncodeAdapter {
        reject_packets: true,
        ..MockAbstractEncodeAdapter::available()
    };
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.blocked_count, 1);
    assert_eq!(encode.adapter_rejected_count, 1);

    let mut adapter = MockAbstractEncodeAdapter {
        unsupported_packets: true,
        ..MockAbstractEncodeAdapter::available()
    };
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.blocked_count, 1);
    assert_eq!(encode.unsupported_packet_count, 1);

    let tight_policy = CommandListCapacityPolicy {
        max_packets: 1,
        ..CommandListCapacityPolicy::conservative_default()
    };
    let splits = manifest
        .build_capacity_splits_prepared(&tight_policy)
        .unwrap();
    assert_eq!(splits.segments.len(), 2);
    assert_eq!(splits.ready_count, 2);
    assert_eq!(splits.split_count, 1);
    assert_eq!(splits.packet_capacity_split_count, 1);
    assert_eq!(splits.segments[1].continuation_index, 1);
    assert!(splits.segments[1].rebind_target_needed);

    let mut adapter = MockAbstractEncodeAdapter::available();
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.accepted_count, 2);
    assert_eq!(encode.continuation_count, 1);
    assert_eq!(encode.rebind_target_count, 1);
    assert_eq!(encode.items[1].continuation_index, 1);
    assert!(encode.items[1].rebind_target_needed);
    assert_eq!(adapter.packet_count, 2);

    let invalid_policy = CommandListCapacityPolicy {
        max_packets: 0,
        ..CommandListCapacityPolicy::conservative_default()
    };
    let splits = manifest
        .build_capacity_splits_prepared(&invalid_policy)
        .unwrap();
    assert_eq!(splits.blocked_count, 1);
    assert_eq!(splits.invalid_policy_count, 1);

    let splits = manifest
        .build_capacity_splits_prepared_limited(&split_policy, 0)
        .unwrap();
    assert!(splits.segment_overflow);
    assert_eq!(splits.segment_capacity_overflow_count, 1);

    policy.hardware_candidate = false;
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    let manifest = islands
        .build_abstract_command_lists_prepared(&list, &chains, &contracts, &dry_run)
        .unwrap();
    assert_eq!(manifest.skipped_count, 1);
    assert_eq!(manifest.role_excluded_count, 1);
    assert_eq!(manifest.ready_for_future_submit_count, 0);
    let splits = manifest
        .build_capacity_splits_prepared(&split_policy)
        .unwrap();
    assert_eq!(splits.skipped_count, 1);
    assert_eq!(splits.source_skipped_count, 1);
    assert_eq!(splits.ready_for_future_submit_count, 0);

    let mut adapter = MockAbstractEncodeAdapter::available();
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.skipped_count, 1);
    assert_eq!(encode.source_skipped_count, 1);
    assert_eq!(encode.accepted_count, 0);
    assert_eq!(adapter.packet_count, 0);

    let mut adapter = MockAbstractEncodeAdapter::available();
    let encode = manifest
        .encode_adapter_prepared_limited(&splits, &mut adapter, 0)
        .unwrap();
    assert!(encode.items.is_empty());
    assert!(encode.report_overflow);
    assert_eq!(encode.report_capacity_overflow_count, 1);

    let manifest = islands
        .build_abstract_command_lists_prepared_limited(&list, &chains, &contracts, &dry_run, 0, 16)
        .unwrap();
    assert!(manifest.list_overflow);
    assert!(manifest.lists.is_empty());

    let manifest = islands
        .build_abstract_command_lists_prepared_limited(&list, &chains, &contracts, &dry_run, 4, 1)
        .unwrap();
    assert!(manifest.packet_overflow);
    assert_eq!(manifest.packets.len(), 1);
    assert_ne!(
        manifest.lists[0].blocker_mask & AbstractCommandListBlocker::PacketCapacityOverflow.bit(),
        0
    );

    let mut source = Surface::new(4, 4, Format::Rgba8888);
    source.set_resource(77, 1);
    let mut list = DisplayList::default();
    list.blit(
        source,
        Rect::new(0, 0, 4, 4),
        Rect::new(0, 0, 4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    )
    .unwrap();
    let chains = list.build_command_chains_prepared(&plan).unwrap();
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();
    let rules = list
        .build_capability_rules_prepared(&plan, &target, 0)
        .unwrap();
    let mut policy = CostPolicy::conservative_default();
    policy.allow_fallback_bridge_dependency = true;
    policy.max_fallback_allocation = 1;
    policy.max_fallback_composite = 1;
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    let manifest = islands
        .build_abstract_command_lists_prepared(&list, &chains, &contracts, &dry_run)
        .unwrap();

    assert_eq!(manifest.blocked_count, 1);
    assert_eq!(manifest.bind_resource_count, 2);
    assert_eq!(manifest.missing_upload_handle_count, 1);
    assert_eq!(manifest.resource_contract_blocker_count, 1);
    let splits = manifest
        .build_capacity_splits_prepared(&split_policy)
        .unwrap();
    assert_eq!(splits.blocked_count, 1);
    assert_eq!(splits.source_blocked_count, 1);
    assert!(!splits.segments[0].ready_for_future_submit);
    let mut adapter = MockAbstractEncodeAdapter::available();
    let encode = manifest
        .encode_adapter_prepared(&splits, &mut adapter)
        .unwrap();
    assert_eq!(encode.blocked_count, 1);
    assert_eq!(encode.source_blocked_count, 1);
    assert_eq!(encode.accepted_count, 0);
    assert_eq!(adapter.packet_count, 0);
}

#[test]
fn fallback_placement_policy_preview() {
    let target = Surface::new(64, 64, Format::Rgba8888);
    let ctx = FallbackContractContext::new();
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
    build_contract_gradient(&mut list, &ctx);
    list.fill_rect(Rect::new(24, 0, 8, 8), rgba(0, 0, 255, 255), Blend::Replace);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let mut chains = list.build_command_chains_prepared(&plan).unwrap();
    for chain in &mut chains.chains {
        chain.graph_pass_index = 5;
    }
    let islands = chains.build_islands_prepared(&plan).unwrap();
    let readiness = chains
        .build_readiness_prepared(&plan, &list, &islands)
        .unwrap();
    let requirements = chains
        .build_resource_requirements_prepared(&plan, &list, &islands, &readiness)
        .unwrap();
    let contracts = islands
        .build_resource_contracts_prepared(&chains, &requirements)
        .unwrap();
    let rules = list
        .build_capability_rules_prepared(&plan, &target, 5)
        .unwrap();
    let mut policy = CostPolicy::conservative_default();
    policy.allow_fallback_bridge_dependency = true;
    policy.max_fallback_allocation = 1;
    policy.max_fallback_composite = 1;
    let policy_report = chains
        .evaluate_cost_policy_prepared(&islands, &readiness, &requirements, &policy)
        .unwrap();
    let dry_run = chains
        .dry_run_encode_prepared(&islands, &readiness, &requirements, &rules, &policy_report)
        .unwrap();
    let abstract_lists = islands
        .build_abstract_command_lists_prepared(&list, &chains, &contracts, &dry_run)
        .unwrap();
    let placements = chains
        .build_fallback_placements_prepared(
            &plan,
            &islands,
            &requirements,
            &contracts,
            &abstract_lists,
        )
        .unwrap();

    assert_eq!(placements.placements.len(), 1);
    assert_eq!(placements.blocked_count, 1);
    assert_eq!(placements.bridgeable_count, 1);
    assert_eq!(placements.pre_renderable_count, 1);
    assert_eq!(placements.preserves_island_count, 1);
    assert_eq!(placements.barrier_required_count, 1);
    assert_eq!(placements.resource_contract_blocker_count, 1);
    assert_eq!(placements.abstract_list_not_ready_count, 1);
    assert_eq!(
        placements.placements[0].kind,
        FallbackPlacementKind::Blocked
    );
    assert_eq!(
        placements.placements[0].fallback,
        FallbackKind::IndependentPrerender
    );
    assert_ne!(placements.placements[0].fallback_surface_index, u32::MAX);
    assert_ne!(placements.placements[0].synthetic_composite_index, u32::MAX);
    assert_eq!(
        placements.placements[0].primary_blocker,
        FallbackPlacementBlocker::BarrierRequired
    );
    assert_ne!(
        placements.placements[0].blocker_mask
            & FallbackPlacementBlocker::AbstractListNotReady.bit(),
        0
    );

    let budget_policy = FallbackWorkspaceBudgetPolicy::conservative_default();
    let budget = placements
        .build_workspace_budget_prepared(&budget_policy)
        .unwrap();
    assert_eq!(budget.items.len(), 1);
    assert_eq!(budget.blocked_count, 1);
    assert_eq!(budget.placement_blocked_count, 1);
    assert_eq!(budget.bridgeable_count, 1);
    assert_eq!(budget.pre_renderable_count, 1);
    assert_eq!(budget.preserves_island_count, 1);
    assert_eq!(
        budget.items[0].status,
        FallbackWorkspaceBudgetStatus::Blocked
    );
    assert_eq!(
        budget.items[0].primary_blocker,
        FallbackWorkspaceBudgetBlocker::PlacementBlocked
    );

    let overflow = chains
        .build_fallback_placements_prepared_limited(
            &plan,
            &islands,
            &requirements,
            &contracts,
            &abstract_lists,
            0,
        )
        .unwrap();
    assert!(overflow.placement_overflow);
    assert!(overflow.placements.is_empty());
    assert_eq!(overflow.placement_capacity_overflow_count, 1);

    let mut manual = FallbackPlacementPlan::new(2);
    manual.placements.push(FallbackPlacement {
        chain_index: 7,
        island_index: 3,
        graph_pass_index: 5,
        first_pass: 1,
        pass_count: 1,
        first_op: 2,
        op_count: 1,
        fallback: FallbackKind::IndependentPrerender,
        fallback_surface_index: 0,
        synthetic_composite_index: 0,
        cache_hint: FallbackCacheHint::ExternalResourceDependent,
        cache_key_stable: true,
        bridgeable: true,
        pre_renderable: true,
        cacheable: true,
        preserves_island: true,
        estimated_temporary_bytes: 128,
        synthetic_composite_count: 1,
        kind: FallbackPlacementKind::BridgedPrerender,
        primary_blocker: FallbackPlacementBlocker::None,
        blocker_mask: 0,
    });
    let fit = manual
        .build_workspace_budget_prepared(&FallbackWorkspaceBudgetPolicy::conservative_default())
        .unwrap();
    assert_eq!(fit.fit_count, 1);
    assert_eq!(fit.cacheable_count, 1);
    assert_eq!(fit.items[0].status, FallbackWorkspaceBudgetStatus::Fit);

    let tight = manual
        .build_workspace_budget_prepared(&FallbackWorkspaceBudgetPolicy {
            max_temporary_bytes: 64,
            max_synthetic_composites: u32::MAX,
        })
        .unwrap();
    assert_eq!(tight.over_budget_count, 1);
    assert_eq!(tight.temporary_bytes_over_budget_count, 1);
    assert_eq!(
        tight.items[0].primary_blocker,
        FallbackWorkspaceBudgetBlocker::TemporaryBytes
    );

    let capacity = manual
        .build_workspace_budget_prepared_limited(
            &FallbackWorkspaceBudgetPolicy::conservative_default(),
            0,
        )
        .unwrap();
    assert!(capacity.report_overflow);
    assert!(capacity.items.is_empty());
    assert_eq!(capacity.report_capacity_overflow_count, 1);
}

#[test]
fn capability_rules_soft_and_backend_blockers() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);

    let plan = list.plan_for_backend(
        &target,
        &TestBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let report = list
        .build_capability_rules_prepared(&plan, &target, 0)
        .unwrap();
    assert_eq!(report.rules.len(), 1);
    assert_eq!(report.native_supported_count, 1);
    assert_eq!(report.soft_supported_count, 1);
    assert_eq!(report.no_blocker_count, 1);
    assert_eq!(report.rules[0].primary_blocker, CapabilityBlocker::None);
    assert!(report.rules[0].native_supported);
    assert!(report.rules[0].soft_supported);

    let mut list = DisplayList::default();
    list.gradient_rect(
        Rect::new(0, 0, 8, 8),
        rgba(0, 0, 0, 255),
        rgba(255, 255, 255, 255),
        true,
        Blend::SrcOver,
    );
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let report = list
        .build_capability_rules_prepared(&plan, &target, 0)
        .unwrap();
    assert_eq!(report.rules.len(), 1);
    assert_eq!(report.op_unsupported_count, 1);
    assert_eq!(report.planned_software_count, 1);
    assert!(!report.rules[0].native_supported);
    assert!(report.rules[0].soft_supported);
    assert_eq!(
        report.rules[0].primary_blocker,
        CapabilityBlocker::OpUnsupported
    );

    let mut list = DisplayList::default();
    list.clip_rect(Rect::new(1, 1, 12, 12));
    list.fill_rect(Rect::new(2, 2, 4, 4), rgba(0, 255, 0, 255), Blend::SrcOver);
    let plan = list.plan_for_backend(
        &target,
        &NoClipBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let report = list
        .build_capability_rules_prepared(&plan, &target, 3)
        .unwrap();
    assert_eq!(report.rules.len(), 2);
    assert_eq!(report.state_command_count, 1);
    assert!(report.state_not_encodable_count >= 2);
    assert_eq!(report.rules[0].graph_pass_index, 3);
    assert!(report.rules[0].state_command);
    assert_eq!(
        report.rules[0].primary_blocker,
        CapabilityBlocker::StateNotEncodable
    );

    let source = Surface::new(4, 4, Format::A8);
    let mut list = DisplayList::default();
    list.blit(
        source,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    )
    .unwrap();
    let plan = list.plan_for_backend(
        &target,
        &RgbaTextureBackend,
        TilePolicy::default(),
        planner_contract_limits(),
    );
    let report = list
        .build_capability_rules_prepared(&plan, &target, 0)
        .unwrap();
    assert_eq!(report.source_format_unsupported_count, 1);
    assert_eq!(
        report.rules[0].primary_blocker,
        CapabilityBlocker::SourceFormatUnsupported
    );
}

#[test]
fn capability_rules_capacity_and_source_overflow() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(Rect::new(0, 0, 4, 4), rgba(255, 0, 0, 255), Blend::Replace);

    let mut plan = command_chain_manual_plan(
        vec![command_chain_test_pass(
            RenderPassKind::Native,
            PlanOutcome::NativeHardware,
            0,
            1,
            FallbackKind::None,
        )],
        LimitedBackend.caps(),
    );
    plan.stats.pass_overflow = true;

    let report = list
        .build_capability_rules_prepared_limited(&plan, &target, 0, 0)
        .unwrap();
    assert!(report.rule_overflow);
    assert!(report.source_pass_overflow);
    assert!(report.rules.is_empty());

    let report = list
        .build_capability_rules_prepared_limited(&plan, &target, 0, 1)
        .unwrap();
    assert_eq!(report.rules.len(), 1);
    assert!(!report.rule_overflow);
    assert!(report.source_pass_overflow);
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

    let err = encode_frame_plan(&mut encoder, &list, &target, &plan).unwrap_err();
    assert_eq!(err.status, FgfxStatus::Unsupported);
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
    assert_eq!(invalid.validate().unwrap_err().status, FgfxStatus::Invalid);
    let mut bad_list = DisplayList::default();
    assert_eq!(
        bad_list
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
            .unwrap_err()
            .status,
        FgfxStatus::Invalid
    );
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
    let colors = vec![255u8, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255];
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
    assert_eq!(
        missing_position.validate().unwrap_err().status,
        FgfxStatus::Invalid
    );
}
