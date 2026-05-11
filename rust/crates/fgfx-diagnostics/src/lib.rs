#![forbid(unsafe_code)]

pub mod trace;

pub use trace::{TraceBackend, TraceEvent, TraceEventKind, TraceLog};

#[cfg(test)]
mod tests {
    use super::*;
    use fgfx_backends::{FrameGraph, FrameGraphHazard, FrameGraphHazardKind, FrameGraphPass};
    use fgfx_core::*;

    fn rgba(r: u8, g: u8, b: u8, a: u8) -> Color {
        Color::rgba(r, g, b, a)
    }

    fn first_event(trace: &TraceLog, kind: TraceEventKind) -> &TraceEvent {
        trace
            .events
            .iter()
            .find(|event| event.kind == kind)
            .unwrap()
    }

    #[test]
    fn trace_backend_records_plan_events() {
        let mut list = DisplayList::default();
        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        list.commands.push(Command::GradientRect {
            rect: Rect::new(8, 0, 8, 8),
            c0: rgba(0, 255, 0, 255),
            c1: rgba(0, 0, 255, 255),
            vertical: false,
            blend: Blend::SrcOver,
        });

        let mut target = Surface::new(32, 32, Format::Rgba8888);
        target.state = SurfaceState::GPU_WRITE | SurfaceState::DIRTY_GPU;
        let backend = TraceBackend::new(Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::all_blends(),
            clear: true,
            fill_rect: true,
            line: true,
            blit: true,
            filter_nearest: true,
            clip: true,
            command_list: true,
            ..Caps::default()
        });
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits {
                dirty_capacity: 8,
                tile_capacity: 32,
                barrier_capacity: 16,
                pass_capacity: 8,
                fallback_surface_capacity: 4,
                composite_capacity: 4,
            },
        );

        let mut trace = TraceLog::new(32);
        backend
            .encode_plan(&list, &target, &plan, &mut trace)
            .unwrap();
        assert_eq!(
            trace.events.first().unwrap().kind,
            TraceEventKind::FrameBegin
        );
        assert_eq!(trace.events.last().unwrap().kind, TraceEventKind::FrameEnd);
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::Caps));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::PassBegin));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::OpEncode));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::FallbackSurface));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::SyntheticComposite));
        let summary = first_event(&trace, TraceEventKind::PlanSummary);
        assert_eq!(summary.count, plan.passes.len() as u32);
        assert_eq!(summary.backend_kind, plan.backend_kind);
        assert_eq!(summary.cost, plan.cost);
        assert_eq!(summary.flags, 0);
    }

    #[test]
    fn trace_backend_records_overflow_and_unsupported_ops() {
        let mut list = DisplayList::default();
        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(255, 0, 0, 255), Blend::Replace);
        let target = Surface::new(32, 32, Format::Rgba8888);
        let plan = FramePlan {
            dirty: Region::new(0),
            tiles: Region::new(0),
            barriers: BarrierPlan::new(0),
            passes: vec![RenderPass {
                kind: RenderPassKind::Unsupported,
                outcome: PlanOutcome::Unsupported,
                first_op: 0,
                op_count: 1,
                bounds: Rect::new(0, 0, 8, 8),
                cost: CostEstimate::default(),
                barrier_first: 0,
                barrier_count: 0,
                fallback: FallbackKind::None,
            }],
            stats: FramePlanStats {
                pass_count: 1,
                unsupported_ops: 1,
                dirty_overflow: true,
                tile_overflow: true,
                barrier_overflow: true,
                pass_overflow: true,
                fallback_surface_overflow: true,
                synthetic_composite_overflow: true,
                ..FramePlanStats::default()
            },
            fallback_surfaces: Vec::new(),
            synthetic_composites: Vec::new(),
            caps: Caps::default(),
            backend_kind: PlannedBackend::Native,
            planned_surface_state: SurfaceState::GPU_WRITE,
            cost: CostEstimate {
                gpu_cycles: 7,
                submit_count: 1,
                ..CostEstimate::default()
            },
            outcomes: PlanOutcomeCounts::default(),
        };

        let backend = TraceBackend::new(Caps::default());
        let mut trace = TraceLog::new(4);
        assert!(backend
            .encode_plan(&list, &target, &plan, &mut trace)
            .is_err());
        assert!(trace.overflow);

        let mut trace = TraceLog::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut trace)
            .unwrap();
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::UnsupportedOp));
        let summary = first_event(&trace, TraceEventKind::PlanSummary);
        assert_eq!(summary.flags, 0x3f);
        assert_eq!(summary.backend_kind, PlannedBackend::Native);
        assert_eq!(summary.cost.gpu_cycles, 7);
    }

    #[test]
    fn trace_backend_records_frame_graph_plan_once() {
        let mut offscreen = Surface::new(16, 16, Format::Rgba8888).with_resource(9, 1);
        let mut final_target = Surface::new(16, 16, Format::Rgba8888);
        let feedback = offscreen.clone();
        let mut offscreen_list = DisplayList::default();
        offscreen_list.fill_rect(Rect::new(0, 0, 8, 8), rgba(20, 30, 40, 255), Blend::Replace);
        let mut final_list = DisplayList::default();
        final_list.commands.push(Command::Blit {
            src: feedback,
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(0, 0, 8, 8),
            filter: Filter::Nearest,
            blend: Blend::Replace,
            alpha_mode: AlphaMode::Straight,
        });
        let graph = FrameGraph::new(vec![
            FrameGraphPass::new(&mut offscreen, offscreen_list),
            FrameGraphPass::new(&mut final_target, final_list),
        ]);
        let backend = TraceBackend::new(Caps {
            profile_2d: true,
            surface_formats: Caps::format_bit(Format::Rgba8888),
            texture_formats: Caps::format_bit(Format::Rgba8888),
            blend_modes: Caps::all_blends(),
            fill_rect: true,
            blit: true,
            filter_nearest: true,
            command_list: true,
            ..Caps::default()
        });
        let mut graph_plan = graph
            .plan_for_backend_prepared(&backend, TilePolicy::default(), FramePlanLimits::default())
            .unwrap();
        graph_plan.hazards.hazards.push(FrameGraphHazard {
            kind: FrameGraphHazardKind::StaleGeneration,
            pass_index: 1,
            op_index: 0,
            command_kind: command_kind_id(&graph.passes[1].list.commands[0]),
            target_pass_index: 0,
            resource_id: 9,
            expected_generation: 2,
            actual_generation: 1,
            anonymous: false,
        });
        let mut trace = TraceLog::new(64);
        backend
            .encode_frame_graph_plan(&graph, &graph_plan, &mut trace)
            .unwrap();

        assert_eq!(
            trace.events.first().unwrap().kind,
            TraceEventKind::FrameBegin
        );
        assert_eq!(trace.events.first().unwrap().count, 2);
        assert_eq!(trace.events.last().unwrap().kind, TraceEventKind::FrameEnd);
        assert_eq!(trace.events.last().unwrap().count, 2);
        assert_eq!(
            trace
                .events
                .iter()
                .filter(|event| event.kind == TraceEventKind::FrameBegin)
                .count(),
            1
        );
        assert_eq!(
            trace
                .events
                .iter()
                .filter(|event| event.kind == TraceEventKind::FrameEnd)
                .count(),
            1
        );
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::PlanSummary));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::PassBegin));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::ResourceAccess));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::ResourceHazard));
        assert!(trace
            .events
            .iter()
            .any(|event| event.kind == TraceEventKind::ResourceTransition));
        let summaries = trace
            .events
            .iter()
            .filter(|event| event.kind == TraceEventKind::PlanSummary)
            .count();
        assert_eq!(summaries, 2);

        let source_access = trace
            .events
            .iter()
            .find(|event| {
                event.kind == TraceEventKind::ResourceAccess
                    && event.pass_index == 1
                    && event.op_index == 0
            })
            .unwrap();
        assert_eq!(source_access.command_kind, 9);
        assert_eq!(source_access.count, 0);
        assert_eq!(source_access.flags, 1);

        let hazard = trace
            .events
            .iter()
            .find(|event| event.kind == TraceEventKind::ResourceHazard)
            .unwrap();
        assert_eq!(hazard.pass_index, 1);
        assert_eq!(hazard.op_index, 0);
        assert_eq!(hazard.command_kind, 9);
        assert_eq!(hazard.count, 0);
        assert_eq!(hazard.flags, 2);

        let transition = trace
            .events
            .iter()
            .find(|event| {
                event.kind == TraceEventKind::ResourceTransition
                    && event.pass_index == 1
                    && event.command_kind > 0
            })
            .unwrap();
        assert_eq!(transition.op_index, 2);
        assert_eq!(transition.count, 0);
        assert_eq!(transition.flags, SurfaceState::GPU_READ.0 << 8);

        let graph_barrier = trace
            .events
            .iter()
            .find(|event| {
                event.kind == TraceEventKind::Barrier
                    && event.pass_index == 1
                    && event.op_index == transition.op_index
            })
            .unwrap();
        assert_eq!(graph_barrier.count, 0);
        assert_eq!(graph_barrier.command_kind, transition.command_kind - 1);
        assert_eq!(graph_barrier.barrier, Some(BarrierOp::OwnershipTransfer));

        let mut trace = TraceLog::new(1);
        let err = backend
            .encode_frame_graph_plan(&graph, &graph_plan, &mut trace)
            .unwrap_err();
        assert_eq!(err.status, FgfxStatus::Overflow);
        assert!(trace.overflow);
    }
}
