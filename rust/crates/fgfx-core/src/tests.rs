use super::*;

struct TestBackend;
struct LimitedBackend;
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
