#![forbid(unsafe_code)]
//! FGFX source note / FGFX 源码说明:
//! Rust backend role wiring; roles remain non-submit unless a target is selected.
//! Rust 后端角色接线；未选择真实目标前保持 non-submit。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

pub mod blitter2d;
pub mod nemap;
pub mod soft;

pub use blitter2d::{
    Blitter2dBackend, Blitter2dCommand, Blitter2dCommandBuffer, Blitter2dCommandKind,
};
pub use nemap::{
    platform_ack_system_interrupt, platform_clear_status, platform_configure_bus_error_mask,
    platform_disable_interrupts, platform_prepare, platform_read_system_interrupt, NemapBackend,
    NemapCommand, NemapCommandBuffer, NemapCommandKind, NemapCommandMemory, NemapCommandStream,
    NemapFeatureFlags, NemapIpProfile, NemapPlatform, NemapRegisterWrite, NullPlatform,
    Stm32Gpu2dIo, Stm32MemoryRange, Stm32Platform,
};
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

    #[derive(Default)]
    struct CaptureNemapPlatform {
        alloc_bytes: usize,
        clean_bytes: usize,
        submit_bus: usize,
        submit_bytes: usize,
        wait_timeout: u32,
        reg_writes: Vec<(u32, u32)>,
    }

    impl NemapPlatform for CaptureNemapPlatform {
        fn reg_read(&mut self, _offset: u32) -> FgfxResult<u32> {
            Ok(0)
        }

        fn reg_write(&mut self, offset: u32, value: u32) -> FgfxResult<()> {
            self.reg_writes.push((offset, value));
            Ok(())
        }

        fn cache_clean(&mut self, ptr: *const u8, len: usize) -> FgfxResult<()> {
            assert!(!ptr.is_null());
            self.clean_bytes = len;
            Ok(())
        }

        fn cmd_alloc(&mut self, bytes: usize) -> FgfxResult<NemapCommandMemory> {
            self.alloc_bytes = bytes;
            Ok(NemapCommandMemory {
                bytes: vec![0; bytes],
                bus_addr: 0x1234_0000,
            })
        }

        fn submit(&mut self, cmd_bus: usize, cmd_bytes: usize) -> FgfxResult<()> {
            self.submit_bus = cmd_bus;
            self.submit_bytes = cmd_bytes;
            Ok(())
        }

        fn wait(&mut self, timeout_ms: u32) -> FgfxResult<()> {
            self.wait_timeout = timeout_ms;
            Ok(())
        }

        fn addr_to_bus(&mut self, ptr: *const u8) -> FgfxResult<usize> {
            assert!(!ptr.is_null());
            Ok(0x5566_0000)
        }
    }

    #[derive(Clone)]
    struct FakeStm32Io {
        regs: [u32; 1024],
        clean_bytes: usize,
        wait_timeout: u32,
        clock_enable_count: u32,
        reset_count: u32,
        last_write_offset: u32,
        last_write_value: u32,
        write_count: u32,
    }

    impl Default for FakeStm32Io {
        fn default() -> Self {
            Self {
                regs: [0; 1024],
                clean_bytes: 0,
                wait_timeout: 0,
                clock_enable_count: 0,
                reset_count: 0,
                last_write_offset: 0,
                last_write_value: 0,
                write_count: 0,
            }
        }
    }

    impl Stm32Gpu2dIo for FakeStm32Io {
        fn reg_read(&mut self, offset: u32) -> FgfxResult<u32> {
            if offset & 3 != 0 || offset as usize / 4 >= self.regs.len() {
                return Err(FgfxError::invalid("bad fake stm32 register offset"));
            }

            Ok(self.regs[offset as usize / 4])
        }

        fn reg_write(&mut self, offset: u32, value: u32) -> FgfxResult<()> {
            if offset & 3 != 0 || offset as usize / 4 >= self.regs.len() {
                return Err(FgfxError::invalid("bad fake stm32 register offset"));
            }

            self.regs[offset as usize / 4] = value;
            self.last_write_offset = offset;
            self.last_write_value = value;
            self.write_count += 1;
            Ok(())
        }

        fn clock_enable(&mut self) -> FgfxResult<()> {
            self.clock_enable_count += 1;
            Ok(())
        }

        fn reset(&mut self) -> FgfxResult<()> {
            self.reset_count += 1;
            Ok(())
        }

        fn cache_clean(&mut self, ptr: *const u8, len: usize) -> FgfxResult<()> {
            assert!(!ptr.is_null());
            self.clean_bytes = len;
            Ok(())
        }

        fn wait(&mut self, timeout_ms: u32) -> FgfxResult<()> {
            self.wait_timeout = timeout_ms;
            Ok(())
        }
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
    fn nemap_encodes_native_command_list() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut src = Surface::new(8, 8, Format::Rgba8888);
        src.set_resource(77, 1);
        let mut mask = Surface::new(4, 4, Format::A8);
        mask.set_resource(88, 1);
        let mut list = DisplayList::default();
        list.clear(rgba(1, 2, 3, 255));
        list.stroke_rect(
            Rect::new(2, 3, 10, 11),
            2,
            rgba(10, 20, 30, 255),
            Blend::SrcOver,
        );
        list.fill_rounded_rect(
            Rect::new(3, 4, 12, 10),
            3,
            rgba(20, 30, 40, 255),
            Blend::SrcOver,
        );
        list.fill_rounded_rect_radii(
            Rect::new(5, 6, 16, 10),
            CornerRadii {
                top_left: 3,
                top_right: 1,
                bottom_right: 2,
                bottom_left: 0,
            },
            rgba(25, 35, 45, 255),
            Blend::SrcOver,
        );
        list.stroke_rounded_rect(
            Rect::new(4, 5, 14, 12),
            4,
            2,
            rgba(30, 40, 50, 255),
            Blend::Add,
        );
        list.fill_ellipse(
            Rect::new(8, 9, 10, 8),
            rgba(40, 50, 60, 255),
            Blend::SrcOver,
        );
        list.stroke_ellipse(
            Rect::new(10, 11, 12, 10),
            2,
            rgba(50, 60, 70, 255),
            Blend::Replace,
        );
        list.line(0, 0, 10, 4, rgba(255, 0, 255, 255), Blend::Add);
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 8, 8),
            dst_rect: Rect::new(16, 0, 8, 8),
            filter: Filter::Bilinear,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Straight,
        });
        list.commands.push(Command::MaskBlend {
            mask,
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(24, 8, 4, 4),
            color: rgba(20, 30, 40, 255),
            blend: Blend::SrcOver,
        });

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(32);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert_eq!(
            commands.commands.first().unwrap().kind,
            NemapCommandKind::SetTarget
        );
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::StrokeRect));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::FillRoundedRect && cmd.radius == 3));
        assert!(commands.commands.iter().any(|cmd| {
            cmd.kind == NemapCommandKind::FillRoundedRectRadii
                && cmd.radii.top_left == 3
                && cmd.radii.top_right == 1
                && cmd.radii.bottom_right == 2
                && cmd.radii.bottom_left == 0
        }));
        assert!(commands.commands.iter().any(|cmd| {
            cmd.kind == NemapCommandKind::StrokeRoundedRect && cmd.radius == 4 && cmd.thickness == 2
        }));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::FillEllipse && cmd.rect.w == 10));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::StrokeEllipse && cmd.thickness == 2));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Line && cmd.blend == Blend::Add));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Blit && cmd.src_resource_id == 77));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::MaskBlend && cmd.mask_resource_id == 88));
    }

    #[test]
    fn nemap_transformed_fill_rect_and_line_subsets() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };
        let line_transform = Transform2d {
            m00: 1 << 16,
            m01: 1 << 15,
            m02: 10 << 16,
            m10: -(1 << 15),
            m11: 1 << 16,
            m12: 20 << 16,
        };

        let mut list = DisplayList::default();
        list.set_transform(transform);
        list.fill_rect(Rect::new(2, 3, 4, 5), rgba(1, 2, 3, 200), Blend::SrcOver);
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let quad = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::FillQuad)
            .unwrap();
        assert_eq!(quad.op_index, 1);
        assert_eq!(quad.rect, Rect::new(2, 3, 4, 5));
        assert_eq!(quad.transform, transform);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut line_list = DisplayList::default();
        line_list.set_transform(line_transform);
        line_list.line(2, 5, 9, 6, rgba(7, 8, 9, 255), Blend::Add);
        let line_plan = line_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(line_plan.stats.native_ops, 1);
        assert_eq!(line_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(&line_list, &target, &line_plan, &mut commands)
            .unwrap();
        let line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Line)
            .unwrap();
        assert_eq!((line.x0, line.y0), (15, 24));
        assert_eq!((line.x1, line.y1), (22, 22));
        assert_eq!(line.blend, Blend::Add);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut styled_list = DisplayList::default();
        styled_list.set_transform(line_transform);
        styled_list
            .line_styled(
                2,
                5,
                9,
                6,
                StrokeStyle::solid(1),
                rgba(7, 8, 9, 255),
                Blend::Add,
            )
            .unwrap();
        let styled_plan = styled_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(styled_plan.stats.native_ops, 1);
        assert_eq!(styled_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(&styled_list, &target, &styled_plan, &mut commands)
            .unwrap();
        let styled_line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!((styled_line.x0, styled_line.y0), (15, 24));
        assert_eq!((styled_line.x1, styled_line.y1), (22, 22));
        assert_eq!(styled_line.style.thickness, 1);
        assert_eq!(styled_line.style.cap, StrokeCap::Butt);
        assert_eq!(styled_line.blend, Blend::Add);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut round_styled_list = DisplayList::default();
        round_styled_list.set_transform(line_transform);
        round_styled_list
            .line_styled(
                2,
                5,
                9,
                6,
                StrokeStyle {
                    thickness: 2,
                    cap: StrokeCap::Round,
                    ..StrokeStyle::solid(2)
                },
                rgba(7, 8, 9, 255),
                Blend::Add,
            )
            .unwrap();
        let round_styled_plan = round_styled_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(round_styled_plan.stats.native_ops, 1);
        assert_eq!(round_styled_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(
                &round_styled_list,
                &target,
                &round_styled_plan,
                &mut commands,
            )
            .unwrap();
        let round_styled_line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!((round_styled_line.x0, round_styled_line.y0), (15, 24));
        assert_eq!((round_styled_line.x1, round_styled_line.y1), (22, 22));
        assert_eq!(round_styled_line.style.thickness, 2);
        assert_eq!(round_styled_line.style.cap, StrokeCap::Round);
        assert_eq!(round_styled_line.blend, Blend::Add);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut dash_style = StrokeStyle {
            thickness: 2,
            cap: StrokeCap::Butt,
            ..StrokeStyle::solid(2)
        };
        dash_style.dash[0] = 2;
        dash_style.dash[1] = 2;
        dash_style.dash_count = 2;
        let mut dashed_styled_list = DisplayList::default();
        dashed_styled_list.set_transform(line_transform);
        dashed_styled_list
            .line_styled(2, 5, 9, 6, dash_style, rgba(7, 8, 9, 255), Blend::Add)
            .unwrap();
        let dashed_styled_plan = dashed_styled_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dashed_styled_plan.stats.native_ops, 1);
        assert_eq!(dashed_styled_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(
                &dashed_styled_list,
                &target,
                &dashed_styled_plan,
                &mut commands,
            )
            .unwrap();
        let dashed_styled_line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!((dashed_styled_line.x0, dashed_styled_line.y0), (15, 24));
        assert_eq!((dashed_styled_line.x1, dashed_styled_line.y1), (22, 22));
        assert_eq!(dashed_styled_line.style.thickness, 2);
        assert_eq!(dashed_styled_line.style.cap, StrokeCap::Butt);
        assert_eq!(dashed_styled_line.style.dash_count, 2);
        assert_eq!(dashed_styled_line.blend, Blend::Add);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut stroke_rect_list = DisplayList::default();
        stroke_rect_list.set_transform(transform);
        stroke_rect_list.stroke_rect(
            Rect::new(2, 3, 10, 12),
            2,
            rgba(1, 2, 3, 200),
            Blend::SrcOver,
        );
        let stroke_rect_plan = stroke_rect_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(stroke_rect_plan.stats.native_ops, 1);
        assert_eq!(stroke_rect_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(&stroke_rect_list, &target, &stroke_rect_plan, &mut commands)
            .unwrap();
        let stroke_rect = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRectTransformed)
            .unwrap();
        assert_eq!(stroke_rect.rect, Rect::new(2, 3, 10, 12));
        assert_eq!(stroke_rect.thickness, 2);
        assert_eq!(stroke_rect.transform, transform);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::StrokeRect));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut rounded_list = DisplayList::default();
        rounded_list.set_transform(transform);
        rounded_list.stroke_rounded_rect(
            Rect::new(2, 3, 10, 12),
            3,
            2,
            rgba(1, 2, 3, 200),
            Blend::SrcOver,
        );
        let rounded_plan = rounded_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(rounded_plan.stats.soft_ops, 1);

        commands.clear();
        backend
            .encode_plan(&rounded_list, &target, &rounded_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::StrokeRoundedRect));
    }

    #[test]
    fn nemap_transformed_blit_uses_affine_path() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };
        let mut src = Surface::new(16, 16, Format::Rgba8888);
        src.set_resource(77, 1);

        let mut list = DisplayList::default();
        list.set_opacity(128);
        list.set_transform(transform);
        list.blit(
            src.clone(),
            Rect::new(0, 0, 8, 8),
            Rect::new(2, 3, 4, 4),
            Filter::Nearest,
            Blend::SrcOver,
            AlphaMode::Straight,
        )
        .unwrap();
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let affine = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::BlitAffine)
            .unwrap();
        assert_eq!(affine.op_index, 2);
        assert_eq!(affine.src_resource_id, 77);
        assert_eq!(affine.src_rect, Rect::new(0, 0, 8, 8));
        assert_eq!(affine.dst_rect, Rect::new(12, 23, 4, 4));
        assert_eq!(affine.transform.m00, 2 << 16);
        assert_eq!(affine.transform.m11, 2 << 16);
        assert_eq!(affine.transform.m02, -(24 << 16));
        assert_eq!(affine.transform.m12, -(46 << 16));
        assert_eq!(affine.opacity, 128);
        assert_eq!(affine.alpha_mode, AlphaMode::Straight);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Blit));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        commands.clear();
        let mut noninvertible = DisplayList::default();
        noninvertible.set_transform(Transform2d {
            m00: 0,
            m01: 0,
            m02: 0,
            m10: 0,
            m11: 0,
            m12: 0,
        });
        noninvertible
            .blit(
                src,
                Rect::new(0, 0, 8, 8),
                Rect::new(2, 3, 4, 4),
                Filter::Nearest,
                Blend::SrcOver,
                AlphaMode::Straight,
            )
            .unwrap();
        let fallback_plan = noninvertible.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        backend
            .encode_plan(&noninvertible, &target, &fallback_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::BlitAffine));
    }

    #[test]
    fn nemap_line_styled_solid_subset_is_native() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut list = DisplayList::default();
        let square = StrokeStyle {
            thickness: 4,
            cap: StrokeCap::Square,
            ..StrokeStyle::solid(4)
        };
        list.line_styled(2, 3, 10, 3, square, rgba(20, 30, 40, 200), Blend::SrcOver)
            .unwrap();

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!(line.style.thickness, 4);
        assert_eq!(line.style.cap, StrokeCap::Square);
        assert_eq!(line.color.a, 200);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut round_list = DisplayList::default();
        round_list
            .line_styled(
                2,
                3,
                10,
                3,
                StrokeStyle {
                    cap: StrokeCap::Round,
                    ..StrokeStyle::solid(4)
                },
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let round_plan = round_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(round_plan.stats.native_ops, 1);
        assert_eq!(round_plan.stats.soft_ops, 0);
        commands.clear();
        backend
            .encode_plan(&round_list, &target, &round_plan, &mut commands)
            .unwrap();
        let round_line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!(round_line.style.thickness, 4);
        assert_eq!(round_line.style.cap, StrokeCap::Round);
        assert_eq!(round_line.color.a, 200);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut dashed = StrokeStyle::solid(4);
        dashed.dash[0] = 2;
        dashed.dash[1] = 2;
        dashed.dash_count = 2;
        let mut dash_list = DisplayList::default();
        dash_list
            .line_styled(2, 3, 10, 3, dashed, rgba(20, 30, 40, 200), Blend::SrcOver)
            .unwrap();
        let dash_plan = dash_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_plan.stats.native_ops, 1);
        assert_eq!(dash_plan.stats.soft_ops, 0);
        commands.clear();
        backend
            .encode_plan(&dash_list, &target, &dash_plan, &mut commands)
            .unwrap();
        let dashed_line = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::LineStyled)
            .unwrap();
        assert_eq!(dashed_line.style.thickness, 4);
        assert_eq!(dashed_line.style.cap, StrokeCap::Butt);
        assert_eq!(dashed_line.style.dash_count, 2);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut dash_square = dashed;
        dash_square.cap = StrokeCap::Square;
        let mut dash_square_list = DisplayList::default();
        dash_square_list
            .line_styled(
                2,
                3,
                10,
                3,
                dash_square,
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let dash_square_plan = dash_square_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_square_plan.stats.soft_ops, 1);

        let mut dash_round = dashed;
        dash_round.cap = StrokeCap::Round;
        let mut dash_round_list = DisplayList::default();
        dash_round_list
            .line_styled(
                2,
                3,
                10,
                3,
                dash_round,
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let dash_round_plan = dash_round_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_round_plan.stats.soft_ops, 1);
    }

    #[test]
    fn nemap_stroke_rect_styled_solid_subset_is_native() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let square_bevel = StrokeStyle {
            thickness: 4,
            cap: StrokeCap::Square,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(4)
        };
        let butt_bevel = StrokeStyle {
            thickness: 2,
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(2)
        };

        let mut list = DisplayList::default();
        list.stroke_rect_styled(
            Rect::new(2, 3, 10, 12),
            square_bevel,
            rgba(20, 30, 40, 200),
            Blend::SrcOver,
        )
        .unwrap();
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let rect = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRectStyled)
            .unwrap();
        assert_eq!(rect.rect, Rect::new(2, 3, 10, 12));
        assert_eq!(rect.style.thickness, 4);
        assert_eq!(rect.style.cap, StrokeCap::Square);
        assert_eq!(rect.style.join, StrokeJoin::Bevel);
        assert_eq!(rect.color.a, 200);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };
        let mut transformed = DisplayList::default();
        transformed.set_transform(transform);
        transformed
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                butt_bevel,
                rgba(20, 30, 40, 200),
                Blend::Add,
            )
            .unwrap();
        let transformed_plan = transformed.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(transformed_plan.stats.native_ops, 1);
        assert_eq!(transformed_plan.stats.soft_ops, 0);

        commands.clear();
        backend
            .encode_plan(&transformed, &target, &transformed_plan, &mut commands)
            .unwrap();
        let transformed_rect = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRectStyled)
            .unwrap();
        assert_eq!(transformed_rect.transform, transform);
        assert_eq!(transformed_rect.blend, Blend::Add);

        let mut round = DisplayList::default();
        round
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                StrokeStyle {
                    cap: StrokeCap::Round,
                    join: StrokeJoin::Bevel,
                    ..StrokeStyle::solid(4)
                },
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let round_plan = round.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(round_plan.stats.soft_ops, 1);

        let mut miter = DisplayList::default();
        miter
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                StrokeStyle {
                    join: StrokeJoin::Miter,
                    ..StrokeStyle::solid(4)
                },
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let miter_plan = miter.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(miter_plan.stats.soft_ops, 1);

        let mut dashed_style = butt_bevel;
        dashed_style.dash[0] = 2;
        dashed_style.dash[1] = 2;
        dashed_style.dash_count = 2;
        let mut dash = DisplayList::default();
        dash.stroke_rect_styled(
            Rect::new(2, 3, 10, 12),
            dashed_style,
            rgba(20, 30, 40, 200),
            Blend::SrcOver,
        )
        .unwrap();
        let dash_plan = dash.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_plan.stats.native_ops, 1);
        assert_eq!(dash_plan.stats.soft_ops, 0);
        commands.clear();
        backend
            .encode_plan(&dash, &target, &dash_plan, &mut commands)
            .unwrap();
        let dashed_rect = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRectStyled)
            .unwrap();
        assert_eq!(dashed_rect.style.dash_count, 2);
        assert_eq!(dashed_rect.style.cap, StrokeCap::Butt);

        let mut transformed_dash = DisplayList::default();
        transformed_dash.set_transform(transform);
        transformed_dash
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                dashed_style,
                rgba(20, 30, 40, 200),
                Blend::Add,
            )
            .unwrap();
        let transformed_dash_plan = transformed_dash.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(transformed_dash_plan.stats.native_ops, 1);
        assert_eq!(transformed_dash_plan.stats.soft_ops, 0);
        commands.clear();
        backend
            .encode_plan(
                &transformed_dash,
                &target,
                &transformed_dash_plan,
                &mut commands,
            )
            .unwrap();
        let transformed_dashed_rect = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRectStyled)
            .unwrap();
        assert_eq!(transformed_dashed_rect.style.dash_count, 2);
        assert_eq!(transformed_dashed_rect.transform, transform);
        assert_eq!(transformed_dashed_rect.blend, Blend::Add);

        let mut dashed_square = dashed_style;
        dashed_square.cap = StrokeCap::Square;
        let mut dash_square = DisplayList::default();
        dash_square
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                dashed_square,
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let dash_square_plan = dash_square.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_square_plan.stats.soft_ops, 1);

        let mut dashed_round = dashed_style;
        dashed_round.cap = StrokeCap::Round;
        let mut dash_round = DisplayList::default();
        dash_round
            .stroke_rect_styled(
                Rect::new(2, 3, 10, 12),
                dashed_round,
                rgba(20, 30, 40, 200),
                Blend::SrcOver,
            )
            .unwrap();
        let dash_round_plan = dash_round.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(dash_round_plan.stats.soft_ops, 1);
    }

    #[test]
    fn nemap_transformed_mask_blend_uses_composed_texture_matrix() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };
        let mut mask = Surface::new(8, 8, Format::A8);
        mask.set_resource(88, 1);

        let mut list = DisplayList::default();
        list.set_transform(transform);
        list.set_opacity(128);
        list.commands.push(Command::MaskBlend {
            mask: mask.clone(),
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(2, 3, 4, 4),
            color: rgba(20, 40, 60, 220),
            blend: Blend::SrcOver,
        });
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let mask_cmd = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::MaskBlend)
            .unwrap();
        assert_eq!(mask_cmd.op_index, 2);
        assert_eq!(mask_cmd.mask_resource_id, 88);
        assert_eq!(mask_cmd.src_rect, Rect::new(0, 0, 4, 4));
        assert_eq!(mask_cmd.dst_rect, Rect::new(12, 23, 4, 4));
        assert_eq!(mask_cmd.transform.m00, 1 << 16);
        assert_eq!(mask_cmd.transform.m11, 1 << 16);
        assert_eq!(mask_cmd.transform.m02, -(12 << 16));
        assert_eq!(mask_cmd.transform.m12, -(23 << 16));
        assert_eq!(mask_cmd.color.a, 110);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        commands.clear();
        let mut noninvertible = DisplayList::default();
        noninvertible.set_transform(Transform2d {
            m00: 0,
            m01: 0,
            m02: 0,
            m10: 0,
            m11: 0,
            m12: 0,
        });
        noninvertible.commands.push(Command::MaskBlend {
            mask: mask.clone(),
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(2, 3, 4, 4),
            color: rgba(20, 40, 60, 220),
            blend: Blend::SrcOver,
        });
        let fallback_plan = noninvertible.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        backend
            .encode_plan(&noninvertible, &target, &fallback_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::MaskBlend));

        commands.clear();
        let mut rgba_mask = Surface::new(8, 8, Format::Rgba8888);
        rgba_mask.set_resource(89, 1);
        let mut invalid_mask = DisplayList::default();
        invalid_mask.commands.push(Command::MaskBlend {
            mask: rgba_mask,
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(2, 3, 4, 4),
            color: rgba(20, 40, 60, 220),
            blend: Blend::SrcOver,
        });
        let invalid_plan = invalid_mask.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        backend
            .encode_plan(&invalid_mask, &target, &invalid_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::MaskBlend));
    }

    #[test]
    fn nemap_transformed_gradient_uses_quad_path() {
        let target = Surface::new(64, 64, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };

        let mut list = DisplayList::default();
        list.set_transform(transform);
        list.set_opacity(128);
        list.gradient_rect(
            Rect::new(2, 3, 6, 4),
            rgba(10, 20, 30, 200),
            rgba(40, 50, 60, 100),
            false,
            Blend::SrcOver,
        );
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let gradient = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::GradientQuad)
            .unwrap();
        assert_eq!(gradient.op_index, 2);
        assert_eq!(gradient.rect, Rect::new(2, 3, 6, 4));
        assert_eq!(gradient.transform, transform);
        assert_eq!(gradient.c0, rgba(10, 20, 30, 100));
        assert_eq!(gradient.c1, rgba(40, 50, 60, 50));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Gradient));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        commands.clear();
        let mut identity = DisplayList::default();
        identity.gradient_rect(
            Rect::new(2, 3, 6, 4),
            rgba(10, 20, 30, 40),
            rgba(20, 30, 40, 50),
            false,
            Blend::SrcOver,
        );
        let identity_plan = identity.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        backend
            .encode_plan(&identity, &target, &identity_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Gradient));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::GradientQuad));

        commands.clear();
        let mut noninvertible = DisplayList::default();
        noninvertible.set_transform(Transform2d {
            m00: 0,
            m01: 0,
            m02: 0,
            m10: 0,
            m11: 0,
            m12: 0,
        });
        noninvertible.gradient_rect(
            Rect::new(2, 3, 6, 4),
            rgba(10, 20, 30, 40),
            rgba(20, 30, 40, 50),
            false,
            Blend::SrcOver,
        );
        let fallback_plan = noninvertible.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        backend
            .encode_plan(&noninvertible, &target, &fallback_plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::GradientQuad));
    }

    #[test]
    fn nemap_applies_opacity_to_color_paths_only() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut mask = Surface::new(4, 4, Format::A8);
        mask.set_resource(88, 1);
        let mut list = DisplayList::default();
        list.set_opacity(128);
        list.fill_rect(Rect::new(0, 0, 4, 4), rgba(10, 20, 30, 200), Blend::SrcOver);
        list.gradient_rect(
            Rect::new(4, 0, 4, 4),
            rgba(10, 20, 30, 200),
            rgba(40, 50, 60, 100),
            true,
            Blend::Add,
        );
        list.commands.push(Command::MaskBlend {
            mask,
            mask_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(8, 0, 4, 4),
            color: rgba(20, 40, 60, 220),
            blend: Blend::SrcOver,
        });

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 3);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();

        let fill = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Fill && cmd.op_index == 1)
            .unwrap();
        assert_eq!(fill.color, rgba(10, 20, 30, 100));

        let gradient = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Gradient)
            .unwrap();
        assert_eq!(gradient.c0, rgba(5, 10, 15, 100));
        assert_eq!(gradient.c1, rgba(20, 25, 30, 50));

        let mask = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::MaskBlend)
            .unwrap();
        assert_eq!(mask.color, rgba(20, 40, 60, 110));
    }

    #[test]
    fn nemap_restores_opacity_state_and_encodes_texture_opacity() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut src = Surface::new(4, 4, Format::Rgba8888);
        src.set_resource(77, 1);
        let mut list = DisplayList::default();
        list.set_opacity(128);
        list.push_state().unwrap();
        list.set_opacity(64);
        list.fill_rect(Rect::new(0, 0, 4, 4), rgba(1, 2, 3, 200), Blend::SrcOver);
        list.pop_state().unwrap();
        list.fill_rect(Rect::new(4, 0, 4, 4), rgba(1, 2, 3, 200), Blend::SrcOver);
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(8, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Straight,
        });

        assert!(backend.caps().opacity);
        assert!(backend.caps().texture_opacity);
        assert!(!backend.caps().transform_2d);

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 3);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();

        let first_fill = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Fill && cmd.op_index == 3)
            .unwrap();
        let second_fill = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Fill && cmd.op_index == 5)
            .unwrap();
        assert_eq!(first_fill.color.a, 50);
        assert_eq!(second_fill.color.a, 100);
        let blit = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Blit)
            .unwrap();
        assert_eq!(blit.opacity, 128);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
    }

    #[test]
    fn nemap_texture_opacity_affine_and_premultiplied_are_native() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut src = Surface::new(4, 4, Format::Rgba8888);
        src.set_resource(77, 1);
        let transform = Transform2d::identity();
        let mut list = DisplayList::default();
        list.set_opacity(96);
        list.commands.push(Command::BlitAffine {
            src: src.clone(),
            src_rect: Rect::new(0, 0, 4, 4),
            dst_bounds: Rect::new(0, 0, 8, 8),
            dst_to_src: transform,
            filter: Filter::Bilinear,
            blend: Blend::Add,
            alpha_mode: AlphaMode::Straight,
        });
        list.commands.push(Command::Blit {
            src,
            src_rect: Rect::new(0, 0, 4, 4),
            dst_rect: Rect::new(8, 0, 4, 4),
            filter: Filter::Nearest,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Premultiplied,
        });

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.native_ops, 2);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(16);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();

        let affine = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::BlitAffine)
            .unwrap();
        assert_eq!(affine.opacity, 96);
        assert_eq!(affine.alpha_mode, AlphaMode::Straight);
        let blit = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::Blit)
            .unwrap();
        assert_eq!(blit.opacity, 96);
        assert_eq!(blit.alpha_mode, AlphaMode::Premultiplied);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
    }

    #[test]
    fn nemap_keeps_per_corner_rounded_stroke_on_fallback_path() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let mut list = DisplayList::default();
        list.stroke_rounded_rect_radii(
            Rect::new(4, 5, 14, 12),
            CornerRadii {
                top_left: 3,
                top_right: 1,
                bottom_right: 2,
                bottom_left: 0,
            },
            StrokeStyle::solid(2),
            rgba(30, 40, 50, 255),
            Blend::Add,
        )
        .unwrap();

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Software);

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::StrokeRoundedRect));
    }

    #[test]
    fn nemap_stroke_rounded_rect_radii_solid_subset_is_native() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let solid = StrokeStyle {
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(2)
        };
        let mut list = DisplayList::default();
        list.stroke_rounded_rect_radii(
            Rect::new(4, 5, 14, 12),
            CornerRadii {
                top_left: 3,
                top_right: 1,
                bottom_right: 2,
                bottom_left: 0,
            },
            solid,
            rgba(30, 40, 50, 255),
            Blend::Add,
        )
        .unwrap();

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let cmd = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRoundedRectRadii)
            .unwrap();
        assert_eq!(cmd.radii.top_left, 3);
        assert_eq!(cmd.radii.top_right, 1);
        assert_eq!(cmd.style.thickness, 2);
        assert_eq!(cmd.style.cap, StrokeCap::Butt);
        assert_eq!(cmd.style.join, StrokeJoin::Bevel);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let dashed = StrokeStyle {
            dash: [3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
            dash_count: 2,
            ..solid
        };
        let mut dashed_radii_list = DisplayList::default();
        dashed_radii_list
            .stroke_rounded_rect_radii(
                Rect::new(4, 5, 14, 12),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                dashed,
                rgba(30, 40, 50, 255),
                Blend::Add,
            )
            .unwrap();
        let plan = dashed_radii_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&dashed_radii_list, &target, &plan, &mut commands)
            .unwrap();
        let cmd = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeRoundedRectRadii)
            .unwrap();
        assert_eq!(cmd.style.dash_count, 2);
        assert_eq!(cmd.style.dash[0], 3);
        assert_eq!(cmd.style.dash[1], 2);
        assert_eq!(cmd.style.cap, StrokeCap::Butt);
        assert_eq!(cmd.style.join, StrokeJoin::Bevel);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        let mut dashed_list = DisplayList::default();
        dashed_list
            .stroke_ellipse_styled(
                Rect::new(4, 5, 18, 12),
                dashed,
                rgba(30, 40, 50, 255),
                Blend::Add,
            )
            .unwrap();
        let plan = dashed_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&dashed_list, &target, &plan, &mut commands)
            .unwrap();
        let cmd = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeEllipseStyled)
            .unwrap();
        assert_eq!(cmd.style.dash_count, 2);
        assert_eq!(cmd.style.cap, StrokeCap::Butt);
        assert_eq!(cmd.style.join, StrokeJoin::Bevel);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        for style in [
            StrokeStyle {
                join: StrokeJoin::Miter,
                ..solid
            },
            StrokeStyle {
                cap: StrokeCap::Round,
                ..solid
            },
            StrokeStyle {
                cap: StrokeCap::Square,
                dash: [3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
                dash_count: 2,
                ..solid
            },
        ] {
            let mut fallback = DisplayList::default();
            fallback
                .stroke_rounded_rect_radii(
                    Rect::new(4, 5, 14, 12),
                    CornerRadii {
                        top_left: 3,
                        top_right: 1,
                        bottom_right: 2,
                        bottom_left: 0,
                    },
                    style,
                    rgba(30, 40, 50, 255),
                    Blend::Add,
                )
                .unwrap();
            let plan = fallback.plan_for_backend(
                &target,
                &backend,
                Default::default(),
                FramePlanLimits::default(),
            );
            assert_eq!(plan.stats.soft_ops, 1);
        }

        let mut transformed = DisplayList::default();
        transformed.set_transform(Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 2 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 3 << 16,
        });
        transformed
            .stroke_rounded_rect_radii(
                Rect::new(4, 5, 14, 12),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                dashed,
                rgba(30, 40, 50, 255),
                Blend::Add,
            )
            .unwrap();
        let plan = transformed.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.soft_ops, 1);
    }

    #[test]
    fn nemap_stroke_ellipse_styled_solid_subset_is_native() {
        let target = Surface::new(48, 48, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
        let solid = StrokeStyle {
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(3)
        };
        let mut list = DisplayList::default();
        list.stroke_ellipse_styled(
            Rect::new(4, 5, 18, 12),
            solid,
            rgba(30, 40, 50, 255),
            Blend::Add,
        )
        .unwrap();

        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.passes[0].kind, RenderPassKind::Native);
        assert_eq!(plan.stats.native_ops, 1);
        assert_eq!(plan.stats.soft_ops, 0);

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        let cmd = commands
            .commands
            .iter()
            .find(|cmd| cmd.kind == NemapCommandKind::StrokeEllipseStyled)
            .unwrap();
        assert_eq!(cmd.style.thickness, 3);
        assert_eq!(cmd.style.cap, StrokeCap::Butt);
        assert_eq!(cmd.style.join, StrokeJoin::Bevel);
        assert!(!commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::SoftwareHandoff));

        for style in [
            StrokeStyle {
                join: StrokeJoin::Miter,
                ..solid
            },
            StrokeStyle {
                cap: StrokeCap::Round,
                ..solid
            },
            StrokeStyle {
                cap: StrokeCap::Square,
                ..solid
            },
            StrokeStyle {
                cap: StrokeCap::Square,
                dash: [3, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
                dash_count: 2,
                ..solid
            },
        ] {
            let mut fallback = DisplayList::default();
            fallback
                .stroke_ellipse_styled(
                    Rect::new(4, 5, 18, 12),
                    style,
                    rgba(30, 40, 50, 255),
                    Blend::Add,
                )
                .unwrap();
            let plan = fallback.plan_for_backend(
                &target,
                &backend,
                Default::default(),
                FramePlanLimits::default(),
            );
            assert_eq!(plan.stats.soft_ops, 1);
        }

        let mut transformed = DisplayList::default();
        transformed.set_transform(Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 2 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 3 << 16,
        });
        transformed
            .stroke_ellipse_styled(
                Rect::new(4, 5, 18, 12),
                solid,
                rgba(30, 40, 50, 255),
                Blend::Add,
            )
            .unwrap();
        let plan = transformed.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        assert_eq!(plan.stats.soft_ops, 1);
    }

    #[test]
    fn nemap_records_fallback_surface_composite_and_overflow() {
        let target = Surface::new(32, 32, Format::Rgba8888);
        let backend = NemapBackend::gfx_like();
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

        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::FallbackSurface && cmd.surface_id == 4));
        assert!(commands
            .commands
            .iter()
            .any(|cmd| cmd.kind == NemapCommandKind::Composite && cmd.surface_id == 4));

        let mut commands = NemapCommandBuffer::new(1);
        assert!(backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .is_err());
        assert!(commands.overflow);
    }

    #[test]
    fn nemap_profiles_capture_stm32_gpu2d_differences() {
        let h7rs = NemapIpProfile::stm32h7rs();
        let u5 = NemapIpProfile::stm32u5();
        let n6 = NemapIpProfile::stm32n6();

        assert_eq!(h7rs.name, "fgfx-nemap-stm32h7rs");
        assert_eq!(u5.name, "fgfx-nemap-stm32u5");
        assert_eq!(n6.name, "fgfx-nemap-stm32n6");
        assert!(h7rs.feature_flags.contains(NemapFeatureFlags::GP_FLAGS));
        assert!(!u5.feature_flags.contains(NemapFeatureFlags::GP_FLAGS));
        assert!(n6.feature_flags.contains(NemapFeatureFlags::GP_FLAGS));
        assert_eq!(h7rs.command_alignment, 16);
        assert_eq!(h7rs.cache_line_size, 32);

        let backend = NemapBackend::stm32h7rs();
        assert_eq!(backend.name(), "fgfx-nemap-stm32h7rs");
        assert_eq!(backend.profile(), Some(h7rs));
        assert!(backend.caps().command_list);
        assert!(backend.caps().fill_rect);
        assert!(backend.caps().fill_rect_transform);
        assert!(!backend.caps().transform_2d);
        assert!(backend.caps().stroke_rect);
        assert!(backend.caps().stroke_rect_transform);
        assert!(backend.caps().rounded_rect);
        assert!(backend.caps().corner_radii);
        assert!(backend.caps().rounded_rect_radii_stroke);
        assert!(backend.caps().rounded_rect_radii_dash_stroke);
        assert!(backend.caps().line_stroke_style);
        assert!(backend.caps().line_dash_stroke);
        assert!(backend.caps().rect_stroke_style);
        assert!(backend.caps().rect_dash_stroke);
        assert!(!backend.caps().stroke_style);
        assert!(!backend.caps().dash_stroke);
        assert!(backend.caps().ellipse);
        assert!(backend.caps().ellipse_stroke_style);
        assert!(backend.caps().ellipse_dash_stroke);
        assert!(backend.caps().line);
        assert!(backend.caps().line_transform);
        assert!(backend.caps().blit);
        assert!(backend.caps().blit_scale);
        assert!(backend.caps().blit_affine);
        assert!(backend.caps().blit_transform);
        assert!(backend.caps().mask);
        assert!(backend.caps().mask_transform);
        assert!(backend.caps().gradient);
        assert!(backend.caps().gradient_transform);
        assert!(backend.caps().supports_surface_format(Format::Rgb565));
        assert!(backend.caps().supports_texture_format(Format::A8));

        let mut platform = NullPlatform;
        assert_eq!(platform.reg_read(0x1ec).unwrap(), 0);
        platform.reg_write(0x0f0, 0x12345678).unwrap();
    }

    #[test]
    fn nemap_platform_control_helpers_match_init_and_error_registers() {
        let io = FakeStm32Io::default();
        let mut platform = Stm32Platform::new(io);
        platform.io.regs[nemap::regs::REG_CMDSTATUS as usize / 4] = 0xffff_ffff;
        platform.io.regs[nemap::regs::REG_STATUS as usize / 4] = 0xffff_ffff;
        platform.io.regs[nemap::regs::REG_INTERRUPT as usize / 4] = 0xffff_ffff;

        nemap::platform_prepare(&mut platform).unwrap();
        assert_eq!(platform.io.clock_enable_count, 1);
        assert_eq!(platform.io.reset_count, 1);
        assert_eq!(platform.io.regs[nemap::regs::REG_CMDSTATUS as usize / 4], 0);
        assert_eq!(platform.io.regs[nemap::regs::REG_STATUS as usize / 4], 0);
        assert_eq!(platform.io.regs[nemap::regs::REG_INTERRUPT as usize / 4], 0);

        nemap::platform_configure_bus_error_mask(&mut platform, nemap::regs::BUSERROR_MASK_ALL)
            .unwrap();
        assert_eq!(
            platform.io.regs[nemap::regs::REG_BUSERROR_MASK as usize / 4],
            nemap::regs::BUSERROR_MASK_ALL
        );
        assert!(nemap::platform_configure_bus_error_mask(&mut platform, 0x80).is_err());

        platform.io.regs[nemap::regs::REG_SYS_INTERRUPT as usize / 4] = 0x24;
        assert_eq!(
            nemap::platform_read_system_interrupt(&mut platform).unwrap(),
            0x24
        );
        assert_eq!(
            nemap::platform_ack_system_interrupt(&mut platform).unwrap(),
            0x24
        );
        assert_eq!(
            platform.io.last_write_offset,
            nemap::regs::REG_SYS_INTERRUPT
        );
        assert_eq!(platform.io.last_write_value, 0x24);

        platform.io.clock_enable_count = 0;
        platform.io.reset_count = 0;
        platform.io.regs[nemap::regs::REG_CMDSTATUS as usize / 4] = 0xffff_ffff;
        platform.io.regs[nemap::regs::REG_STATUS as usize / 4] = 0xffff_ffff;
        platform.io.regs[nemap::regs::REG_INTERRUPT as usize / 4] = 0xffff_ffff;
        platform.io.regs[nemap::regs::REG_BUSERROR_MASK as usize / 4] = 0;
        nemap::platform_submit_preflight(&mut platform, Some(NemapIpProfile::stm32h7rs())).unwrap();
        assert_eq!(platform.io.clock_enable_count, 0);
        assert_eq!(platform.io.reset_count, 0);
        assert_eq!(platform.io.regs[nemap::regs::REG_CMDSTATUS as usize / 4], 0);
        assert_eq!(platform.io.regs[nemap::regs::REG_STATUS as usize / 4], 0);
        assert_eq!(platform.io.regs[nemap::regs::REG_INTERRUPT as usize / 4], 0);
        assert_eq!(
            platform.io.regs[nemap::regs::REG_BUSERROR_MASK as usize / 4],
            nemap::regs::BUSERROR_MASK_ALL
        );
    }

    #[test]
    fn nemap_stm32_platform_glue_submits_command_memory() {
        let mut io = FakeStm32Io::default();
        io.regs[nemap::regs::REG_IDREG as usize / 4] = 0x4e45_4d41;
        io.regs[nemap::regs::REG_CONFIG as usize / 4] = 0x0102_0304;
        io.regs[nemap::regs::REG_CONFIGH as usize / 4] = 0x0506_0708;

        let pixels = [0u8; 64];
        let range = Stm32MemoryRange::new(pixels.as_ptr() as usize, 0x2400_0000, pixels.len());
        let mut platform = Stm32Platform::new(io)
            .with_memory_ranges(vec![range])
            .with_command_memory(128, 0x3400_0000);

        assert_eq!(
            platform.addr_to_bus(pixels[4..].as_ptr()).unwrap(),
            0x2400_0004
        );

        let observed = platform.probe_profile(NemapIpProfile::stm32h7rs()).unwrap();
        assert_eq!(observed.name, "fgfx-nemap-stm32h7rs");
        assert_eq!(observed.observed_idreg, 0x4e45_4d41);
        assert_eq!(observed.config, 0x0102_0304);
        assert_eq!(observed.configh, 0x0506_0708);
        assert!(!observed.feature_flags.contains(NemapFeatureFlags::GP_FLAGS));
        platform.io.regs[nemap::regs::REG_CONFIGH as usize / 4] = nemap::regs::CONFIGH_GP_FLAGS;
        let observed = platform.probe_profile(NemapIpProfile::stm32u5()).unwrap();
        assert_eq!(observed.name, "fgfx-nemap-stm32u5");
        assert!(observed.feature_flags.contains(NemapFeatureFlags::GP_FLAGS));

        let mut stream = NemapCommandStream::new(2);
        stream.set_clid(7).unwrap();
        stream.request_completion_interrupt().unwrap();
        stream.submit(&mut platform, true, 55).unwrap();

        let words: Vec<u32> = platform
            .command_bytes()
            .chunks_exact(4)
            .map(|chunk| u32::from_le_bytes(chunk.try_into().unwrap()))
            .collect();
        assert_eq!(
            words,
            vec![nemap::regs::REG_CLID, 7, nemap::regs::REG_INTERRUPT, 1]
        );
        assert_eq!(
            platform.io.regs[nemap::regs::REG_CMDADDR as usize / 4],
            0x3400_0000
        );
        assert_eq!(platform.io.regs[nemap::regs::REG_CMDSIZE as usize / 4], 4);
        assert_eq!(platform.io.clean_bytes, 16);
        assert_eq!(platform.io.wait_timeout, 55);
    }

    #[test]
    fn nemap_stm32_platform_ring_submit_matches_command_ring_flow() {
        let io = FakeStm32Io::default();
        let mut platform = Stm32Platform::new(io)
            .with_command_memory(128, 0x3400_0000)
            .with_ring_memory(128, 0x3800_0000);

        platform.init_ring().unwrap();
        let ring = platform.ring_words();
        assert_eq!(ring[28], nemap::regs::HOLDCMD | nemap::regs::REG_CMDADDR);
        assert_eq!(ring[29], 0x3800_0000);
        assert_eq!(ring[30], nemap::regs::HOLDCMD | nemap::regs::REG_CMDSIZE);
        assert_eq!(ring[31], 128);
        assert_eq!(platform.io.regs[nemap::regs::REG_CLID as usize / 4], 0);
        assert_eq!(
            platform.io.regs[nemap::regs::REG_CMDRINGSTOP as usize / 4],
            0x3800_0000 | nemap::regs::RINGSTOP_NOTRIGGER | nemap::regs::RINGSTOP_ENABLE
        );
        assert_eq!(
            platform.io.regs[nemap::regs::REG_CMDADDR as usize / 4],
            0x3800_0000
        );
        assert_eq!(platform.io.regs[nemap::regs::REG_CMDSIZE as usize / 4], 128);

        let mut stream = NemapCommandStream::new(2);
        stream.set_clid(7).unwrap();
        stream.request_completion_interrupt().unwrap();
        stream.submit(&mut platform, false, 0).unwrap();

        let ring = platform.ring_words();
        assert_eq!(ring[0], nemap::regs::REG_CMDADDR);
        assert_eq!(ring[1], 0x3400_0000);
        assert_eq!(ring[2], nemap::regs::REG_CMDSIZE | nemap::regs::CL_PUSH);
        assert_eq!(ring[3], 16);
        assert_eq!(
            platform.io.regs[nemap::regs::REG_CMDRINGSTOP as usize / 4],
            0x3800_0010 | nemap::regs::RINGSTOP_ENABLE
        );
        assert_eq!(
            platform.io.regs[nemap::regs::REG_CMDADDR as usize / 4],
            0x3800_0000
        );
    }

    #[test]
    fn nemap_backend_submit_plan_bridges_encoder_stream_and_platform() {
        let target = Surface::new(32, 24, Format::Rgba8888);
        let backend = NemapBackend::stm32h7rs();
        let mut list = DisplayList::default();
        list.fill_rect(Rect::new(2, 3, 4, 5), rgba(1, 2, 3, 4), Blend::SrcOver);
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        let mut stream = NemapCommandStream::new(64);
        let mut platform = CaptureNemapPlatform::default();

        backend
            .submit_plan(
                &mut platform,
                &list,
                &target,
                &plan,
                &mut commands,
                &mut stream,
                true,
                88,
            )
            .unwrap();

        assert_eq!(commands.commands.len(), 3);
        assert_eq!(commands.commands[0].kind, NemapCommandKind::SetTarget);
        assert_eq!(commands.commands[1].kind, NemapCommandKind::SetClip);
        assert_eq!(commands.commands[2].kind, NemapCommandKind::Fill);
        assert_eq!(stream.writes.len(), 35);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[0].value, nemap::regs::PRELOAD_ADDR - 7);
        assert_eq!(
            stream.writes[24].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[24].value, nemap::regs::BL_SRC);
        assert_eq!(stream.writes[25].reg, nemap::regs::REG_TEX0_BASE);
        assert_eq!(stream.writes[28].reg, nemap::regs::REG_CLIPMIN);
        assert_eq!(
            stream.writes[30].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[34].reg, 0xff00_0100);
        assert_eq!(platform.submit_bus, 0x1234_0000);
        assert_eq!(platform.submit_bytes, platform.alloc_bytes);
        assert_eq!(platform.wait_timeout, 88);
        assert!(platform
            .reg_writes
            .contains(&(nemap::regs::REG_CMDSTATUS, 0)));
        assert!(platform.reg_writes.contains(&(nemap::regs::REG_STATUS, 0)));
        assert!(platform
            .reg_writes
            .contains(&(nemap::regs::REG_INTERRUPT, 0)));
        assert!(platform.reg_writes.contains(&(
            nemap::regs::REG_BUSERROR_MASK,
            nemap::regs::BUSERROR_MASK_ALL
        )));
    }

    #[test]
    fn nemap_command_stream_records_register_pairs() {
        let mut stream = NemapCommandStream::new(512);
        let target = Surface::new(320, 240, Format::Rgba8888);

        assert_eq!(nemap::regs::pack_xy(3, 4), 0x0004_0003);
        assert_eq!(nemap::regs::pack_rgba(rgba(1, 2, 3, 4)), 0x0403_0201);
        assert_eq!(nemap::regs::pack_resxy(320, 240), 0x00f0_0140);
        let fstride =
            nemap::regs::pack_fstride(nemap::regs::FORMAT_RGBA8888, nemap::regs::FILTER_PS, 1280);
        assert_eq!(fstride, 0x0100_0500);
        assert_eq!(
            nemap::regs::format_from_fgfx(Format::Rgba8888).unwrap(),
            nemap::regs::FORMAT_RGBA8888
        );
        assert_eq!(
            nemap::regs::format_from_fgfx(Format::Argb8888).unwrap(),
            nemap::regs::FORMAT_ARGB8888
        );
        assert_eq!(
            nemap::regs::format_from_fgfx(Format::Rgb565).unwrap(),
            nemap::regs::FORMAT_RGB565
        );
        assert_eq!(
            nemap::regs::format_from_fgfx(Format::A8).unwrap(),
            nemap::regs::FORMAT_A8
        );
        assert_eq!(
            nemap::regs::filter_from_fgfx(Filter::Nearest),
            nemap::regs::FILTER_PS
        );
        assert_eq!(
            nemap::regs::filter_from_fgfx(Filter::Bilinear),
            nemap::regs::FILTER_BL
        );
        assert_eq!(
            nemap::regs::blend_from_fgfx(Blend::Replace).unwrap(),
            nemap::regs::BL_SRC
        );
        assert_eq!(
            nemap::regs::blend_from_fgfx(Blend::SrcOver).unwrap(),
            nemap::regs::BL_SRC_OVER
        );
        assert_eq!(
            nemap::regs::blend_from_fgfx(Blend::Add).unwrap(),
            nemap::regs::BL_ADD
        );
        assert_eq!(
            nemap::regs::mask_blend_from_fgfx(Blend::SrcOver).unwrap(),
            nemap::regs::BL_SIMPLE
        );

        stream
            .write_hold(nemap::regs::REG_DRAW_CMD_NOHOLD, 0x55)
            .unwrap();
        assert_eq!(stream.writes[0].reg, 0xff00_0100);
        assert_eq!(stream.writes[0].offset(), nemap::regs::REG_DRAW_CMD_NOHOLD);
        assert!(stream.writes[0].has_hold());

        stream.clear();
        stream.set_clip(Rect::new(2, 3, 4, 5)).unwrap();
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_CLIPMIN);
        assert_eq!(stream.writes[0].value, 0x0003_0002);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_CLIPMAX);
        assert_eq!(stream.writes[1].value, 0x0008_0006);

        stream.set_clip2(Rect::new(10, 11, 2, 3)).unwrap();
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_CLIPMIN1);
        assert_eq!(stream.writes[2].value, 0x000b_000a);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_CLIPMAX1);
        assert_eq!(stream.writes[3].value, 0x000e_000c);

        stream.set_clid(42).unwrap();
        stream.request_completion_interrupt().unwrap();
        let bytes = stream.to_le_bytes().unwrap();
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_CLID);
        assert_eq!(stream.writes[4].value, 42);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_INTERRUPT);
        assert_eq!(stream.writes[5].value, nemap::regs::INTERRUPT_CL_COMPLETE);
        assert_eq!(bytes.len(), stream.writes.len() * 8);
        assert_eq!(&bytes[0..4], &stream.writes[0].reg.to_le_bytes());
        assert_eq!(&bytes[4..8], &stream.writes[0].value.to_le_bytes());

        let mut platform = CaptureNemapPlatform::default();
        stream.submit(&mut platform, true, 77).unwrap();
        assert_eq!(platform.alloc_bytes, bytes.len());
        assert_eq!(platform.clean_bytes, bytes.len());
        assert_eq!(platform.submit_bus, 0x1234_0000);
        assert_eq!(platform.submit_bytes, bytes.len());
        assert_eq!(platform.wait_timeout, 77);

        stream.clear();
        stream
            .bind_target(0x0000_0001_1234_5678usize, &target)
            .unwrap();
        assert_eq!(stream.writes.len(), 4);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_TEX0_BASE);
        assert_eq!(stream.writes[0].value, 0x1234_5678);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_TEX0_FSTRIDE);
        assert_eq!(stream.writes[1].value, 0x0100_0500);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_TEX0_RESXY);
        assert_eq!(stream.writes[2].value, 0x00f0_0140);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_TEX0_BASE_H);
        assert_eq!(stream.writes[3].value, 1);

        stream.clear();
        stream.set_tex_color(rgba(5, 6, 7, 8)).unwrap();
        stream.set_const_color(2, rgba(9, 10, 11, 12)).unwrap();
        stream.matmul_bypass(true).unwrap();
        stream.set_frag_ptr(0x1234_5678).unwrap();
        assert_eq!(stream.writes.len(), 4);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_TEX1_COLOR);
        assert_eq!(stream.writes[0].value, 0x0807_0605);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_C2);
        assert_eq!(stream.writes[1].value, 0x0c0b_0a09);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MATMULT);
        assert_eq!(stream.writes[2].value, nemap::regs::MATMULT_BYPASS);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_CODEPTR);
        assert_eq!(stream.writes[3].value, 0x1234_5678);
        assert!(stream.set_const_color(4, rgba(1, 1, 1, 1)).is_err());

        stream.clear();
        stream
            .load_frag_shader(&[0x1111_1111, 0x2222_2222, 0x3333_3333, 0x4444_4444], 7)
            .unwrap();
        assert_eq!(stream.writes.len(), 5);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[0].value, 7);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_IMEM_DATA_LOW);
        assert_eq!(stream.writes[1].value, 0x1111_1111);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[2].value, 0x2222_2222);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_IMEM_DATA_LOW);
        assert_eq!(stream.writes[3].value, 0x3333_3333);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[4].value, 0x4444_4444);
        assert!(stream.load_frag_shader(&[0x1111_1111], 0).is_err());

        stream.clear();
        stream.bootstrap_pipeline().unwrap();
        assert_eq!(stream.writes.len(), 25);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[0].value, nemap::regs::PRELOAD_ADDR - 7);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_IMEM_DATA_LOW);
        assert_eq!(stream.writes[1].value, 0);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[2].value, 0);
        assert_eq!(stream.writes[18].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[18].value, nemap::regs::PRELOAD_ADDR - 1);
        assert_eq!(stream.writes[21].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[21].value, nemap::regs::PRELOAD_ADDR);
        assert_eq!(stream.writes[22].reg, nemap::regs::REG_IMEM_DATA_LOW);
        assert_eq!(stream.writes[22].value, 0x0800_0002);
        assert_eq!(stream.writes[23].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[23].value, 0x8000_0009);
        assert_eq!(
            stream.writes[24].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[24].value, nemap::regs::BL_SRC);

        stream.clear();
        stream
            .fill_rect_basic(Rect::new(2, 3, 4, 5), rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert_eq!(stream.writes.len(), 5);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[1].value, 0x0403_0201);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0003_0002);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_ENDXY);
        assert_eq!(stream.writes[3].value, 0x0008_0006);
        assert_eq!(stream.writes[4].reg, 0xff00_0100);
        assert_eq!(stream.writes[4].value, nemap::regs::DRAW_BOX);

        let transform = Transform2d {
            m00: 1 << 16,
            m01: 0,
            m02: 10 << 16,
            m10: 0,
            m11: 1 << 16,
            m12: 20 << 16,
        };
        stream.clear();
        stream
            .fill_rect_transformed_basic(
                Rect::new(2, 3, 4, 5),
                transform,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 11);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[1].value, 0x0403_0201);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x000c_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_PT0_Y);
        assert_eq!(stream.writes[3].value, 0x0017_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0010_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_DRAW_PT1_Y);
        assert_eq!(stream.writes[5].value, 0x0017_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_DRAW_PT2_X);
        assert_eq!(stream.writes[6].value, 0x0010_0000);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_PT2_Y);
        assert_eq!(stream.writes[7].value, 0x001c_0000);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_DRAW_PT3_X);
        assert_eq!(stream.writes[8].value, 0x000c_0000);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_DRAW_PT3_Y);
        assert_eq!(stream.writes[9].value, 0x001c_0000);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .stroke_rect_basic(Rect::new(2, 3, 10, 12), 2, rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert_eq!(stream.writes.len(), 20);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0003_0002);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_ENDXY);
        assert_eq!(stream.writes[3].value, 0x0005_000c);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[7].value, 0x000d_0002);
        assert_eq!(stream.writes[12].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[12].value, 0x0005_0002);
        assert_eq!(stream.writes[17].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[17].value, 0x0005_000a);
        assert_eq!(stream.writes[19].reg, 0xff00_0100);

        stream.clear();
        stream
            .stroke_rect_transformed_basic(
                Rect::new(2, 3, 10, 12),
                2,
                transform,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 44);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x000c_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_PT0_Y);
        assert_eq!(stream.writes[3].value, 0x0017_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0016_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_DRAW_PT1_Y);
        assert_eq!(stream.writes[5].value, 0x0017_0000);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes[43].reg, 0xff00_0100);
        assert_eq!(stream.writes[43].value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .fill_rounded_rect_basic(Rect::new(2, 3, 6, 4), 2, rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert_eq!(stream.writes.len(), 14);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0003_0003);
        assert_eq!(stream.writes[13].reg, 0xff00_0100);
        assert_eq!(stream.writes[13].value, nemap::regs::DRAW_LINE);

        stream.clear();
        stream
            .fill_rounded_rect_radii_basic(
                Rect::new(2, 3, 8, 6),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 14);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0003_0003);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        stream.clear();
        stream
            .stroke_rounded_rect_radii_basic(
                Rect::new(2, 3, 8, 6),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                StrokeStyle {
                    cap: StrokeCap::Butt,
                    join: StrokeJoin::Bevel,
                    ..StrokeStyle::solid(1)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 14);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0003_0003);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        let mut dashed_radii = StrokeStyle {
            thickness: 2,
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(2)
        };
        dashed_radii.dash[0] = 3;
        dashed_radii.dash[1] = 2;
        dashed_radii.dash_count = 2;
        stream.clear();
        stream
            .stroke_rounded_rect_radii_basic(
                Rect::new(2, 3, 12, 8),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                dashed_radii,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 22);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_QUAD);

        let mut dashed_radii_phase = dashed_radii;
        dashed_radii_phase.dash_phase = 1;
        stream.clear();
        stream
            .stroke_rounded_rect_radii_basic(
                Rect::new(2, 3, 12, 8),
                CornerRadii {
                    top_left: 3,
                    top_right: 1,
                    bottom_right: 2,
                    bottom_left: 0,
                },
                dashed_radii_phase,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 22);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .stroke_ellipse_basic(Rect::new(2, 3, 6, 4), 1, rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert!(stream.writes.len() > 14);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        stream.clear();
        stream
            .stroke_ellipse_styled_basic(
                Rect::new(2, 3, 6, 4),
                StrokeStyle {
                    thickness: 1,
                    cap: StrokeCap::Butt,
                    join: StrokeJoin::Bevel,
                    ..StrokeStyle::solid(1)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 14);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        let mut dashed_ellipse = StrokeStyle {
            thickness: 2,
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(2)
        };
        dashed_ellipse.dash[0] = 3;
        dashed_ellipse.dash[1] = 2;
        dashed_ellipse.dash_count = 2;
        stream.clear();
        stream
            .stroke_ellipse_styled_basic(
                Rect::new(2, 3, 12, 8),
                dashed_ellipse,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 22);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_QUAD);

        dashed_ellipse.dash_phase = 1;
        stream.clear();
        stream
            .stroke_ellipse_styled_basic(
                Rect::new(2, 3, 12, 8),
                dashed_ellipse,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() > 22);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .line_basic(1, 2, 9, 10, rgba(1, 2, 3, 4), Blend::Add)
            .unwrap();
        assert_eq!(stream.writes.len(), 5);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_ADD);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[1].value, 0x0403_0201);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[2].value, 0x0002_0001);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_ENDXY);
        assert_eq!(stream.writes[3].value, 0x000a_0009);
        assert_eq!(stream.writes[4].reg, 0xff00_0100);
        assert_eq!(stream.writes[4].value, nemap::regs::DRAW_LINE);

        stream.clear();
        stream
            .line_styled_basic(
                2,
                3,
                10,
                3,
                StrokeStyle {
                    thickness: 4,
                    cap: StrokeCap::Square,
                    ..StrokeStyle::solid(4)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 11);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[1].value, 0x0403_0201);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0000_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_PT0_Y);
        assert_eq!(stream.writes[3].value, 0x0005_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x000c_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_DRAW_PT1_Y);
        assert_eq!(stream.writes[5].value, 0x0005_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_DRAW_PT2_X);
        assert_eq!(stream.writes[6].value, 0x000c_0000);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_PT2_Y);
        assert_eq!(stream.writes[7].value, 0x0001_0000);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_DRAW_PT3_X);
        assert_eq!(stream.writes[8].value, 0x0000_0000);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_DRAW_PT3_Y);
        assert_eq!(stream.writes[9].value, 0x0001_0000);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .line_styled_basic(
                2,
                3,
                10,
                3,
                StrokeStyle {
                    thickness: 4,
                    cap: StrokeCap::Round,
                    ..StrokeStyle::solid(4)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 39);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(
            stream.writes[11].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(
            stream.writes[25].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        stream.clear();
        stream
            .line_styled_basic(
                2,
                3,
                2,
                3,
                StrokeStyle {
                    thickness: 4,
                    cap: StrokeCap::Round,
                    ..StrokeStyle::solid(4)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 14);
        assert_eq!(stream.writes.last().unwrap().reg, 0xff00_0100);
        assert_eq!(stream.writes.last().unwrap().value, nemap::regs::DRAW_LINE);

        let mut dashed = StrokeStyle {
            thickness: 4,
            cap: StrokeCap::Butt,
            ..StrokeStyle::solid(4)
        };
        dashed.dash[0] = 3;
        dashed.dash[1] = 2;
        dashed.dash_count = 2;
        stream.clear();
        stream
            .line_styled_basic(2, 3, 12, 3, dashed, rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert_eq!(stream.writes.len(), 22);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0002_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0005_0000);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[13].value, 0x0007_0000);
        assert_eq!(stream.writes[15].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[15].value, 0x000a_0000);
        assert_eq!(stream.writes[21].reg, 0xff00_0100);
        assert_eq!(stream.writes[21].value, nemap::regs::DRAW_QUAD);

        dashed.dash_phase = 1;
        stream.clear();
        stream
            .line_styled_basic(2, 3, 12, 3, dashed, rgba(1, 2, 3, 4), Blend::SrcOver)
            .unwrap();
        assert_eq!(stream.writes.len(), 33);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0002_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0004_0000);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[13].value, 0x0006_0000);
        assert_eq!(stream.writes[15].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[15].value, 0x0009_0000);
        assert_eq!(stream.writes[24].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[24].value, 0x000b_0000);
        assert_eq!(stream.writes[26].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[26].value, 0x000c_0000);
        assert_eq!(stream.writes[32].reg, 0xff00_0100);
        assert_eq!(stream.writes[32].value, nemap::regs::DRAW_QUAD);

        stream.clear();
        stream
            .stroke_rect_styled_basic(
                Rect::new(2, 3, 8, 4),
                Transform2d::identity(),
                StrokeStyle {
                    thickness: 2,
                    cap: StrokeCap::Butt,
                    join: StrokeJoin::Bevel,
                    ..StrokeStyle::solid(2)
                },
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 44);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[0].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_DRAW_COLOR);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0002_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_DRAW_PT0_Y);
        assert_eq!(stream.writes[3].value, 0x0004_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x000a_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_DRAW_PT1_Y);
        assert_eq!(stream.writes[5].value, 0x0004_0000);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(
            stream.writes[11].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[43].reg, 0xff00_0100);
        assert_eq!(stream.writes[43].value, nemap::regs::DRAW_QUAD);

        let mut dashed_rect = StrokeStyle {
            thickness: 2,
            cap: StrokeCap::Butt,
            join: StrokeJoin::Bevel,
            ..StrokeStyle::solid(2)
        };
        dashed_rect.dash[0] = 3;
        dashed_rect.dash[1] = 2;
        dashed_rect.dash_count = 2;
        stream.clear();
        stream
            .stroke_rect_styled_basic(
                Rect::new(2, 3, 8, 4),
                Transform2d::identity(),
                dashed_rect,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 66);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0002_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0005_0000);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[13].value, 0x0007_0000);
        assert_eq!(stream.writes[15].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[15].value, 0x000a_0000);
        assert_eq!(stream.writes[32].reg, 0xff00_0100);
        assert_eq!(stream.writes[32].value, nemap::regs::DRAW_QUAD);
        assert_eq!(stream.writes[65].reg, 0xff00_0100);
        assert_eq!(stream.writes[65].value, nemap::regs::DRAW_QUAD);

        dashed_rect.dash_phase = 1;
        stream.clear();
        stream
            .stroke_rect_styled_basic(
                Rect::new(2, 3, 8, 4),
                Transform2d::identity(),
                dashed_rect,
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert!(stream.writes.len() >= 11);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[2].value, 0x0002_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_DRAW_PT1_X);
        assert_eq!(stream.writes[4].value, 0x0004_0000);

        stream.clear();
        stream
            .blit_basic(
                Rect::new(1, 2, 4, 5),
                Rect::new(7, 11, 4, 5),
                Blend::SrcOver,
                AlphaMode::Straight,
                255,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 10);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[0].value, 0xc110_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[1].value, 0xc0c0_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[2].value, 0x3f80_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_MM01);
        assert_eq!(stream.writes[3].value, 0);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_MM10);
        assert_eq!(stream.writes[4].value, 0);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_MM11);
        assert_eq!(stream.writes[5].value, 0x3f80_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[6].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[7].value, 0x000b_0007);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_DRAW_ENDXY);
        assert_eq!(stream.writes[8].value, 0x0010_000b);
        assert_eq!(stream.writes[9].reg, 0xff00_0100);
        assert_eq!(stream.writes[9].value, nemap::regs::DRAW_BOX);

        stream.clear();
        stream
            .blit_basic(
                Rect::new(2, 4, 8, 6),
                Rect::new(10, 20, 16, 12),
                Blend::Replace,
                AlphaMode::Straight,
                255,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 10);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[0].value, 0xc0c0_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[1].value, 0xc040_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[2].value, 0x3f00_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_MM01);
        assert_eq!(stream.writes[3].value, 0);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_MM10);
        assert_eq!(stream.writes[4].value, 0);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_MM11);
        assert_eq!(stream.writes[5].value, 0x3f00_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[6].value, nemap::regs::BL_SRC);

        stream.clear();
        stream
            .blit_affine_basic(
                Transform2d {
                    m00: 65_536,
                    m01: 32_768,
                    m02: 131_072,
                    m10: -32_768,
                    m11: 65_536,
                    m12: -196_608,
                },
                Rect::new(3, 4, 9, 10),
                Blend::Add,
                AlphaMode::Straight,
                255,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 10);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[0].value, 0xc040_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[1].value, 0x4000_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[2].value, 0x3f80_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_MM01);
        assert_eq!(stream.writes[3].value, 0x3f00_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_MM10);
        assert_eq!(stream.writes[4].value, 0xbf00_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_MM11);
        assert_eq!(stream.writes[5].value, 0x3f80_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[6].value, nemap::regs::BL_ADD);

        stream.clear();
        stream
            .blit_basic(
                Rect::new(1, 2, 4, 5),
                Rect::new(7, 11, 4, 5),
                Blend::SrcOver,
                AlphaMode::Straight,
                128,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 16);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_C1);
        assert_eq!(stream.writes[6].value, 0x8080_8080);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_MATMULT);
        assert_eq!(stream.writes[8].value, 0);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_IMEM_ADDR);
        assert_eq!(stream.writes[9].value, 0);
        assert_eq!(stream.writes[10].reg, nemap::regs::REG_IMEM_DATA_LOW);
        assert_eq!(stream.writes[10].value, 0x080c_0002);
        assert_eq!(stream.writes[11].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[11].value, 0x8007_6187);
        assert_eq!(stream.writes[12].reg, nemap::regs::REG_CODEPTR);
        assert_eq!(stream.writes[12].value, 0x141f_8000);
        assert_eq!(stream.writes[15].reg, 0xff00_0100);
        assert_eq!(stream.writes[15].value, nemap::regs::DRAW_BOX);

        stream.clear();
        stream
            .blit_basic(
                Rect::new(1, 2, 4, 5),
                Rect::new(7, 11, 4, 5),
                Blend::Add,
                AlphaMode::Straight,
                64,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 16);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_C1);
        assert_eq!(stream.writes[6].value, 0x4040_4040);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].value, nemap::regs::BL_ADD);
        assert_eq!(stream.writes[11].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[11].value, 0x8004_6187);

        stream.clear();
        stream
            .blit_basic(
                Rect::new(1, 2, 4, 5),
                Rect::new(7, 11, 4, 5),
                Blend::SrcOver,
                AlphaMode::Premultiplied,
                128,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 16);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_C1);
        assert_eq!(stream.writes[6].value, 0x8080_8080);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[11].reg, nemap::regs::REG_IMEM_DATA_HIGH);
        assert_eq!(stream.writes[11].value, 0x8004_6187);

        stream.clear();
        stream
            .mask_blend_basic(
                Rect::new(1, 2, 4, 5),
                Rect::new(7, 11, 4, 5),
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 11);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[0].value, 0xc110_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[1].value, 0xc0c0_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[2].value, 0x3f80_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_TEX1_COLOR);
        assert_eq!(stream.writes[6].value, 0x0403_0201);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].value, nemap::regs::BL_SIMPLE);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_BOX);

        stream.clear();
        stream
            .mask_blend_transformed_basic(
                Transform2d {
                    m00: 1 << 16,
                    m01: 0,
                    m02: -(12 << 16),
                    m10: 0,
                    m11: 1 << 16,
                    m12: -(23 << 16),
                },
                Rect::new(12, 23, 4, 5),
                rgba(1, 2, 3, 4),
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 11);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[0].value, 0xc1b8_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[1].value, 0xc140_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[2].value, 0x3f80_0000);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_TEX1_COLOR);
        assert_eq!(stream.writes[6].value, 0x0403_0201);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].value, nemap::regs::BL_SIMPLE);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[8].value, 0x0017_000c);
        assert_eq!(stream.writes[10].reg, 0xff00_0100);
        assert_eq!(stream.writes[10].value, nemap::regs::DRAW_BOX);

        stream.clear();
        stream
            .gradient_rect_basic(
                Rect::new(2, 3, 6, 4),
                rgba(10, 20, 30, 40),
                rgba(20, 30, 40, 50),
                false,
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 16);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_RED_INIT);
        assert_eq!(stream.writes[0].value, 0x000a_0000);
        assert_eq!(stream.writes[1].reg, nemap::regs::REG_GRE_INIT);
        assert_eq!(stream.writes[1].value, 0x0014_0000);
        assert_eq!(stream.writes[2].reg, nemap::regs::REG_BLU_INIT);
        assert_eq!(stream.writes[2].value, 0x001e_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_ALF_INIT);
        assert_eq!(stream.writes[3].value, 0x0028_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_RED_DX);
        assert_eq!(stream.writes[4].value, 0x0002_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_RED_DY);
        assert_eq!(stream.writes[5].value, 0);
        assert_eq!(stream.writes[6].reg, nemap::regs::REG_GRE_DX);
        assert_eq!(stream.writes[6].value, 0x0002_0000);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_GRE_DY);
        assert_eq!(stream.writes[7].value, 0);
        assert_eq!(
            stream.writes[12].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[12].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[13].value, 0x0003_0002);
        assert_eq!(stream.writes[14].reg, nemap::regs::REG_DRAW_ENDXY);
        assert_eq!(stream.writes[14].value, 0x0007_0008);
        assert_eq!(stream.writes[15].reg, 0xff00_0100);
        assert_eq!(
            stream.writes[15].value,
            nemap::regs::DRAW_FLAG_GRADIENT | nemap::regs::DRAW_BOX
        );

        stream.clear();
        stream
            .gradient_rect_transformed_basic(
                Rect::new(2, 3, 6, 4),
                Transform2d {
                    m00: 1 << 16,
                    m01: 0,
                    m02: 10 << 16,
                    m10: 0,
                    m11: 1 << 16,
                    m12: 20 << 16,
                },
                rgba(10, 20, 30, 40),
                rgba(20, 30, 40, 50),
                false,
                Blend::SrcOver,
            )
            .unwrap();
        assert_eq!(stream.writes.len(), 22);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_RED_INIT);
        assert_eq!(stream.writes[0].value, 0x000a_0000);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_RED_DX);
        assert_eq!(stream.writes[4].value, 0x0002_0000);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_RED_DY);
        assert_eq!(stream.writes[5].value, 0);
        assert_eq!(
            stream.writes[12].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[12].value, nemap::regs::BL_SRC_OVER);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_DRAW_PT0_X);
        assert_eq!(stream.writes[13].value, 0x000c_0000);
        assert_eq!(stream.writes[14].reg, nemap::regs::REG_DRAW_PT0_Y);
        assert_eq!(stream.writes[14].value, 0x0017_0000);
        assert_eq!(stream.writes[19].reg, nemap::regs::REG_DRAW_PT3_X);
        assert_eq!(stream.writes[19].value, 0x000c_0000);
        assert_eq!(stream.writes[21].reg, 0xff00_0100);
        assert_eq!(
            stream.writes[21].value,
            nemap::regs::DRAW_FLAG_GRADIENT | nemap::regs::DRAW_QUAD
        );

        let backend = NemapBackend::gfx_like();
        let mut list = DisplayList::default();
        list.fill_rect(Rect::new(2, 3, 4, 5), rgba(1, 2, 3, 4), Blend::SrcOver);
        let plan = list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(stream.writes.len(), 10);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_TEX0_BASE);
        assert_eq!(stream.writes[0].value, 0x5566_0000);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_CLIPMIN);
        assert_eq!(stream.writes[4].reg, nemap::regs::REG_CLIPMAX);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[9].reg, 0xff00_0100);

        let mut gradient_list = DisplayList::default();
        gradient_list.gradient_rect(
            Rect::new(2, 3, 6, 4),
            rgba(10, 20, 30, 40),
            rgba(20, 30, 40, 50),
            false,
            Blend::SrcOver,
        );
        let plan = gradient_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&gradient_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(commands.commands[2].kind, NemapCommandKind::Gradient);
        assert_eq!(stream.writes.len(), 21);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_RED_INIT);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_RED_DX);
        assert_eq!(stream.writes[9].value, 0x0002_0000);
        assert_eq!(
            stream.writes[17].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[20].reg, 0xff00_0100);
        assert_eq!(
            stream.writes[20].value,
            nemap::regs::DRAW_FLAG_GRADIENT | nemap::regs::DRAW_BOX
        );

        let mut stroke_list = DisplayList::default();
        stroke_list.stroke_rect(Rect::new(2, 3, 10, 12), 2, rgba(1, 2, 3, 4), Blend::SrcOver);
        let plan = stroke_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&stroke_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(stream.writes.len(), 25);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[7].value, 0x0003_0002);

        let mut rounded_list = DisplayList::default();
        rounded_list.fill_rounded_rect(Rect::new(2, 3, 6, 4), 2, rgba(1, 2, 3, 4), Blend::SrcOver);
        let plan = rounded_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&rounded_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(commands.commands[2].kind, NemapCommandKind::FillRoundedRect);
        assert_eq!(stream.writes.len(), 19);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[7].value, 0x0003_0003);

        let mut radii_list = DisplayList::default();
        radii_list.fill_rounded_rect_radii(
            Rect::new(2, 3, 8, 6),
            CornerRadii {
                top_left: 3,
                top_right: 1,
                bottom_right: 2,
                bottom_left: 0,
            },
            rgba(1, 2, 3, 4),
            Blend::SrcOver,
        );
        let plan = radii_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&radii_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(
            commands.commands[2].kind,
            NemapCommandKind::FillRoundedRectRadii
        );
        assert!(stream.writes.len() > 19);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[7].reg, nemap::regs::REG_DRAW_STARTXY);
        assert_eq!(stream.writes[7].value, 0x0003_0003);

        let mut ellipse_list = DisplayList::default();
        ellipse_list.stroke_ellipse(Rect::new(2, 3, 6, 4), 1, rgba(1, 2, 3, 4), Blend::SrcOver);
        let plan = ellipse_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&ellipse_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(commands.commands[2].kind, NemapCommandKind::StrokeEllipse);
        assert!(stream.writes.len() > 19);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);

        let mut line_list = DisplayList::default();
        line_list.line(1, 2, 9, 10, rgba(1, 2, 3, 4), Blend::Add);
        let plan = line_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&line_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(stream.writes.len(), 10);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_ROPBLENDER_BLEND_MODE);
        assert_eq!(stream.writes[5].value, nemap::regs::BL_ADD);
        assert_eq!(stream.writes[9].reg, 0xff00_0100);
        assert_eq!(stream.writes[9].value, nemap::regs::DRAW_LINE);

        let mut blit_list = DisplayList::default();
        blit_list.commands.push(Command::Blit {
            src: Surface::new(16, 16, Format::Rgba8888),
            src_rect: Rect::new(1, 2, 4, 5),
            dst_rect: Rect::new(7, 11, 4, 5),
            filter: Filter::Nearest,
            blend: Blend::SrcOver,
            alpha_mode: AlphaMode::Straight,
        });
        let plan = blit_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&blit_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(stream.writes.len(), 18);
        assert_eq!(stream.writes[0].reg, nemap::regs::REG_TEX0_BASE);
        assert_eq!(stream.writes[3].reg, nemap::regs::REG_CLIPMIN);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_TEX1_BASE);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[8].value, 0xc110_0000);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[9].value, 0xc0c0_0000);
        assert_eq!(stream.writes[10].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[10].value, 0x3f80_0000);
        assert_eq!(stream.writes[11].reg, nemap::regs::REG_MM01);
        assert_eq!(stream.writes[11].value, 0);
        assert_eq!(stream.writes[12].reg, nemap::regs::REG_MM10);
        assert_eq!(stream.writes[12].value, 0);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_MM11);
        assert_eq!(stream.writes[13].value, 0x3f80_0000);
        assert_eq!(
            stream.writes[14].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[17].reg, 0xff00_0100);

        let mut affine_list = DisplayList::default();
        affine_list.commands.push(Command::BlitAffine {
            src: Surface::new(16, 16, Format::Rgba8888),
            src_rect: Rect::new(0, 0, 16, 16),
            dst_bounds: Rect::new(3, 4, 9, 10),
            dst_to_src: Transform2d {
                m00: 65_536,
                m01: 32_768,
                m02: 131_072,
                m10: -32_768,
                m11: 65_536,
                m12: -196_608,
            },
            filter: Filter::Bilinear,
            blend: Blend::Add,
            alpha_mode: AlphaMode::Straight,
        });
        let plan = affine_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&affine_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(commands.commands[2].kind, NemapCommandKind::BlitAffine);
        assert_eq!(stream.writes.len(), 18);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[8].value, 0xc040_0000);
        assert_eq!(stream.writes[9].reg, nemap::regs::REG_MM02);
        assert_eq!(stream.writes[9].value, 0x4000_0000);
        assert_eq!(stream.writes[10].reg, nemap::regs::REG_MM00);
        assert_eq!(stream.writes[10].value, 0x3f80_0000);
        assert_eq!(stream.writes[11].reg, nemap::regs::REG_MM01);
        assert_eq!(stream.writes[11].value, 0x3f00_0000);
        assert_eq!(stream.writes[12].reg, nemap::regs::REG_MM10);
        assert_eq!(stream.writes[12].value, 0xbf00_0000);
        assert_eq!(stream.writes[13].reg, nemap::regs::REG_MM11);
        assert_eq!(stream.writes[13].value, 0x3f80_0000);
        assert_eq!(
            stream.writes[14].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[14].value, nemap::regs::BL_ADD);
        assert_eq!(stream.writes[17].reg, 0xff00_0100);

        let mut mask_list = DisplayList::default();
        mask_list.commands.push(Command::MaskBlend {
            mask: Surface::new(16, 16, Format::A8),
            mask_rect: Rect::new(1, 2, 4, 5),
            dst_rect: Rect::new(7, 11, 4, 5),
            color: rgba(1, 2, 3, 4),
            blend: Blend::SrcOver,
        });
        let plan = mask_list.plan_for_backend(
            &target,
            &backend,
            Default::default(),
            FramePlanLimits::default(),
        );
        let mut commands = NemapCommandBuffer::new(8);
        backend
            .encode_plan(&mask_list, &target, &plan, &mut commands)
            .unwrap();
        stream.clear();
        let mut platform = CaptureNemapPlatform::default();
        commands
            .encode_to_stream(&mut platform, &target, &mut stream)
            .unwrap();
        assert_eq!(commands.commands[2].kind, NemapCommandKind::MaskBlend);
        assert_eq!(stream.writes.len(), 19);
        assert_eq!(stream.writes[5].reg, nemap::regs::REG_TEX1_BASE);
        assert_eq!(stream.writes[8].reg, nemap::regs::REG_MM12);
        assert_eq!(stream.writes[14].reg, nemap::regs::REG_TEX1_COLOR);
        assert_eq!(
            stream.writes[15].reg,
            nemap::regs::REG_ROPBLENDER_BLEND_MODE
        );
        assert_eq!(stream.writes[15].value, nemap::regs::BL_SIMPLE);
        assert_eq!(stream.writes[18].reg, 0xff00_0100);

        let mut tiny = NemapCommandStream::new(1);
        tiny.write(nemap::regs::REG_CLID, 1).unwrap();
        assert!(tiny.write(nemap::regs::REG_CLID, 2).is_err());
        assert!(tiny.overflow);
        assert_eq!(tiny.writes[0].value, 1);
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
