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
                ..FramePlanStats::default()
            },
            fallback_surfaces: Vec::new(),
            synthetic_composites: Vec::new(),
            caps: Caps::default(),
            backend_kind: PlannedBackend::Native,
            planned_surface_state: SurfaceState::empty(),
            cost: CostEstimate::default(),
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
    }

    #[test]
    fn trace_backend_records_frame_graph_plan_once() {
        let mut target = Surface::new(16, 16, Format::Rgba8888);
        let mut list = DisplayList::default();
        list.fill_rect(Rect::new(0, 0, 8, 8), rgba(20, 30, 40, 255), Blend::Replace);
        let pass = FrameGraphPass::new(&mut target, list);
        let graph = FrameGraph::new(vec![pass]);
        let backend = TraceBackend::new(Caps {
            profile_2d: true,
            fill_rect: true,
            command_list: true,
            ..Caps::default()
        });
        let mut graph_plan = graph
            .plan_for_backend_prepared(&backend, TilePolicy::default(), FramePlanLimits::default())
            .unwrap();
        graph_plan.hazards.hazards.push(FrameGraphHazard {
            kind: FrameGraphHazardKind::StaleGeneration,
            pass_index: 0,
            op_index: 0,
            command_kind: 1,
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
        assert_eq!(trace.events.first().unwrap().count, 1);
        assert_eq!(trace.events.last().unwrap().kind, TraceEventKind::FrameEnd);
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
    }
}
