//! FGFX source note / FGFX 源码说明:
//! Core Rust planning/resource mirror for the C FGFX contracts.
//! Rust 侧核心计划/资源实现，与 C FGFX 契约保持镜像。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::backend::*;
use super::error::*;
use super::geometry::*;
use super::resources::*;
use super::types::*;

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
    fn layer_depth(&self) -> FgfxResult<usize> {
        let mut depth = 0usize;
        for command in &self.commands {
            match command {
                Command::BeginLayer { .. } => {
                    if depth >= FGFX_LAYER_STACK_MAX {
                        return Err(FgfxError::overflow("layer stack overflow"));
                    }
                    depth += 1;
                }
                Command::EndLayer => {
                    if depth == 0 {
                        return Err(FgfxError::invalid("layer stack underflow"));
                    }
                    depth -= 1;
                }
                _ => {}
            }
        }
        Ok(depth)
    }

    fn state_depth(&self) -> FgfxResult<usize> {
        let mut depth = 0usize;
        for command in &self.commands {
            match command {
                Command::PushState => {
                    if depth >= FGFX_STATE_STACK_MAX {
                        return Err(FgfxError::overflow("state stack overflow"));
                    }
                    depth += 1;
                }
                Command::PopState => {
                    if depth == 0 {
                        return Err(FgfxError::invalid("state stack underflow"));
                    }
                    depth -= 1;
                }
                _ => {}
            }
        }
        Ok(depth)
    }

    pub fn push_state(&mut self) -> FgfxResult<()> {
        if self.state_depth()? >= FGFX_STATE_STACK_MAX {
            return Err(FgfxError::overflow("state stack overflow"));
        }
        self.commands.push(Command::PushState);
        Ok(())
    }

    pub fn pop_state(&mut self) -> FgfxResult<()> {
        if self.state_depth()? == 0 {
            return Err(FgfxError::invalid("state stack underflow"));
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

    pub fn begin_layer(&mut self, bounds: Rect, opacity: u8, blend: Blend) -> FgfxResult<()> {
        if self.layer_depth()? >= FGFX_LAYER_STACK_MAX {
            return Err(FgfxError::overflow("layer stack overflow"));
        }
        self.commands.push(Command::BeginLayer {
            bounds,
            opacity,
            blend,
        });
        Ok(())
    }

    pub fn end_layer(&mut self) -> FgfxResult<()> {
        if self.layer_depth()? == 0 {
            return Err(FgfxError::invalid("layer stack underflow"));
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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

    pub fn gradient_rect(
        &mut self,
        rect: Rect,
        c0: Color,
        c1: Color,
        vertical: bool,
        blend: Blend,
    ) {
        if rect.is_empty() {
            return;
        }

        self.commands.push(Command::GradientRect {
            rect: rect.normalize(),
            c0,
            c1,
            vertical,
            blend,
        });
    }

    pub fn blit(
        &mut self,
        src: Surface,
        src_rect: Rect,
        dst_rect: Rect,
        filter: Filter,
        blend: Blend,
        alpha_mode: AlphaMode,
    ) -> FgfxResult<()> {
        if !src.is_valid() {
            return Err(FgfxError::invalid("invalid source surface"));
        }
        if src_rect.is_empty() || dst_rect.is_empty() {
            return Ok(());
        }

        self.commands.push(Command::Blit {
            src,
            src_rect: src_rect.normalize(),
            dst_rect: dst_rect.normalize(),
            filter,
            blend,
            alpha_mode,
        });
        Ok(())
    }

    pub fn mask_blend(
        &mut self,
        mask: Surface,
        mask_rect: Rect,
        dst_rect: Rect,
        color: Color,
        blend: Blend,
    ) -> FgfxResult<()> {
        if !mask.is_valid() {
            return Err(FgfxError::invalid("invalid mask surface"));
        }
        if mask_rect.is_empty() || dst_rect.is_empty() {
            return Ok(());
        }

        self.commands.push(Command::MaskBlend {
            mask,
            mask_rect: mask_rect.normalize(),
            dst_rect: dst_rect.normalize(),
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
    ) -> FgfxResult<()> {
        let mut expanded = Vec::with_capacity(glyphs.len());
        for glyph in glyphs {
            let (mask, mask_rect) = atlas
                .mask_surface(glyph.glyph_id)
                .ok_or_else(|| FgfxError::invalid("glyph is not present in atlas"))?;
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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

    pub fn draw_vertices(
        &mut self,
        primitive: Primitive,
        vertices: Vec<Vertex>,
        indices: Vec<u32>,
        texture: Option<Surface>,
        mvp: [f32; 16],
        state: RenderState3d,
    ) -> FgfxResult<()> {
        if vertices.is_empty() {
            return Err(FgfxError::invalid("vertex buffer is empty"));
        }
        if texture
            .as_ref()
            .map(|surface| !surface.is_valid())
            .unwrap_or(false)
        {
            return Err(FgfxError::invalid("invalid texture surface"));
        }
        state.validate()?;
        self.commands.push(Command::DrawVertices {
            primitive,
            vertices,
            indices,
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
    ) -> FgfxResult<()> {
        if vertices.is_empty() {
            return Err(FgfxError::invalid("vertex buffer is empty"));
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
        if vertices.is_empty() {
            return Err(FgfxError::invalid("vertex buffer is empty"));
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
    ) -> FgfxResult<()> {
        if vertices.is_empty() {
            return Err(FgfxError::invalid("vertex buffer is empty"));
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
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
    ) -> FgfxResult<()> {
        array.validate()?;
        material.validate()?;
        transform.validate()?;
        if material.shading == MaterialShading::Lambert && transform.normal_matrix.is_none() {
            transform.normal_matrix = transform.normal_matrix_for(Some(&material))?;
        }
        state.validate()?;
        self.commands
            .push(Command::DrawVertexArrayMaterialTransform {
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
        let backend_kind = backend.planned_backend();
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

    pub fn build_command_chains_prepared(&self, plan: &FramePlan) -> FgfxResult<CommandChainPlan> {
        self.build_command_chains_prepared_limited(plan, usize::MAX)
    }

    pub fn build_command_chains_prepared_limited(
        &self,
        plan: &FramePlan,
        chain_capacity: usize,
    ) -> FgfxResult<CommandChainPlan> {
        build_command_chains_prepared(self, plan, chain_capacity)
    }

    pub fn build_capability_rules_prepared(
        &self,
        plan: &FramePlan,
        target: &Surface,
        graph_pass_index: u32,
    ) -> FgfxResult<CapabilityRuleReport> {
        self.build_capability_rules_prepared_limited(plan, target, graph_pass_index, usize::MAX)
    }

    pub fn build_capability_rules_prepared_limited(
        &self,
        plan: &FramePlan,
        target: &Surface,
        graph_pass_index: u32,
        rule_capacity: usize,
    ) -> FgfxResult<CapabilityRuleReport> {
        build_capability_rules_prepared(self, plan, target, graph_pass_index, rule_capacity)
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

mod abstract_blockers;
mod abstract_commands;
mod abstract_packets;
mod bounds;
mod capability;
mod capability_blockers;
mod capability_blockers_2d;
mod capability_blockers_3d;
mod capability_blockers_3d_basic;
mod capability_blockers_3d_material;
mod capability_blockers_3d_resource;
mod capability_blockers_3d_state;
mod capability_blockers_3d_vertex;
mod capability_support;
mod capability_support_2d;
mod capability_support_3d;
mod capability_support_3d_basic;
mod capability_support_3d_material;
mod capability_support_3d_state;
mod capability_support_3d_vertex;
mod chain_islands;
mod chain_readiness;
mod chain_resources;
mod chains;
mod command_traits;
mod cost_policy;
mod dry_run_encode;
mod encode;
mod encode_adapter;
mod encode_cache;
mod encode_commands;
mod encode_fallbacks;
mod encode_tiles;
mod fallback_placement;
mod fallback_placement_bridge;
mod fallback_placement_records;
mod fallback_workspace;
mod pass_classify;
mod pass_cost;
mod pass_records;
mod passes;
mod resource_contracts;
mod resource_inputs;
mod resource_records;
mod resource_requirements;
mod splits;
mod state;

use self::abstract_blockers::*;
use self::abstract_commands::*;
use self::abstract_packets::*;
use self::bounds::*;
use self::capability::*;
use self::capability_blockers::*;
use self::capability_blockers_2d::*;
use self::capability_blockers_3d::*;
use self::capability_blockers_3d_basic::*;
use self::capability_blockers_3d_material::*;
use self::capability_blockers_3d_resource::*;
use self::capability_blockers_3d_state::*;
use self::capability_blockers_3d_vertex::*;
use self::capability_support::*;
use self::capability_support_2d::*;
use self::capability_support_3d::*;
use self::capability_support_3d_basic::*;
use self::capability_support_3d_material::*;
use self::capability_support_3d_state::*;
use self::capability_support_3d_vertex::*;
use self::chain_islands::*;
use self::chain_readiness::*;
use self::chain_resources::*;
use self::chains::*;
use self::command_traits::*;
use self::cost_policy::*;
use self::dry_run_encode::*;
use self::encode_adapter::*;
use self::encode_cache::*;
use self::encode_commands::*;
use self::encode_fallbacks::*;
use self::fallback_placement::*;
use self::fallback_placement_bridge::*;
use self::fallback_placement_records::*;
use self::fallback_workspace::*;
use self::pass_classify::*;
use self::pass_cost::*;
use self::pass_records::*;
use self::passes::*;
use self::resource_contracts::*;
use self::resource_inputs::*;
use self::resource_records::*;
use self::resource_requirements::*;
use self::splits::*;
use self::state::*;

pub use self::chains::AbstractEncodeAdapter;
pub use self::encode::{encode_frame_plan, PlanEncodeResult, PlanEncoder};
pub use self::encode_commands::command_kind_id;
pub use self::encode_tiles::{build_tiles_into, region_area};
