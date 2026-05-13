#![forbid(unsafe_code)]
//! FGFX source note / FGFX 源码说明:
//! Rust backend role wiring; roles remain non-submit unless a target is selected.
//! Rust 后端角色接线；未选择真实目标前保持 non-submit。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

pub mod blitter2d;
pub mod nema;
pub mod soft;

pub use blitter2d::{
    Blitter2dBackend, Blitter2dCommand, Blitter2dCommandBuffer, Blitter2dCommandKind,
};
pub use nema::{NemaBackend, NemaCommand, NemaCommandBuffer, NemaCommandKind};
pub use soft::{
    ExecutorStats, FallbackCache, FallbackCacheEntry, FrameGraph, FrameGraphAccessKind,
    FrameGraphBarrierPlan, FrameGraphDependency, FrameGraphDependencyPlan, FrameGraphHazard,
    FrameGraphHazardKind, FrameGraphHazardReport, FrameGraphPass, FrameGraphPassPlan,
    FrameGraphPlan, FrameGraphPlanStats, FrameGraphResourceAccess, FrameGraphResourceTransition,
    FrameGraphSchedulePlan, FrameGraphScheduleStep, FrameGraphStats, FrameTarget, LayerWorkspace,
    PlannedRenderError, SoftBackend,
};

#[cfg(test)]
mod tests {
    use super::*;
    use fgfx_core::*;
    use std::cell::RefCell;
    use std::rc::Rc;

    fn rgba(r: u8, g: u8, b: u8, a: u8) -> Color {
        Color::rgba(r, g, b, a)
    }

    #[test]
    fn blitter2d_encodes_clear_fill_and_same_size_blit() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let backend = Blitter2dBackend::dma2d_like();
        let mut src = Surface::new(8, 8, Format::Rgba8888);
        src.set_resource(77, 1);
        let mut list = DisplayList::default();

        list.clear(rgba(1, 2, 3, 255));
        list.fill_rect(Rect::new(4, 5, 6, 7), rgba(9, 8, 7, 255), Blend::SrcOver);
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(16, 16, 8, 8),
            filter: Filter::Nearest,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Straight,
        });

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = Blitter2dCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == Blitter2dCommandKind::Fill && cmd.op_index == 0));
        let blit = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == Blitter2dCommandKind::Blit)
            .unwrap();
        assert_eq!(blit.src_resource_id, 77);
        assert_eq!(blit.dst_rect, Rect::new(16, 16, 8, 8));
    }

    #[test]
    fn blitter2d_falls_back_for_unsupported_ops_and_reports_overflow() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let backend = Blitter2dBackend::dma2d_like();
        let mut list = DisplayList::default();
        list.commands.push(Command::GradientRect {
            rect: Rect::new(0, 0, 8, 8),
            c0: rgba(0, 0, 0, 255),
            c1: rgba(0, 255, 0, 255),
            vertical: false,
            blend: Blend::SrcOver,
        });
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Software);

        let mut commands = Blitter2dCommandBuffer::new(0);
        assert!(backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .is_err());
        assert!(commands.overflow);
        assert!(commands.commands.is_empty());
    }

    #[test]
    fn nema_encodes_native_command_list() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemaBackend::gfx_like();
        let mut src = Surface::new(8, 8, Format::Rgba8888);
        src.set_resource(77, 1);
        let mut mask = Surface::new(8, 8, Format::A8);
        mask.set_resource(88, 1);
        let mut list = DisplayList::default();
        list.clear(rgba(1, 2, 3, 255));
        list.stroke_rect(
            Rect::new(2, 3, 10, 11),
            2,
            rgba(10, 20, 30, 255),
            Blend::SrcOver,
        );
        list.line(0, 0, 10, 4, rgba(255, 0, 255, 255), Blend::Add);
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(16, 0, 16, 16),
            filter: Filter::Bilinear,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Straight,
        });
        list.commands.push(Command::MaskBlend {
            mask,
            mask_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(24, 24, 8, 8),
            color: rgba(20, 30, 40, 255),
            blend: Blend::SrcOver,
        });

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemaCommandBuffer::new(32);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert_eq!(
            commands.commands.first().unwrap().kind,
            NemaCommandKind::SetTarget
        );
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::StrokeRect));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::Line && cmd.blend == Blend::Add));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::Blit && cmd.src_resource_id == 77));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::MaskBlend && cmd.mask_resource_id == 88));
    }

    #[test]
    fn nema_records_fallback_surface_composite_and_overflow() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let backend = NemaBackend::gfx_like();
        let mut list = DisplayList::default();
        list.clear(rgba(0, 0, 0, 255));
        let plan = FramePlan {
            dirty: Region::new(0),
            tiles: Region::new(0),
            barriers: BarrierPlan {
                ops: vec![BarrierOp::WaitGpu],
                capacity: 1,
                overflow: false,
            },
            passes: vec![RenderPass {
                kind: RenderPassKind::Unsupported,
                outcome: PlanOutcome::Unsupported,
                first_op: 0,
                op_count: 1,
                bounds: Rect::new(0, 0, 32, 32),
                cost: CostEstimate::default(),
                barrier_first: 0,
                barrier_count: 1,
                fallback: FallbackKind::None,
            }],
            fallback_surfaces: vec![FallbackSurface {
                id: 4,
                bounds: Rect::new(2, 2, 8, 8),
                format: Format::Rgba8888,
                stride: 32,
                estimated_bytes: 256,
                producer_pass_index: 0,
                composite_pass_index: 0,
                cache_hint: FallbackCacheHint::StaticCommand,
                cache_key: 123,
                cache_key_stable: true,
                dependent_resource_id: 0,
            }],
            synthetic_composites: vec![SyntheticComposite {
                source_surface_id: 4,
                target_bounds: Rect::new(2, 2, 8, 8),
                blend: Blend::SrcOver,
                insert_after_op: 0,
                eligible_backend: PlannedBackend::Native,
            }],
            caps: Caps::default(),
            backend_kind: PlannedBackend::Native,
            stats: FramePlanStats::default(),
            planned_surface_state: SurfaceState::empty(),
            cost: CostEstimate::default(),
            outcomes: PlanOutcomeCounts::default(),
        };

        let mut commands = NemaCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::FallbackSurface && cmd.surface_id == 4));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemaCommandKind::Composite && cmd.surface_id == 4));

        let mut commands = NemaCommandBuffer::new(1);
        assert!(backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .is_err());
        assert!(commands.overflow);
    }

    #[test]
    fn frame_graph_renders_ordered_feedback_and_updates_stats() {
        let mut offscreen = Surface::new(8, 8, Format::Rgba8888).with_resource(42, 1);
        let mut final_target = Surface::new(16, 16, Format::Rgba8888);
        let feedback: Rc<RefCell<Option<Surface>>> = Rc::new(RefCell::new(None));

        let mut offscreen_list = DisplayList::default();
        offscreen_list.clear(rgba(0, 0, 0, 0));
        offscreen_list.fill_rect(
            Rect::new(0, 0, 8, 8),
            rgba(224, 32, 48, 255),
            Blend::Replace,
        );

        let mut final_list = DisplayList::default();
        final_list.clear(rgba(0, 0, 0, 255));

        let complete_feedback = feedback.clone();
        let prepare_feedback = feedback.clone();
        let pass0 = FrameGraphPass {
            name: Some("offscreen"),
            target: FrameTarget::Surface(&mut offscreen),
            list: offscreen_list,
            layer_workspace: None,
            prepare: None,
            complete: Some(Box::new(move |pass| {
                *complete_feedback.borrow_mut() = Some(pass.target.surface_ref().clone());
                Ok(())
            })),
        };
        let pass1 = FrameGraphPass {
            name: Some("final"),
            target: FrameTarget::Surface(&mut final_target),
            list: final_list,
            layer_workspace: None,
            prepare: Some(Box::new(move |pass| {
                let src = prepare_feedback
                    .borrow()
                    .as_ref()
                    .ok_or_else(|| FgfxError::invalid("missing feedback surface"))?
                    .clone();
                pass.list.commands.push(Command::Blit {
                    src,
                    src_rect: Rect::new(0, 0, 8, 8),
                    dst_rect: Rect::new(4, 4, 8, 8),
                    filter: Filter::Nearest,
                    blend: Blend::Replace,
                    alpha_mode: AlphaMode::Straight,
                });
                Ok(())
            })),
            complete: None,
        };

        let mut graph = FrameGraph::new(vec![pass0, pass1]);
        let stats = SoftBackend.render_frame_graph(&mut graph).unwrap();
        assert_eq!(stats.pass_count, 2);
        assert_eq!(stats.rendered_pass_count, 2);
        assert_eq!(stats.feedback_read_count, 1);
        assert_eq!(stats.generation_sync_count, 1);
        assert_eq!(graph.passes[0].target.surface_ref().generation, 2);
        assert_eq!(
            graph.passes[1].target.surface_ref().pixels
                [5 * 16 * Format::Rgba8888.bytes_per_pixel() + 5 * 4..][..4],
            [224, 32, 48, 255]
        );
    }

    #[test]
    fn frame_graph_rejects_same_pass_feedback() {
        let mut target = Surface::new(8, 8, Format::Rgba8888).with_resource(9, 1);
        let src = target.clone();
        let mut list = DisplayList::default();
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(1, 1, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let pass = FrameGraphPass::new(&mut target, list);
        let mut graph = FrameGraph::new(vec![pass]);
        assert!(graph.validate().is_err());
        assert!(SoftBackend.render_frame_graph(&mut graph).is_err());
        assert_eq!(graph.stats.validation_failure_count, 1);
    }

    #[test]
    fn frame_graph_requires_layer_workspace_and_can_render_with_one() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.clear(rgba(0, 0, 0, 255));
        list.begin_layer(Rect::new(2, 2, 8, 8), 128, Blend::SrcOver)
            .unwrap();
        list.fill_rect(Rect::new(2, 2, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.end_layer().unwrap();

        {
            let pass = FrameGraphPass::new(&mut target, list.clone());
            let mut graph = FrameGraph::new(vec![pass]);
            assert!(graph.validate().is_err());
            assert!(SoftBackend
                .render_frame_graph_planned(
                    &mut graph,
                    &SoftBackend,
                    TilePolicy::default(),
                    FramePlanLimits::default(),
                )
                .is_err());
        }

        let mut workspace = LayerWorkspace::new(16 * 16 * 4);
        let pass = FrameGraphPass::new(&mut target, list).with_layer_workspace(&mut workspace);
        let mut graph = FrameGraph::new(vec![pass]);
        assert!(graph.validate().is_ok());
        let stats = SoftBackend.render_frame_graph(&mut graph).unwrap();
        assert_eq!(stats.rendered_pass_count, 1);
        let plan = SoftBackend
            .render_frame_graph_planned(
                &mut graph,
                &SoftBackend,
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();
        assert_eq!(plan.stats.planned_pass_count, 1);
        assert_eq!(plan.stats.rendered_pass_count, 1);
    }

    #[test]
    fn frame_graph_prepare_can_mutate_pass_list() {
        let mut target = Surface::new(4, 4, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.clear(rgba(0, 0, 0, 255));

        let mut pass = FrameGraphPass::new(&mut target, list);
        pass.prepare = Some(Box::new(|pass| {
            pass.list
                .fill_rect(Rect::new(0, 0, 2, 2), rgba(1, 2, 3, 255), Blend::Replace);
            Ok(())
        }));
        let mut graph = FrameGraph::new(vec![pass]);
        SoftBackend.render_frame_graph(&mut graph).unwrap();
        assert_eq!(
            graph.passes[0].target.surface_ref().pixels[..4],
            [1, 2, 3, 255]
        );
    }

    #[test]
    fn frame_graph_prepared_plan_does_not_run_prepare() {
        let mut target = Surface::new(4, 4, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.clear(rgba(0, 0, 0, 255));
        let prepare_ran = Rc::new(RefCell::new(false));
        let prepare_flag = prepare_ran.clone();

        let mut pass = FrameGraphPass::new(&mut target, list);
        pass.prepare = Some(Box::new(move |pass| {
            *prepare_flag.borrow_mut() = true;
            pass.list
                .fill_rect(Rect::new(0, 0, 2, 2), rgba(1, 2, 3, 255), Blend::Replace);
            Ok(())
        }));
        let graph = FrameGraph::new(vec![pass]);
        let plan = graph
            .plan_for_backend_prepared(
                &SoftBackend,
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();

        assert!(!*prepare_ran.borrow());
        assert_eq!(plan.stats.pass_count, 1);
        assert_eq!(plan.stats.planned_pass_count, 1);
        assert_eq!(plan.passes.len(), 1);
        assert_eq!(graph.passes[0].list.commands.len(), 1);
    }

    #[test]
    fn frame_graph_planned_render_runs_prepare_and_aggregates_plan() {
        let mut offscreen = Surface::new(8, 8, Format::Rgba8888).with_resource(42, 1);
        let mut final_target = Surface::new(16, 16, Format::Rgba8888);
        let feedback: Rc<RefCell<Option<Surface>>> = Rc::new(RefCell::new(None));

        let mut offscreen_list = DisplayList::default();
        offscreen_list.fill_rect(
            Rect::new(0, 0, 8, 8),
            rgba(224, 32, 48, 255),
            Blend::Replace,
        );

        let mut final_list = DisplayList::default();
        final_list.clear(rgba(0, 0, 0, 255));

        let complete_feedback = feedback.clone();
        let prepare_feedback = feedback.clone();
        let pass0 = FrameGraphPass {
            name: Some("offscreen"),
            target: FrameTarget::Surface(&mut offscreen),
            list: offscreen_list,
            layer_workspace: None,
            prepare: None,
            complete: Some(Box::new(move |pass| {
                *complete_feedback.borrow_mut() = Some(pass.target.surface_ref().clone());
                Ok(())
            })),
        };
        let pass1 = FrameGraphPass {
            name: Some("final"),
            target: FrameTarget::Surface(&mut final_target),
            list: final_list,
            layer_workspace: None,
            prepare: Some(Box::new(move |pass| {
                let src = prepare_feedback
                    .borrow()
                    .as_ref()
                    .ok_or_else(|| FgfxError::invalid("missing feedback surface"))?
                    .clone();
                pass.list.commands.push(Command::Blit {
                    src,
                    src_rect: Rect::new(0, 0, 8, 8),
                    dst_rect: Rect::new(4, 4, 8, 8),
                    filter: Filter::Nearest,
                    blend: Blend::Replace,
                    alpha_mode: AlphaMode::Straight,
                });
                Ok(())
            })),
            complete: None,
        };

        let mut graph = FrameGraph::new(vec![pass0, pass1]);
        let plan = SoftBackend
            .render_frame_graph_planned(
                &mut graph,
                &SoftBackend,
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();

        assert_eq!(plan.stats.pass_count, 2);
        assert_eq!(plan.stats.planned_pass_count, 2);
        assert_eq!(plan.stats.rendered_pass_count, 2);
        assert_eq!(plan.stats.feedback_read_count, 1);
        assert_eq!(plan.stats.resource_read_count, 1);
        assert_eq!(plan.stats.resource_write_count, 2);
        assert_eq!(plan.stats.hazard_count, 0);
        assert_eq!(plan.stats.same_pass_feedback_count, 0);
        assert_eq!(plan.stats.future_feedback_count, 0);
        assert_eq!(plan.stats.stale_feedback_count, 0);
        assert_eq!(plan.stats.anonymous_feedback_count, 0);
        assert!(plan
            .hazards
            .accesses
            .iter()
            .any(|access| access.kind == FrameGraphAccessKind::SourceRead
                && access.target_pass_index == Some(0)));
        assert_eq!(plan.stats.generation_sync_count, 1);
        assert_eq!(plan.passes.len(), 2);
        assert_eq!(
            plan.stats.graph_barrier_count,
            plan.graph_barriers.barriers.ops.len() as u32
        );
        assert_eq!(
            plan.stats.resource_transition_count,
            plan.graph_barriers.transitions.len() as u32
        );
        assert_eq!(
            graph.stats.graph_barrier_count,
            plan.stats.graph_barrier_count
        );
        assert_eq!(
            graph.stats.resource_transition_count,
            plan.stats.resource_transition_count
        );
        assert!(!plan.stats.hazard_overflow);
        assert!(!plan.stats.graph_barrier_overflow);
        assert!(plan.stats.cost.cpu_cycles > 0);
        assert!(
            plan.stats.outcomes.software_op + plan.stats.outcomes.software_fallback
                >= plan.stats.planned_pass_count
        );
        assert_eq!(
            graph.passes[1].target.surface_ref().pixels
                [5 * 16 * Format::Rgba8888.bytes_per_pixel() + 5 * 4..][..4],
            [224, 32, 48, 255]
        );
    }

    #[test]
    fn frame_graph_planned_render_rejects_same_pass_feedback() {
        let mut target = Surface::new(8, 8, Format::Rgba8888).with_resource(9, 1);
        let src = target.clone();
        let mut list = DisplayList::default();
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(1, 1, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let pass = FrameGraphPass::new(&mut target, list);
        let mut graph = FrameGraph::new(vec![pass]);
        let err = SoftBackend
            .render_frame_graph_planned(
                &mut graph,
                &SoftBackend,
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap_err();
        assert_eq!(err.status, FgfxStatus::Unsupported);
        assert_eq!(graph.stats.validation_failure_count, 1);
    }

    #[test]
    fn frame_graph_hazard_analysis_rejects_stale_generation() {
        let mut offscreen = Surface::new(4, 4, Format::Rgba8888).with_resource(77, 3);
        let mut final_target = Surface::new(4, 4, Format::Rgba8888);
        let stale_source = Surface::new(4, 4, Format::Rgba8888).with_resource(77, 2);

        let mut pass0_list = DisplayList::default();
        pass0_list.clear(rgba(0, 0, 0, 0));
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: stale_source,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);

        let err = graph.analyze_hazards_prepared().unwrap_err();
        assert_eq!(err.status, FgfxStatus::Unsupported);
    }

    #[test]
    fn frame_graph_hazard_analysis_rejects_future_pass_read() {
        let mut first_target = Surface::new(4, 4, Format::Rgba8888).with_resource(10, 1);
        let mut future_target = Surface::new(4, 4, Format::Rgba8888).with_resource(11, 1);
        let future_source = future_target.clone();

        let mut pass0_list = DisplayList::default();
        pass0_list.commands.push(Command::Blit {
            src: future_source,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });
        let mut pass1_list = DisplayList::default();
        pass1_list.clear(rgba(0, 0, 0, 0));

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut first_target, pass0_list),
            FrameGraphPass::new(&mut future_target, pass1_list),
        ]);

        let err = graph.analyze_hazards_prepared().unwrap_err();
        assert_eq!(err.status, FgfxStatus::Unsupported);
    }

    #[test]
    fn frame_graph_hazard_analysis_tracks_material_texture_feedback() {
        let mut offscreen = Surface::new(4, 4, Format::Rgba8888).with_resource(90, 5);
        let mut final_target = Surface::new(4, 4, Format::Rgba8888);
        let texture = Texture::from_render_target(&offscreen).unwrap();
        let material = Material::new(
            MaterialMode::Textured,
            rgba(255, 255, 255, 255),
            Some(texture),
        );

        let mut pass0_list = DisplayList::default();
        pass0_list.clear(rgba(0, 0, 0, 0));
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::DrawVerticesMaterial {
            primitive: Primitive::Triangles,
            vertices: vec![
                Vertex::new(-0.5, -0.5, 0.0, rgba(255, 255, 255, 255)),
                Vertex::new(0.5, -0.5, 0.0, rgba(255, 255, 255, 255)),
                Vertex::new(0.0, 0.5, 0.0, rgba(255, 255, 255, 255)),
            ],
            indices: Vec::new(),
            material,
            mvp: Transform3d::identity().compose_mvp(),
            state: RenderState3d::default(),
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let report = graph.analyze_hazards_prepared().unwrap();
        assert!(report
            .accesses
            .iter()
            .any(|access| access.kind == FrameGraphAccessKind::SourceRead
                && access.target_pass_index == Some(0)));
        assert!(report.hazards.is_empty());
    }

    #[test]
    fn frame_graph_dependency_plan_records_previous_feedback_and_schedule() {
        let mut offscreen = Surface::new(4, 4, Format::Rgba8888).with_resource(301, 7);
        let mut final_target = Surface::new(4, 4, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.clear(rgba(1, 2, 3, 255));
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: offscreen.clone(),
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let hazards = graph.analyze_hazards_prepared().unwrap();
        let plan = graph.build_dependencies_prepared().unwrap();

        assert_eq!(plan.dependencies.len(), 1);
        let dependency = &plan.dependencies[0];
        assert_eq!(dependency.producer_pass_index, 0);
        assert_eq!(dependency.consumer_pass_index, 1);
        assert_eq!(dependency.resource_id, 301);
        assert_eq!(dependency.generation, 7);
        assert!(!dependency.anonymous);
        assert_eq!(
            dependency.command_kind,
            hazards.accesses[dependency.access_index as usize].command_kind
        );
        assert_eq!(plan.schedule, vec![0, 1]);
        assert!(!plan.dependency_overflow);
        assert!(!plan.schedule_overflow);

        let mut cleared = plan.clone();
        cleared.clear();
        assert!(cleared.dependencies.is_empty());
        assert!(cleared.schedule.is_empty());
    }

    #[test]
    fn frame_graph_dependency_plan_ignores_external_reads() {
        let source = Surface::new(4, 4, Format::Rgba8888).with_resource(401, 1);
        let mut target = Surface::new(4, 4, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Blit {
            src: source,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![FrameGraphPass::new(&mut target, list)]);
        let plan = graph.build_dependencies_prepared().unwrap();

        assert!(plan.dependencies.is_empty());
        assert_eq!(plan.schedule, vec![0]);
    }

    #[test]
    fn frame_graph_dependency_plan_capacity_failures_are_explicit() {
        let mut offscreen = Surface::new(4, 4, Format::Rgba8888).with_resource(501, 1);
        let mut final_target = Surface::new(4, 4, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.clear(rgba(1, 2, 3, 255));
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: offscreen.clone(),
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);

        let err = graph.build_dependencies_prepared_limited(0, 2).unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
        let err = graph.build_dependencies_prepared_limited(1, 1).unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
    }

    #[test]
    fn frame_graph_dependency_plan_rejects_hazardous_graph() {
        let mut target = Surface::new(4, 4, Format::Rgba8888).with_resource(601, 1);
        let source = target.clone();
        let mut list = DisplayList::default();
        list.commands.push(Command::Blit {
            src: source,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![FrameGraphPass::new(&mut target, list)]);
        let err = graph.build_dependencies_prepared().unwrap_err();
        assert_eq!(err.status, FgfxStatus::Unsupported);
    }

    #[test]
    fn frame_graph_schedule_preview_orders_previous_feedback_dependency() {
        let mut offscreen = Surface::new(4, 4, Format::Rgba8888).with_resource(701, 1);
        let mut final_target = Surface::new(4, 4, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.clear(rgba(1, 2, 3, 255));
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: offscreen.clone(),
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let dependencies = graph.build_dependencies_prepared().unwrap();
        let schedule = graph.build_schedule_prepared(&dependencies).unwrap();

        assert_eq!(schedule.steps.len(), 2);
        assert_eq!(schedule.steps[0].pass_index, 0);
        assert_eq!(schedule.steps[0].dependency_count, 0);
        assert_eq!(schedule.steps[1].pass_index, 1);
        assert_eq!(schedule.steps[1].dependency_count, 1);
        assert!(!schedule.dependency_overflow);
        assert!(!schedule.schedule_overflow);
        assert!(!schedule.scratch_overflow);
        assert!(!schedule.cycle_detected);

        let mut cleared = schedule.clone();
        cleared.clear();
        assert!(cleared.steps.is_empty());
    }

    #[test]
    fn frame_graph_schedule_preview_preserves_independent_order() {
        let mut target0 = Surface::new(1, 1, Format::Rgba8888);
        let mut target1 = Surface::new(1, 1, Format::Rgba8888);
        let mut target2 = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut target0, DisplayList::default()),
            FrameGraphPass::new(&mut target1, DisplayList::default()),
            FrameGraphPass::new(&mut target2, DisplayList::default()),
        ]);
        let dependencies = FrameGraphDependencyPlan::new(0, 0);

        let schedule = graph.build_schedule_prepared(&dependencies).unwrap();

        assert_eq!(
            schedule
                .steps
                .iter()
                .map(|step| step.pass_index)
                .collect::<Vec<_>>(),
            vec![0, 1, 2]
        );
        assert!(schedule.steps.iter().all(|step| step.dependency_count == 0));
    }

    #[test]
    fn frame_graph_schedule_preview_tracks_multiple_producers() {
        let mut target0 = Surface::new(1, 1, Format::Rgba8888);
        let mut target1 = Surface::new(1, 1, Format::Rgba8888);
        let mut target2 = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut target0, DisplayList::default()),
            FrameGraphPass::new(&mut target1, DisplayList::default()),
            FrameGraphPass::new(&mut target2, DisplayList::default()),
        ]);
        let mut dependencies = FrameGraphDependencyPlan::new(2, 0);
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index: 0,
            consumer_pass_index: 2,
            access_index: 0,
            command_kind: 0,
            resource_id: 1,
            generation: 1,
            anonymous: false,
        });
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index: 1,
            consumer_pass_index: 2,
            access_index: 1,
            command_kind: 0,
            resource_id: 2,
            generation: 1,
            anonymous: false,
        });

        let schedule = graph.build_schedule_prepared(&dependencies).unwrap();

        assert_eq!(
            schedule
                .steps
                .iter()
                .map(|step| step.pass_index)
                .collect::<Vec<_>>(),
            vec![0, 1, 2]
        );
        assert_eq!(schedule.steps[2].dependency_count, 2);
    }

    #[test]
    fn frame_graph_schedule_preview_ignores_external_reads() {
        let source = Surface::new(4, 4, Format::Rgba8888).with_resource(801, 1);
        let mut target = Surface::new(4, 4, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.commands.push(Command::Blit {
            src: source,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(0, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![FrameGraphPass::new(&mut target, list)]);
        let dependencies = graph.build_dependencies_prepared().unwrap();
        let schedule = graph.build_schedule_prepared(&dependencies).unwrap();

        assert!(dependencies.dependencies.is_empty());
        assert_eq!(schedule.steps.len(), 1);
        assert_eq!(schedule.steps[0].pass_index, 0);
        assert_eq!(schedule.steps[0].dependency_count, 0);
    }

    #[test]
    fn frame_graph_schedule_preview_capacity_failures_are_explicit() {
        let mut target0 = Surface::new(1, 1, Format::Rgba8888);
        let mut target1 = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut target0, DisplayList::default()),
            FrameGraphPass::new(&mut target1, DisplayList::default()),
        ]);
        let dependencies = FrameGraphDependencyPlan::new(0, 0);

        let err = graph
            .build_schedule_prepared_limited(&dependencies, 1, 2)
            .unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
        let err = graph
            .build_schedule_prepared_limited(&dependencies, 2, 1)
            .unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
    }

    #[test]
    fn frame_graph_schedule_preview_propagates_dependency_overflow() {
        let mut target = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![FrameGraphPass::new(
            &mut target,
            DisplayList::default(),
        )]);
        let mut dependencies = FrameGraphDependencyPlan::new(0, 0);
        dependencies.dependency_overflow = true;

        let err = graph.build_schedule_prepared(&dependencies).unwrap_err();

        assert_eq!(err.status, FgfxStatus::Overflow);
    }

    #[test]
    fn frame_graph_schedule_preview_rejects_cycles() {
        let mut target0 = Surface::new(1, 1, Format::Rgba8888);
        let mut target1 = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut target0, DisplayList::default()),
            FrameGraphPass::new(&mut target1, DisplayList::default()),
        ]);
        let mut dependencies = FrameGraphDependencyPlan::new(2, 0);
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index: 0,
            consumer_pass_index: 1,
            access_index: 0,
            command_kind: 0,
            resource_id: 1,
            generation: 1,
            anonymous: false,
        });
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index: 1,
            consumer_pass_index: 0,
            access_index: 1,
            command_kind: 0,
            resource_id: 2,
            generation: 1,
            anonymous: false,
        });

        let err = graph.build_schedule_prepared(&dependencies).unwrap_err();

        assert_eq!(err.status, FgfxStatus::Unsupported);
    }

    #[test]
    fn frame_graph_schedule_preview_rejects_out_of_range_dependency() {
        let mut target = Surface::new(1, 1, Format::Rgba8888);
        let graph = FrameGraph::new(vec![FrameGraphPass::new(
            &mut target,
            DisplayList::default(),
        )]);
        let mut dependencies = FrameGraphDependencyPlan::new(1, 0);
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index: 0,
            consumer_pass_index: 7,
            access_index: 0,
            command_kind: 0,
            resource_id: 1,
            generation: 1,
            anonymous: false,
        });

        let err = graph.build_schedule_prepared(&dependencies).unwrap_err();

        assert_eq!(err.status, FgfxStatus::Invalid);
    }

    #[test]
    fn frame_graph_barriers_flush_cpu_for_native_read() {
        let mut offscreen = Surface::new(8, 8, Format::Rgba8888).with_resource(201, 1);
        let mut final_target = Surface::new(8, 8, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.commands.push(Command::GradientRect {
            rect: Rect::new(0, 0, 8, 8),
            c0: rgba(1, 2, 3, 255),
            c1: rgba(4, 5, 6, 255),
            vertical: false,
            blend: Blend::SrcOver,
        });
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: offscreen.clone(),
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(0, 0, 8, 8),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let plan = graph
            .plan_for_backend_prepared(
                &Blitter2dBackend::dma2d_like(),
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();

        assert!(plan
            .graph_barriers
            .barriers
            .ops
            .contains(&BarrierOp::FlushCpu));
        assert!(plan
            .graph_barriers
            .barriers
            .ops
            .contains(&BarrierOp::OwnershipTransfer));
        assert_eq!(
            plan.stats.graph_barrier_count,
            plan.graph_barriers.barriers.ops.len() as u32
        );
        assert_eq!(
            plan.stats.resource_transition_count,
            plan.graph_barriers.transitions.len() as u32
        );
        let feedback_transition = plan
            .graph_barriers
            .transitions
            .iter()
            .find(|transition| {
                transition.target_pass_index == Some(0) && transition.barrier_count > 0
            })
            .unwrap();
        assert_eq!(feedback_transition.pass_index, 1);
        assert_eq!(feedback_transition.desired_access, SurfaceState::GPU_READ);
        assert_eq!(feedback_transition.barrier_first, 0);
        assert_eq!(feedback_transition.barrier_count, 2);
        assert_eq!(plan.graph_barriers.barriers.ops[0], BarrierOp::FlushCpu);
        assert_eq!(
            plan.graph_barriers.barriers.ops[1],
            BarrierOp::OwnershipTransfer
        );
    }

    #[test]
    fn frame_graph_barriers_wait_for_gpu_write_before_software_read() {
        let mut offscreen = Surface::new(8, 8, Format::Rgba8888).with_resource(202, 1);
        let mut final_target = Surface::new(8, 8, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.fill_rect(Rect::new(0, 0, 8, 8), rgba(8, 9, 10, 255), Blend::Replace);
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::MaskBlend {
            mask: offscreen.clone(),
            mask_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(0, 0, 8, 8),
            color: rgba(200, 10, 20, 255),
            blend: Blend::SrcOver,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let plan = graph
            .plan_for_backend_prepared(
                &Blitter2dBackend::dma2d_like(),
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();

        assert!(plan
            .graph_barriers
            .barriers
            .ops
            .contains(&BarrierOp::WaitGpu));
        assert!(plan
            .graph_barriers
            .barriers
            .ops
            .contains(&BarrierOp::InvalidateCpu));
        assert!(plan
            .graph_barriers
            .barriers
            .ops
            .contains(&BarrierOp::OwnershipTransfer));
    }

    #[test]
    fn frame_graph_barrier_capacity_failure_is_explicit() {
        let mut offscreen = Surface::new(8, 8, Format::Rgba8888).with_resource(203, 1);
        let mut final_target = Surface::new(8, 8, Format::Rgba8888);

        let mut pass0_list = DisplayList::default();
        pass0_list.commands.push(Command::GradientRect {
            rect: Rect::new(0, 0, 8, 8),
            c0: rgba(1, 2, 3, 255),
            c1: rgba(4, 5, 6, 255),
            vertical: false,
            blend: Blend::SrcOver,
        });
        let mut pass1_list = DisplayList::default();
        pass1_list.commands.push(Command::Blit {
            src: offscreen.clone(),
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(0, 0, 8, 8),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });

        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, pass0_list),
            FrameGraphPass::new(&mut final_target, pass1_list),
        ]);
        let graph_plan = graph
            .plan_for_backend_prepared(
                &Blitter2dBackend::dma2d_like(),
                TilePolicy::default(),
                FramePlanLimits::default(),
            )
            .unwrap();
        let err = graph
            .build_barriers_prepared_limited(&graph_plan.passes, 1, 1)
            .unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
    }
}
