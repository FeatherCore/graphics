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
        let backend_kind = if backend.name().contains("soft") {
            PlannedBackend::Soft
        } else {
            PlannedBackend::Native
        };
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

fn points_bounds(points: &[Point]) -> Rect {
    let Some(first) = points.first() else {
        return Rect::default();
    };
    let mut min_x = first.x;
    let mut min_y = first.y;
    let mut max_x = first.x;
    let mut max_y = first.y;
    for point in &points[1..] {
        min_x = min_x.min(point.x);
        min_y = min_y.min(point.y);
        max_x = max_x.max(point.x);
        max_y = max_y.max(point.y);
    }
    Rect::new(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)
}

fn line_bounds(x0: i32, y0: i32, x1: i32, y1: i32) -> Rect {
    let x = x0.min(x1);
    let y = y0.min(y1);
    Rect::new(x, y, x0.max(x1) - x + 1, y0.max(y1) - y + 1)
}

fn inflate_rect(rect: Rect, amount: i32) -> Rect {
    let rect = rect.normalize();
    if rect.is_empty() || amount <= 0 {
        return rect;
    }
    Rect::new(
        rect.x - amount,
        rect.y - amount,
        rect.w + amount * 2,
        rect.h + amount * 2,
    )
}

fn stroke_style_inflate(style: StrokeStyle) -> i32 {
    let thickness = style.thickness.max(1);
    let mut inflate = (thickness + 1) / 2;
    if style.cap == StrokeCap::Square {
        inflate += (thickness + 1) / 2;
    }
    inflate
}

#[derive(Clone, Copy, Debug)]
struct PlannerState {
    state: RenderState2d,
    inverse: Transform2d,
    invertible: bool,
    layer_depth: usize,
}

impl PlannerState {
    fn new(target: &Surface) -> Self {
        Self {
            state: RenderState2d {
                clip: target.bounds(),
                transform: Transform2d::identity(),
                opacity: 255,
            },
            inverse: Transform2d::identity(),
            invertible: true,
            layer_depth: 0,
        }
    }

    fn apply(
        &mut self,
        command: &Command,
        target: &Surface,
        stack: &mut Vec<PlannerState>,
    ) -> FgfxResult<()> {
        match command {
            Command::PushState => {
                if stack.len() >= FGFX_STATE_STACK_MAX {
                    return Err(FgfxError::overflow("state stack overflow"));
                }
                stack.push(*self);
                Ok(())
            }
            Command::PopState => {
                let Some(restored) = stack.pop() else {
                    return Err(FgfxError::invalid("state stack underflow"));
                };
                *self = restored;
                Ok(())
            }
            Command::ClipRect { rect } => {
                let clip = self
                    .state
                    .transform
                    .rect_bounds(*rect)
                    .intersection(target.bounds());
                self.state.clip = self.state.clip.intersection(clip);
                Ok(())
            }
            Command::SetTransform { transform } => {
                self.state.transform = *transform;
                self.inverse = transform.invert().unwrap_or_default();
                self.invertible = transform.invert().is_some();
                Ok(())
            }
            Command::ConcatTransform { transform } => {
                self.state.transform = self.state.transform.multiply(*transform);
                self.inverse = self.state.transform.invert().unwrap_or_default();
                self.invertible = self.state.transform.invert().is_some();
                Ok(())
            }
            Command::ResetTransform => {
                self.state.transform = Transform2d::identity();
                self.inverse = Transform2d::identity();
                self.invertible = true;
                Ok(())
            }
            Command::SetOpacity { opacity } => {
                self.state.opacity = *opacity;
                Ok(())
            }
            Command::BeginLayer { .. } => {
                if self.layer_depth >= FGFX_LAYER_STACK_MAX {
                    return Err(FgfxError::overflow("layer stack overflow"));
                }
                self.layer_depth += 1;
                Ok(())
            }
            Command::EndLayer => {
                if self.layer_depth == 0 {
                    return Err(FgfxError::invalid("layer stack underflow"));
                }
                self.layer_depth -= 1;
                Ok(())
            }
            _ => Ok(()),
        }
    }
}

fn command_is_state(command: &Command) -> bool {
    matches!(
        command,
        Command::PushState
            | Command::PopState
            | Command::ClipRect { .. }
            | Command::SetTransform { .. }
            | Command::ConcatTransform { .. }
            | Command::ResetTransform
            | Command::SetOpacity { .. }
            | Command::BeginLayer { .. }
            | Command::EndLayer
    )
}

fn command_is_2d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::FillRect { .. }
            | Command::StrokeRect { .. }
            | Command::StrokeRectStyled { .. }
            | Command::FillRoundedRect { .. }
            | Command::FillRoundedRectRadii { .. }
            | Command::StrokeRoundedRect { .. }
            | Command::StrokeRoundedRectRadii { .. }
            | Command::FillEllipse { .. }
            | Command::StrokeEllipse { .. }
            | Command::StrokeEllipseStyled { .. }
            | Command::Line { .. }
            | Command::LineStyled { .. }
            | Command::GradientRect { .. }
            | Command::Blit { .. }
            | Command::BlitAffine { .. }
            | Command::MaskBlend { .. }
            | Command::FillPath { .. }
            | Command::StrokePath { .. }
            | Command::StrokePathStyled { .. }
    )
}

fn command_is_3d_draw(command: &Command) -> bool {
    matches!(
        command,
        Command::DrawVertices { .. }
            | Command::DrawMesh { .. }
            | Command::DrawVerticesMaterial { .. }
            | Command::DrawMeshMaterial { .. }
            | Command::DrawVerticesTransform { .. }
            | Command::DrawMeshTransform { .. }
            | Command::DrawVerticesMaterialTransform { .. }
            | Command::DrawMeshMaterialTransform { .. }
            | Command::DrawVertexArray { .. }
            | Command::DrawVertexArrayMaterial { .. }
            | Command::DrawVertexArrayTransform { .. }
            | Command::DrawVertexArrayMaterialTransform { .. }
    )
}

fn command_dirty_bounds(command: &Command, target: &Surface) -> Rect {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer => Rect::default(),
        Command::Clear { .. }
        | Command::DrawVertices { .. }
        | Command::DrawMesh { .. }
        | Command::DrawVerticesMaterial { .. }
        | Command::DrawMeshMaterial { .. }
        | Command::DrawVerticesTransform { .. }
        | Command::DrawMeshTransform { .. }
        | Command::DrawVerticesMaterialTransform { .. }
        | Command::DrawMeshMaterialTransform { .. }
        | Command::DrawVertexArray { .. }
        | Command::DrawVertexArrayMaterial { .. }
        | Command::DrawVertexArrayTransform { .. }
        | Command::DrawVertexArrayMaterialTransform { .. } => target.bounds(),
        Command::FillRect { rect, .. }
        | Command::FillRoundedRect { rect, .. }
        | Command::FillRoundedRectRadii { rect, .. }
        | Command::FillEllipse { rect, .. }
        | Command::GradientRect { rect, .. } => *rect,
        Command::StrokeRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRectStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeRoundedRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRoundedRectRadii { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeEllipse {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeEllipseStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::Line { x0, y0, x1, y1, .. } => line_bounds(*x0, *y0, *x1, *y1),
        Command::LineStyled {
            x0,
            y0,
            x1,
            y1,
            style,
            ..
        } => inflate_rect(
            line_bounds(*x0, *y0, *x1, *y1),
            stroke_style_inflate(*style),
        ),
        Command::Blit { dst_rect, .. } | Command::MaskBlend { dst_rect, .. } => *dst_rect,
        Command::BlitAffine { dst_bounds, .. } => *dst_bounds,
        Command::FillPath { points, .. } | Command::StrokePath { points, .. } => {
            points_bounds(points)
        }
        Command::StrokePathStyled { points, style, .. } => {
            inflate_rect(points_bounds(points), stroke_style_inflate(*style))
        }
    }
}

fn effective_viewport(target: &Surface, state: &RenderState3d) -> Rect {
    let viewport = if state.viewport.w <= 0 || state.viewport.h <= 0 {
        target.bounds()
    } else {
        Rect::new(
            state.viewport.x,
            state.viewport.y,
            state.viewport.w,
            state.viewport.h,
        )
    };

    viewport.intersection(target.bounds())
}

fn mvp_is_identity(mvp: &[f32; 16]) -> bool {
    *mvp == IDENTITY_MVP
}

fn sampler_is_default(sampler: &SamplerState) -> bool {
    *sampler == SamplerState::default()
}

fn light_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if state.lights.len() > LIGHT_MAX || state.lights.len() as u32 > caps.max_lights {
        return false;
    }

    for light in &state.lights {
        match light.kind {
            LightType::Directional if !caps.directional_light => return false,
            LightType::Point if !caps.point_light || light.range <= 0.0 => return false,
            _ => {}
        }
    }

    true
}

fn material_lighting_supported_by_caps(
    material: &Material,
    state: &RenderState3d,
    caps: &Caps,
) -> bool {
    match material.shading {
        MaterialShading::Unlit => true,
        MaterialShading::Lambert => {
            caps.material_lighting
                && caps.vertex_normals
                && light_state_supported_by_caps(state, caps)
        }
    }
}

fn index_buffer_supported_by_caps(indices: Option<&IndexBuffer>, caps: &Caps) -> bool {
    match indices.map(IndexBuffer::index_type) {
        Some(IndexType::U16) => caps.index_u16,
        Some(IndexType::U32) => caps.index_u32,
        None => true,
    }
}

fn vertex_array_supported_by_caps(array: &VertexArray, caps: &Caps) -> bool {
    if !caps.vertex_layout || !caps.vertex_streams || array.validate().is_err() {
        return false;
    }
    if array.streams.len() as u32 > caps.max_vertex_streams
        || array.attributes.len() as u32 > caps.max_vertex_attributes
    {
        return false;
    }
    for attr in &array.attributes {
        match attr.format {
            VertexFormat::Float2 | VertexFormat::Float3 | VertexFormat::Float4
                if !caps.vertex_format_float =>
            {
                return false
            }
            VertexFormat::U8x4Unorm if !caps.vertex_format_unorm8 => return false,
            _ => {}
        }
    }
    index_buffer_supported_by_caps(array.index_buffer.as_ref(), caps)
}

fn render_state_supported_by_caps(state: &RenderState3d, caps: &Caps) -> bool {
    if !viewport_state_is_default(state) && !caps.viewport_3d {
        return false;
    }
    if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
        return false;
    }
    if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
        return false;
    }
    if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
        return caps.depth_stencil;
    }
    true
}

fn material_texture_surface(material: &Material) -> Option<&Surface> {
    match material.mode {
        MaterialMode::Textured | MaterialMode::TexturedVertexColor => material
            .texture
            .as_ref()
            .and_then(|texture| texture.surface.as_ref()),
        MaterialMode::VertexColor | MaterialMode::SolidColor => None,
    }
}

fn material_texture_supported_by_caps(material: &Material, caps: &Caps) -> bool {
    material_texture_surface(material)
        .map(|surface| caps.supports_texture_format(surface.format))
        .unwrap_or(true)
}

fn command_source_formats_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            caps.supports_texture_format(src.format)
        }
        Command::MaskBlend { mask, .. } => caps.supports_texture_format(mask.format),
        Command::DrawVertices { texture, .. }
        | Command::DrawMesh { texture, .. }
        | Command::DrawVerticesTransform { texture, .. }
        | Command::DrawMeshTransform { texture, .. }
        | Command::DrawVertexArray { texture, .. }
        | Command::DrawVertexArrayTransform { texture, .. } => texture
            .as_ref()
            .map(|surface| caps.supports_texture_format(surface.format))
            .unwrap_or(true),
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawMeshMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawMeshMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => {
            material_texture_supported_by_caps(material, caps)
        }
        _ => true,
    }
}

fn viewport_state_is_default(state: &RenderState3d) -> bool {
    state.viewport.is_default()
        && state.depth_min == 0.0
        && state.depth_max == 1.0
        && !state.depth_clip
}

fn command_dirty_bounds_state(command: &Command, target: &Surface, state: &PlannerState) -> Rect {
    if command_is_state(command) {
        if let Command::BeginLayer { bounds, .. } = command {
            return state
                .state
                .transform
                .rect_bounds(*bounds)
                .intersection(state.state.clip)
                .intersection(target.bounds());
        }
        return Rect::default();
    }
    let mut bounds = command_dirty_bounds(command, target);
    match command {
        Command::Clear { .. } => return bounds.intersection(target.bounds()),
        Command::DrawVertices {
            state: render_state,
            ..
        }
        | Command::DrawMesh {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterial {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVerticesTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshTransform {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArray {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            state: render_state,
            ..
        } => {
            return bounds
                .intersection(effective_viewport(target, render_state))
                .intersection(state.state.clip)
        }
        _ if command_is_2d_draw(command) => {
            if !state.invertible {
                return Rect::default();
            }
            bounds = state.state.transform.rect_bounds(bounds);
        }
        _ => {}
    }
    bounds
        .intersection(state.state.clip)
        .intersection(target.bounds())
}

fn command_supported_by_caps(command: &Command, caps: &Caps) -> bool {
    if !command_source_formats_supported_by_caps(command, caps) {
        return false;
    }

    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer => true,
        Command::Clear { .. } => caps.profile_2d && caps.clear,
        Command::FillRect { .. } => caps.profile_2d && caps.fill_rect,
        Command::StrokeRect { .. } => caps.profile_2d && caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            caps.profile_2d
                && caps.stroke_rect
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillRoundedRect { .. } | Command::StrokeRoundedRect { .. } => {
            caps.profile_2d && caps.rounded_rect
        }
        Command::FillRoundedRectRadii { .. } => {
            caps.profile_2d && caps.rounded_rect && caps.corner_radii
        }
        Command::StrokeRoundedRectRadii { style, .. } => {
            caps.profile_2d
                && caps.rounded_rect
                && caps.corner_radii
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => {
            caps.profile_2d && caps.ellipse
        }
        Command::StrokeEllipseStyled { style, .. } => {
            caps.profile_2d
                && caps.ellipse
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Line { .. } => caps.profile_2d && caps.line,
        Command::LineStyled { style, .. } => {
            caps.profile_2d
                && caps.line
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::Blit {
            src_rect,
            dst_rect,
            filter,
            ..
        } => {
            caps.profile_2d
                && caps.blit
                && (caps.blit_scale || (src_rect.w == dst_rect.w && src_rect.h == dst_rect.h))
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::BlitAffine { filter, .. } => {
            caps.profile_2d
                && caps.blit
                && caps.blit_affine
                && match filter {
                    Filter::Nearest => caps.filter_nearest,
                    Filter::Bilinear => caps.filter_bilinear,
                }
        }
        Command::GradientRect { .. } => caps.profile_2d && caps.gradient,
        Command::MaskBlend { .. } => caps.profile_2d && caps.mask,
        Command::FillPath { .. } | Command::StrokePath { .. } => caps.profile_2d && caps.path,
        Command::StrokePathStyled { style, .. } => {
            caps.profile_2d
                && caps.path
                && caps.stroke_style
                && (!style.has_dash() || caps.dash_stroke)
        }
        Command::DrawVertices {
            texture,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMesh {
            mesh,
            texture,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.mesh_resource || mesh.validate().is_err() {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesMaterial {
            material,
            mvp,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.material_resource || material.validate().is_err() {
                return false;
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesTransform {
            texture,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d || !caps.transform_3d || !caps.camera_3d {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if !caps.mvp_matrix {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshTransform {
            mesh,
            texture,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
            {
                return false;
            }

            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            if !caps.mvp_matrix {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&state.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVerticesMaterialTransform {
            material,
            transform,
            state,
            ..
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || material.validate().is_err()
            {
                return false;
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.mesh_resource
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || mesh.validate().is_err()
                || material.validate().is_err()
            {
                return false;
            }

            if let Some(indices) = &mesh.index_buffer {
                match indices.index_type() {
                    IndexType::U16 if !caps.index_u16 => return false,
                    IndexType::U32 if !caps.index_u32 => return false,
                    _ => {}
                }
            }

            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }

            if !caps.mvp_matrix {
                return false;
            }

            if material.shading == MaterialShading::Lambert && !caps.normal_matrix_3d {
                return false;
            }

            if transform.normal_matrix.is_some() && !caps.normal_matrix_3d {
                return false;
            }

            if !viewport_state_is_default(state) && !caps.viewport_3d {
                return false;
            }

            if state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d {
                return false;
            }

            if !sampler_is_default(&material.sampler) && !caps.sampler_state_3d {
                return false;
            }

            if !material_lighting_supported_by_caps(material, state, caps) {
                return false;
            }

            if state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always {
                return caps.depth_stencil;
            }

            true
        }
        Command::DrawVertexArray {
            array,
            texture,
            mvp,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            caps.profile_3d
                && vertex_array_supported_by_caps(array, caps)
                && (mvp_is_identity(mvp) || caps.mvp_matrix)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            (mvp_is_identity(mvp) || caps.mvp_matrix)
                && (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayTransform {
            array,
            texture,
            transform,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                return false;
            }

            caps.profile_3d
                && caps.transform_3d
                && caps.camera_3d
                && caps.mvp_matrix
                && vertex_array_supported_by_caps(array, caps)
                && (transform.normal_matrix.is_none() || caps.normal_matrix_3d)
                && render_state_supported_by_caps(state, caps)
        }
        Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        } => {
            if !caps.profile_3d
                || !caps.material_resource
                || !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || !vertex_array_supported_by_caps(array, caps)
                || material.validate().is_err()
            {
                return false;
            }
            match material.mode {
                MaterialMode::SolidColor if !caps.material_solid_color => return false,
                MaterialMode::Textured | MaterialMode::TexturedVertexColor
                    if !caps.texture_resource || !caps.material_textured =>
                {
                    return false
                }
                _ => {}
            }
            if (material.shading == MaterialShading::Lambert || transform.normal_matrix.is_some())
                && !caps.normal_matrix_3d
            {
                return false;
            }
            (sampler_is_default(&material.sampler) || caps.sampler_state_3d)
                && material_lighting_supported_by_caps(material, state, caps)
                && render_state_supported_by_caps(state, caps)
        }
    }
}

fn command_supported_by_caps_state(
    command: &Command,
    caps: &Caps,
    state: &PlannerState,
    target: &Surface,
) -> bool {
    if command_is_state(command) {
        return true;
    }
    if !command_supported_by_caps(command, caps) {
        return false;
    }
    if !caps.supports_surface_format(target.format) {
        return false;
    }
    if !caps.supports_blend(command_blend(command)) {
        return false;
    }
    if state.layer_depth > 0 && !caps.layer {
        return false;
    }
    if matches!(command, Command::Clear { .. }) {
        return true;
    }
    if state.state.clip != target.bounds() && !caps.clip {
        return false;
    }
    if command_is_2d_draw(command) {
        if state.state.transform != Transform2d::identity() && !caps.transform_2d {
            return false;
        }
        if state.state.opacity != 255 && !caps.opacity {
            return false;
        }
    }
    true
}

fn capability_add_blocker(rule: &mut CapabilityRule, blocker: CapabilityBlocker) {
    if blocker == CapabilityBlocker::None {
        return;
    }
    if rule.primary_blocker == CapabilityBlocker::None {
        rule.primary_blocker = blocker;
    }
    rule.blocker_mask |= blocker.bit();
}

fn state_command_encodable_for_rules(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::PushState | Command::PopState | Command::ResetTransform => true,
        Command::ClipRect { .. } => caps.clip,
        Command::SetTransform { transform } | Command::ConcatTransform { transform } => {
            *transform == Transform2d::identity() || caps.transform_2d
        }
        Command::SetOpacity { opacity } => *opacity == 255 || caps.opacity,
        Command::BeginLayer { .. } | Command::EndLayer => caps.layer,
        _ => false,
    }
}

fn capability_add_2d_blockers(rule: &mut CapabilityRule, command: &Command, caps: &Caps) {
    if !caps.profile_2d {
        capability_add_blocker(rule, CapabilityBlocker::ProfileDisabled);
    }

    let missing_op = match command {
        Command::Clear { .. } => !caps.clear,
        Command::FillRect { .. } => !caps.fill_rect,
        Command::StrokeRect { .. } => !caps.stroke_rect,
        Command::StrokeRectStyled { style, .. } => {
            !caps.stroke_rect || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::FillRoundedRect { .. } | Command::StrokeRoundedRect { .. } => !caps.rounded_rect,
        Command::FillRoundedRectRadii { .. } => !caps.rounded_rect || !caps.corner_radii,
        Command::StrokeRoundedRectRadii { style, .. } => {
            !caps.rounded_rect
                || !caps.corner_radii
                || !caps.stroke_style
                || (style.has_dash() && !caps.dash_stroke)
        }
        Command::FillEllipse { .. } | Command::StrokeEllipse { .. } => !caps.ellipse,
        Command::StrokeEllipseStyled { style, .. } => {
            !caps.ellipse || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::Line { .. } => !caps.line,
        Command::LineStyled { style, .. } => {
            !caps.line || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        Command::Blit {
            src_rect,
            dst_rect,
            filter,
            ..
        } => {
            !caps.blit
                || (!caps.blit_scale && (src_rect.w != dst_rect.w || src_rect.h != dst_rect.h))
                || match filter {
                    Filter::Nearest => !caps.filter_nearest,
                    Filter::Bilinear => !caps.filter_bilinear,
                }
        }
        Command::BlitAffine { filter, .. } => {
            !caps.blit
                || !caps.blit_affine
                || match filter {
                    Filter::Nearest => !caps.filter_nearest,
                    Filter::Bilinear => !caps.filter_bilinear,
                }
        }
        Command::GradientRect { .. } => !caps.gradient,
        Command::MaskBlend { .. } => !caps.mask,
        Command::FillPath { .. } | Command::StrokePath { .. } => !caps.path,
        Command::StrokePathStyled { style, .. } => {
            !caps.path || !caps.stroke_style || (style.has_dash() && !caps.dash_stroke)
        }
        _ => false,
    };
    if missing_op {
        capability_add_blocker(rule, CapabilityBlocker::OpUnsupported);
    }
}

fn capability_add_3d_state_blockers(rule: &mut CapabilityRule, state: &RenderState3d, caps: &Caps) {
    if (!viewport_state_is_default(state) && !caps.viewport_3d)
        || (state.depth_clip_mode != DepthClipMode::Canonical && !caps.depth_clip_mode_3d)
        || (!sampler_is_default(&state.sampler) && !caps.sampler_state_3d)
        || ((state.stencil.enabled || state.depth_write || state.depth_func != DepthFunc::Always)
            && !caps.depth_stencil)
    {
        capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
    }
}

fn capability_add_material_blockers(
    rule: &mut CapabilityRule,
    material: &Material,
    state: &RenderState3d,
    caps: &Caps,
) {
    if material.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !caps.material_resource
        || matches!(material.mode, MaterialMode::SolidColor) && !caps.material_solid_color
        || matches!(
            material.mode,
            MaterialMode::Textured | MaterialMode::TexturedVertexColor
        ) && (!caps.texture_resource || !caps.material_textured)
        || (!sampler_is_default(&material.sampler) && !caps.sampler_state_3d)
        || !material_lighting_supported_by_caps(material, state, caps)
    {
        capability_add_blocker(rule, CapabilityBlocker::MaterialUnsupported);
    }
}

fn capability_add_mesh_blockers(rule: &mut CapabilityRule, mesh: &Mesh, caps: &Caps) {
    if mesh.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !caps.mesh_resource || !index_buffer_supported_by_caps(mesh.index_buffer.as_ref(), caps) {
        capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
    }
}

fn capability_add_vertex_array_blockers(
    rule: &mut CapabilityRule,
    array: &VertexArray,
    caps: &Caps,
) {
    if array.validate().is_err() {
        capability_add_blocker(rule, CapabilityBlocker::ValidationFailed);
    }
    if !vertex_array_supported_by_caps(array, caps) {
        capability_add_blocker(rule, CapabilityBlocker::VertexLayoutUnsupported);
    }
}

fn capability_add_3d_blockers(rule: &mut CapabilityRule, command: &Command, caps: &Caps) {
    if !caps.profile_3d {
        capability_add_blocker(rule, CapabilityBlocker::ProfileDisabled);
    }

    match command {
        Command::DrawVertices {
            texture,
            mvp,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMesh {
            mesh,
            texture,
            mvp,
            state,
            ..
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVerticesMaterial {
            material,
            mvp,
            state,
            ..
        } => {
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMeshMaterial {
            mesh,
            material,
            mvp,
            state,
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVerticesTransform {
            texture,
            transform,
            state,
            ..
        } => {
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || (transform.normal_matrix.is_some() && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMeshTransform {
            mesh,
            texture,
            transform,
            state,
            ..
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || (transform.normal_matrix.is_some() && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVerticesMaterialTransform {
            material,
            transform,
            state,
            ..
        } => {
            capability_add_material_blockers(rule, material, state, caps);
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || ((material.shading == MaterialShading::Lambert
                    || transform.normal_matrix.is_some())
                    && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawMeshMaterialTransform {
            mesh,
            material,
            transform,
            state,
        } => {
            capability_add_mesh_blockers(rule, mesh, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || ((material.shading == MaterialShading::Lambert
                    || transform.normal_matrix.is_some())
                    && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArray {
            array,
            texture,
            mvp,
            state,
            ..
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArrayMaterial {
            array,
            material,
            mvp,
            state,
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !mvp_is_identity(mvp) && !caps.mvp_matrix {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArrayTransform {
            array,
            texture,
            transform,
            state,
            ..
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            if texture.is_some() && !caps.texture_resource {
                capability_add_blocker(rule, CapabilityBlocker::ResourceNotEncodable);
            }
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || (transform.normal_matrix.is_some() && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        Command::DrawVertexArrayMaterialTransform {
            array,
            material,
            transform,
            state,
        } => {
            capability_add_vertex_array_blockers(rule, array, caps);
            capability_add_material_blockers(rule, material, state, caps);
            if !caps.transform_3d
                || !caps.camera_3d
                || !caps.mvp_matrix
                || ((material.shading == MaterialShading::Lambert
                    || transform.normal_matrix.is_some())
                    && !caps.normal_matrix_3d)
            {
                capability_add_blocker(rule, CapabilityBlocker::ThreeDStateUnsupported);
            }
            capability_add_3d_state_blockers(rule, state, caps);
        }
        _ => {}
    }
}

fn capability_rule_for_command(
    command: &Command,
    caps: &Caps,
    soft_caps: &Caps,
    state: &PlannerState,
    target: &Surface,
) -> CapabilityRule {
    let state_command = command_is_state(command);
    let mut rule = CapabilityRule {
        graph_pass_index: 0,
        pass_index: u32::MAX,
        op_index: 0,
        command_kind: command_kind_id(command),
        planned_outcome: PlanOutcome::Unsupported,
        native_supported: false,
        soft_supported: false,
        state_command,
        primary_blocker: CapabilityBlocker::None,
        blocker_mask: 0,
    };

    if state_command {
        rule.native_supported = state_command_encodable_for_rules(command, caps);
        rule.soft_supported = state_command_encodable_for_rules(command, soft_caps);
        if !rule.native_supported {
            capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
        }
        return rule;
    }

    rule.native_supported = command_supported_by_caps_state(command, caps, state, target);
    rule.soft_supported = command_supported_by_caps_state(command, soft_caps, state, target);
    if rule.native_supported {
        return rule;
    }

    if !command_source_formats_supported_by_caps(command, caps) {
        capability_add_blocker(&mut rule, CapabilityBlocker::SourceFormatUnsupported);
    }
    if !caps.supports_surface_format(target.format) {
        capability_add_blocker(&mut rule, CapabilityBlocker::TargetFormatUnsupported);
    }
    if !caps.supports_blend(command_blend(command)) {
        capability_add_blocker(&mut rule, CapabilityBlocker::BlendModeUnsupported);
    }
    if state.layer_depth > 0 && !caps.layer {
        capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
    }
    if !matches!(command, Command::Clear { .. }) {
        if state.state.clip != target.bounds() && !caps.clip {
            capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
        }
        if command_is_2d_draw(command) {
            if state.state.transform != Transform2d::identity() && !caps.transform_2d {
                capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
            }
            if state.state.opacity != 255 && !caps.opacity {
                capability_add_blocker(&mut rule, CapabilityBlocker::StateNotEncodable);
            }
        }
    }
    if command_is_2d_draw(command) || matches!(command, Command::Clear { .. }) {
        capability_add_2d_blockers(&mut rule, command, caps);
    } else if command_is_3d_draw(command) {
        capability_add_3d_blockers(&mut rule, command, caps);
    }
    if rule.blocker_mask == 0 {
        capability_add_blocker(&mut rule, CapabilityBlocker::OpUnsupported);
    }
    rule
}

fn pass_for_op(plan: &FramePlan, op_index: u32) -> Option<(usize, &RenderPass)> {
    plan.passes
        .iter()
        .enumerate()
        .find(|(_, pass)| op_index >= pass.first_op && op_index - pass.first_op < pass.op_count)
}

fn capability_rule_outcome(
    plan: &FramePlan,
    pass: Option<&RenderPass>,
    rule: &CapabilityRule,
) -> PlanOutcome {
    if let Some(pass) = pass {
        return pass.outcome;
    }
    if rule.native_supported && plan.backend_kind != PlannedBackend::Soft {
        PlanOutcome::NativeHardware
    } else if rule.native_supported {
        PlanOutcome::SoftwareOp
    } else if rule.soft_supported {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::Unsupported
    }
}

fn capability_add_summary(report: &mut CapabilityRuleReport, rule: &CapabilityRule) {
    if rule.native_supported {
        report.native_supported_count += 1;
    }
    if rule.soft_supported {
        report.soft_supported_count += 1;
    }
    if rule.state_command {
        report.state_command_count += 1;
    }
    match rule.planned_outcome {
        PlanOutcome::NativeHardware
        | PlanOutcome::DecomposedHardware
        | PlanOutcome::ConvertThenHardware => report.planned_native_count += 1,
        PlanOutcome::SoftwareOp | PlanOutcome::SoftwareFallback => {
            report.planned_software_count += 1
        }
        PlanOutcome::Unsupported => report.planned_unsupported_count += 1,
    }
    if rule.blocker_mask == 0 {
        report.no_blocker_count += 1;
        return;
    }
    for blocker in [
        CapabilityBlocker::ProfileDisabled,
        CapabilityBlocker::OpUnsupported,
        CapabilityBlocker::SourceFormatUnsupported,
        CapabilityBlocker::TargetFormatUnsupported,
        CapabilityBlocker::BlendModeUnsupported,
        CapabilityBlocker::StateNotEncodable,
        CapabilityBlocker::ResourceNotEncodable,
        CapabilityBlocker::ThreeDStateUnsupported,
        CapabilityBlocker::MaterialUnsupported,
        CapabilityBlocker::VertexLayoutUnsupported,
        CapabilityBlocker::ValidationFailed,
        CapabilityBlocker::TextureFeedbackUnsupported,
        CapabilityBlocker::CommandListUnavailable,
    ] {
        if rule.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            CapabilityBlocker::ProfileDisabled => report.profile_disabled_count += 1,
            CapabilityBlocker::OpUnsupported => report.op_unsupported_count += 1,
            CapabilityBlocker::SourceFormatUnsupported => {
                report.source_format_unsupported_count += 1
            }
            CapabilityBlocker::TargetFormatUnsupported => {
                report.target_format_unsupported_count += 1
            }
            CapabilityBlocker::BlendModeUnsupported => report.blend_mode_unsupported_count += 1,
            CapabilityBlocker::StateNotEncodable => report.state_not_encodable_count += 1,
            CapabilityBlocker::ResourceNotEncodable => report.resource_not_encodable_count += 1,
            CapabilityBlocker::ThreeDStateUnsupported => {
                report.three_d_state_unsupported_count += 1
            }
            CapabilityBlocker::MaterialUnsupported => report.material_unsupported_count += 1,
            CapabilityBlocker::VertexLayoutUnsupported => {
                report.vertex_layout_unsupported_count += 1
            }
            CapabilityBlocker::ValidationFailed => report.validation_failed_count += 1,
            CapabilityBlocker::TextureFeedbackUnsupported => {
                report.texture_feedback_unsupported_count += 1
            }
            CapabilityBlocker::CommandListUnavailable => report.command_list_unavailable_count += 1,
            CapabilityBlocker::None => {}
        }
    }
}

fn build_capability_rules_prepared(
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    capacity: usize,
) -> FgfxResult<CapabilityRuleReport> {
    let mut report = CapabilityRuleReport::new(capacity);
    report.source_pass_overflow = plan.stats.pass_overflow;
    let soft_caps = Caps::soft_reference();
    let mut state = PlannerState::new(target);
    let mut state_stack = Vec::new();

    for (op_index, command) in list.commands.iter().enumerate() {
        let mut rule = capability_rule_for_command(command, &plan.caps, &soft_caps, &state, target);
        rule.graph_pass_index = graph_pass_index;
        rule.op_index = op_index as u32;
        rule.command_kind = command_kind_id(command);
        if let Some((pass_index, pass)) = pass_for_op(plan, op_index as u32) {
            rule.pass_index = pass_index as u32;
            rule.planned_outcome = capability_rule_outcome(plan, Some(pass), &rule);
        } else {
            rule.pass_index = u32::MAX;
            rule.planned_outcome = capability_rule_outcome(plan, None, &rule);
        }

        if report.rules.len() == report.capacity {
            report.rule_overflow = true;
            return Ok(report);
        }
        capability_add_summary(&mut report, &rule);
        report.rules.push(rule);

        if command_is_state(command) {
            state.apply(command, target, &mut state_stack)?;
        }
    }
    Ok(report)
}

fn outcome_for_command(
    command: &Command,
    caps: &Caps,
    backend_kind: PlannedBackend,
    state: &PlannerState,
    target: &Surface,
) -> PlanOutcome {
    let backend_supported = command_supported_by_caps_state(command, caps, state, target);
    let soft_supported =
        command_supported_by_caps_state(command, &Caps::soft_reference(), state, target);

    if backend_supported && backend_kind == PlannedBackend::Native {
        PlanOutcome::NativeHardware
    } else if backend_supported && backend_kind == PlannedBackend::Soft {
        PlanOutcome::SoftwareOp
    } else if !backend_supported && soft_supported {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::Unsupported
    }
}

fn pass_kind_from_outcome(outcome: PlanOutcome) -> RenderPassKind {
    match outcome {
        PlanOutcome::NativeHardware => RenderPassKind::Native,
        PlanOutcome::Unsupported => RenderPassKind::Unsupported,
        _ => RenderPassKind::Software,
    }
}

fn command_has_bounded_fallback(command: &Command, bounds: Rect) -> bool {
    if bounds.is_empty() {
        return false;
    }

    match command {
        Command::GradientRect { .. }
        | Command::MaskBlend { .. }
        | Command::FillPath { .. }
        | Command::StrokePath { .. } => true,
        Command::BlitAffine { blend, .. } => matches!(blend, Blend::SrcOver | Blend::Add),
        _ => false,
    }
}

fn bounded_fallback_uses_non_default_state(
    command: &Command,
    bounds: Rect,
    state: &PlannerState,
    target: &Surface,
) -> bool {
    command_has_bounded_fallback(command, bounds)
        && (state.state.clip != target.bounds()
            || state.state.transform != Transform2d::identity()
            || state.state.opacity != 255)
}

fn fallback_from_outcome(
    command: Option<&Command>,
    caps: &Caps,
    outcome: PlanOutcome,
    bounds: Rect,
    state: &PlannerState,
    target: &Surface,
) -> FallbackKind {
    if outcome != PlanOutcome::SoftwareFallback {
        return FallbackKind::None;
    }

    let Some(command) = command else {
        return FallbackKind::OrderedDirectSoftware;
    };

    if bounded_fallback_uses_non_default_state(command, bounds, state, target) {
        return FallbackKind::OrderedDirectSoftware;
    }

    if !caps.supports_surface_format(target.format)
        || !caps.supports_texture_format(target.format)
        || !caps.supports_blend(command_blend(command))
    {
        return FallbackKind::OrderedDirectSoftware;
    }

    if caps.profile_2d
        && caps.blit
        && caps.filter_nearest
        && command_has_bounded_fallback(command, bounds)
    {
        FallbackKind::IndependentPrerender
    } else {
        FallbackKind::OrderedDirectSoftware
    }
}

fn access_for_pass_kind(kind: RenderPassKind) -> SurfaceState {
    match kind {
        RenderPassKind::Native => SurfaceState::GPU_WRITE,
        RenderPassKind::Software => SurfaceState::CPU_WRITE,
        RenderPassKind::Unsupported => SurfaceState::empty(),
    }
}

fn rect_area(rect: Rect) -> u64 {
    let rect = rect.normalize();
    if rect.is_empty() {
        0
    } else {
        rect.w as u64 * rect.h as u64
    }
}

fn estimate_pass_cost(
    outcome: PlanOutcome,
    op_count: u32,
    bounds: Rect,
    target: &Surface,
    barrier_count: u32,
    fallback: FallbackKind,
) -> CostEstimate {
    let area = rect_area(bounds);
    let bytes = area * target.format.bytes_per_pixel() as u64;
    let mut cost = CostEstimate {
        bus_bytes_read: bytes,
        bus_bytes_written: bytes,
        barrier_count,
        temporary_bytes: if fallback == FallbackKind::IndependentPrerender {
            bytes as u32
        } else {
            0
        },
        command_bytes: op_count * 32,
        ..CostEstimate::default()
    };

    match outcome {
        PlanOutcome::NativeHardware => {
            cost.cpu_cycles = op_count as u64 * 24;
            cost.gpu_cycles = op_count as u64 * 96 + area * 4;
            cost.submit_count = u32::from(op_count > 0);
        }
        PlanOutcome::Unsupported => {
            cost.quality_loss = 1;
        }
        _ => {
            cost.cpu_cycles = op_count as u64 * 96 + area * 10 + barrier_count as u64 * 64;
        }
    }

    cost
}

fn push_render_pass(
    passes: &mut Vec<RenderPass>,
    capacity: usize,
    pass: RenderPass,
    target: &Surface,
) -> bool {
    if let Some(last) = passes.last_mut() {
        if last.outcome == pass.outcome
            && last.fallback == pass.fallback
            && last.first_op + last.op_count == pass.first_op
        {
            last.op_count += pass.op_count;
            last.bounds = last.bounds.union(pass.bounds);
            last.barrier_count += pass.barrier_count;
            last.cost = estimate_pass_cost(
                last.outcome,
                last.op_count,
                last.bounds,
                target,
                last.barrier_count,
                last.fallback,
            );
            return false;
        }
    }

    if passes.len() == capacity {
        return true;
    }

    passes.push(pass);
    false
}

fn build_conservative_pass(
    list: &DisplayList,
    target: &Surface,
    dirty: &Region,
    barrier_count: u32,
    backend_kind: PlannedBackend,
) -> RenderPass {
    let outcome = if backend_kind == PlannedBackend::Native {
        PlanOutcome::SoftwareFallback
    } else {
        PlanOutcome::SoftwareOp
    };
    let mut bounds = dirty.bounds();
    if bounds.is_empty() {
        bounds = target.bounds();
    }

    RenderPass {
        kind: pass_kind_from_outcome(outcome),
        outcome,
        first_op: 0,
        op_count: list.commands.len() as u32,
        bounds,
        cost: estimate_pass_cost(
            outcome,
            list.commands.len() as u32,
            bounds,
            target,
            barrier_count,
            FallbackKind::OrderedDirectSoftware,
        ),
        barrier_first: 0,
        barrier_count,
        fallback: if outcome == PlanOutcome::SoftwareFallback {
            FallbackKind::OrderedDirectSoftware
        } else {
            FallbackKind::None
        },
    }
}

fn build_render_passes(
    list: &DisplayList,
    target: &Surface,
    caps: &Caps,
    backend_kind: PlannedBackend,
    capacity: usize,
    dirty: &Region,
    planned_surface: &mut Surface,
    barriers: &mut BarrierPlan,
) -> (Vec<RenderPass>, bool) {
    let mut passes = if capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(capacity)
    };
    let mut pass_overflow = false;
    let mut current_access = SurfaceState::empty();
    let mut state = PlannerState::new(target);
    let mut state_stack = Vec::new();

    barriers.clear();
    for (index, command) in list.commands.iter().enumerate() {
        if command_is_state(command) {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
                current_access = SurfaceState::empty();
            }
            if state.apply(command, target, &mut state_stack).is_err() {
                pass_overflow = true;
                break;
            }
            continue;
        }

        let outcome = outcome_for_command(command, caps, backend_kind, &state, target);
        let kind = pass_kind_from_outcome(outcome);
        let desired_access = access_for_pass_kind(kind);
        let barrier_first;

        if current_access != desired_access {
            if current_access.0 != 0 {
                planned_surface.commit(current_access);
            }

            barrier_first = barriers.ops.len() as u32;
            planned_surface.prepare(desired_access, barriers);
            current_access = desired_access;
        } else {
            barrier_first = barriers.ops.len() as u32;
        }

        let bounds = command_dirty_bounds_state(command, target, &state);
        let fallback = fallback_from_outcome(Some(command), caps, outcome, bounds, &state, target);
        let pass = RenderPass {
            kind,
            outcome,
            first_op: index as u32,
            op_count: 1,
            bounds,
            cost: estimate_pass_cost(
                outcome,
                1,
                bounds,
                target,
                barriers.ops.len() as u32 - barrier_first,
                fallback,
            ),
            barrier_first,
            barrier_count: barriers.ops.len() as u32 - barrier_first,
            fallback,
        };

        if !pass_overflow && push_render_pass(&mut passes, capacity, pass, target) {
            pass_overflow = true;
        }
    }

    if current_access.0 != 0 {
        planned_surface.commit(current_access);
    }

    if pass_overflow {
        if capacity == 0 {
            passes.clear();
        } else {
            passes.clear();
            passes.push(build_conservative_pass(
                list,
                target,
                dirty,
                barriers.ops.len() as u32,
                backend_kind,
            ));
        }
    }

    (passes, pass_overflow)
}

fn command_chain_kind_from_outcome(outcome: PlanOutcome) -> CommandChainKind {
    match outcome {
        PlanOutcome::NativeHardware
        | PlanOutcome::DecomposedHardware
        | PlanOutcome::ConvertThenHardware => CommandChainKind::NativeHardware,
        PlanOutcome::SoftwareFallback => CommandChainKind::SoftwareFallback,
        PlanOutcome::SoftwareOp => CommandChainKind::SoftwareOp,
        PlanOutcome::Unsupported => CommandChainKind::Unsupported,
    }
}

fn cost_add(dst: &mut CostEstimate, src: &CostEstimate) {
    dst.cpu_cycles += src.cpu_cycles;
    dst.gpu_cycles += src.gpu_cycles;
    dst.bus_bytes_read += src.bus_bytes_read;
    dst.bus_bytes_written += src.bus_bytes_written;
    dst.submit_count += src.submit_count;
    dst.barrier_count += src.barrier_count;
    dst.temporary_bytes += src.temporary_bytes;
    dst.command_bytes += src.command_bytes;
    dst.cache_flush_bytes += src.cache_flush_bytes;
    dst.cache_invalidate_bytes += src.cache_invalidate_bytes;
    dst.quality_loss += src.quality_loss;
}

fn state_command_encodable(command: &Command, caps: &Caps) -> bool {
    match command {
        Command::PushState | Command::PopState | Command::ResetTransform => true,
        Command::ClipRect { .. } => caps.clip,
        Command::SetTransform { transform } | Command::ConcatTransform { transform } => {
            *transform == Transform2d::identity() || caps.transform_2d
        }
        Command::SetOpacity { opacity } => *opacity == 255 || caps.opacity,
        Command::BeginLayer { .. } | Command::EndLayer => caps.layer,
        _ => false,
    }
}

fn command_gap_encodable(list: &DisplayList, caps: &Caps, begin: u32, end: u32) -> bool {
    if begin >= end {
        return true;
    }
    let Some(commands) = list.commands.get(begin as usize..end as usize) else {
        return false;
    };
    commands
        .iter()
        .all(|command| command_is_state(command) && state_command_encodable(command, caps))
}

fn fallback_surface_count_for_pass(plan: &FramePlan, pass_index: u32) -> u32 {
    plan.fallback_surfaces
        .iter()
        .filter(|surface| surface.producer_pass_index == pass_index)
        .count() as u32
}

fn composite_count_for_pass(plan: &FramePlan, pass: &RenderPass) -> u32 {
    let first_op = pass.first_op;
    let end_op = pass.first_op + pass.op_count;
    plan.synthetic_composites
        .iter()
        .filter(|composite| {
            composite.insert_after_op >= first_op && composite.insert_after_op < end_op
        })
        .count() as u32
}

fn chain_break_reason(
    chain: &CommandChain,
    pass: &RenderPass,
    gap_encodable: bool,
) -> CommandChainBreakReason {
    if !gap_encodable {
        return CommandChainBreakReason::StateNotEncodable;
    }
    if pass.outcome == PlanOutcome::Unsupported || pass.kind == RenderPassKind::Unsupported {
        return CommandChainBreakReason::Unsupported;
    }
    if pass.outcome == PlanOutcome::SoftwareFallback {
        return if pass.fallback == FallbackKind::OrderedDirectSoftware {
            CommandChainBreakReason::OrderedSoftware
        } else {
            CommandChainBreakReason::SoftwareFallback
        };
    }
    if pass.barrier_count > 0 {
        return CommandChainBreakReason::BarrierRequired;
    }
    if chain.kind != command_chain_kind_from_outcome(pass.outcome) {
        return CommandChainBreakReason::OutcomeChange;
    }
    if chain.fallback != pass.fallback {
        return CommandChainBreakReason::FallbackKindChange;
    }
    CommandChainBreakReason::None
}

fn count_chain_kind(plan: &mut CommandChainPlan, kind: CommandChainKind) {
    match kind {
        CommandChainKind::NativeHardware => plan.native_hardware_count += 1,
        CommandChainKind::SoftwareFallback => plan.software_fallback_count += 1,
        CommandChainKind::SoftwareOp => plan.software_op_count += 1,
        CommandChainKind::Unsupported => plan.unsupported_count += 1,
    }
}

fn add_pass_to_chain(
    chain_plan: &mut CommandChainPlan,
    chain_index: usize,
    plan: &FramePlan,
    pass: &RenderPass,
    pass_index: u32,
) {
    let end_op = pass.first_op + pass.op_count;
    let surface_count = fallback_surface_count_for_pass(plan, pass_index);
    let composite_count = composite_count_for_pass(plan, pass);
    let chain = &mut chain_plan.chains[chain_index];
    chain.pass_count += 1;
    if end_op > chain.first_op {
        chain.op_count = end_op - chain.first_op;
    }
    chain.barrier_count += pass.barrier_count;
    chain.fallback_surface_count += surface_count;
    chain.synthetic_composite_count += composite_count;
    chain.estimated_submit_count += pass.cost.submit_count;
    cost_add(&mut chain.cost, &pass.cost);
    chain_plan.fallback_surface_count += surface_count;
    chain_plan.synthetic_composite_count += composite_count;
    chain_plan.estimated_submit_count += pass.cost.submit_count;
}

fn build_command_chains_prepared(
    list: &DisplayList,
    plan: &FramePlan,
    chain_capacity: usize,
) -> FgfxResult<CommandChainPlan> {
    let mut chains = CommandChainPlan::new(chain_capacity);
    chains.source_pass_overflow = plan.stats.pass_overflow;

    // Chain analysis consumes prepared passes exactly as produced by planning.
    // It can merge adjacent compatible spans, but it must not reorder commands
    // or rerun caps classification.
    //
    // chain 分析严格消费 planner 已生成的 pass。它可以合并相邻兼容片段，但不能
    // 重排 command，也不能重新做 caps 分类。
    for (pass_index, pass) in plan.passes.iter().enumerate() {
        if pass.op_count > 0
            && (pass.first_op as usize >= list.commands.len()
                || pass.op_count as usize > list.commands.len() - pass.first_op as usize)
        {
            return Err(FgfxError::invalid(
                "prepared command chain pass range is invalid",
            ));
        }

        let kind = command_chain_kind_from_outcome(pass.outcome);
        if !chains.chains.is_empty() {
            let last_index = chains.chains.len() - 1;
            let last_end = {
                let last = &chains.chains[last_index];
                last.first_op + last.op_count
            };
            let gap_encodable = command_gap_encodable(list, &plan.caps, last_end, pass.first_op);
            let reason = chain_break_reason(&chains.chains[last_index], pass, gap_encodable);
            let merge = reason == CommandChainBreakReason::None
                && chains.chains[last_index].kind == kind
                && chains.chains[last_index].fallback == pass.fallback
                && pass.barrier_count == 0
                && pass.first_op >= last_end;

            if merge {
                add_pass_to_chain(&mut chains, last_index, plan, pass, pass_index as u32);
                continue;
            }

            if chains.chains[last_index].break_reason == CommandChainBreakReason::None {
                chains.chains[last_index].break_reason = reason;
            }
        }

        if chains.chains.len() == chain_capacity {
            chains.chain_overflow = true;
            if let Some(last) = chains.chains.last_mut() {
                last.break_reason = CommandChainBreakReason::ChainCapacityOverflow;
            }
            return Ok(chains);
        }

        let estimated_context_restart_count = u32::from(!chains.chains.is_empty());
        chains.estimated_context_restart_count += estimated_context_restart_count;
        chains.chains.push(CommandChain {
            graph_pass_index: 0,
            first_pass: pass_index as u32,
            pass_count: 0,
            first_op: pass.first_op,
            op_count: 0,
            kind,
            break_reason: CommandChainBreakReason::None,
            fallback: pass.fallback,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            estimated_submit_count: 0,
            estimated_context_restart_count,
            cost: CostEstimate::default(),
        });
        let new_index = chains.chains.len() - 1;
        add_pass_to_chain(&mut chains, new_index, plan, pass, pass_index as u32);
        count_chain_kind(&mut chains, kind);
    }

    if chains.source_pass_overflow {
        if let Some(last) = chains.chains.last_mut() {
            if last.break_reason == CommandChainBreakReason::None {
                last.break_reason = CommandChainBreakReason::SourcePlanOverflow;
            }
        }
    }

    Ok(chains)
}

impl CommandChainPlan {
    pub fn build_islands_prepared(&self, plan: &FramePlan) -> FgfxResult<CommandIslandPlan> {
        self.build_islands_prepared_limited(plan, usize::MAX)
    }

    pub fn build_islands_prepared_limited(
        &self,
        plan: &FramePlan,
        island_capacity: usize,
    ) -> FgfxResult<CommandIslandPlan> {
        build_command_islands_prepared(plan, self, island_capacity)
    }

    pub fn build_readiness_prepared(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
    ) -> FgfxResult<CommandChainReadinessPlan> {
        self.build_readiness_prepared_limited(plan, list, islands, usize::MAX)
    }

    pub fn build_readiness_prepared_limited(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness_capacity: usize,
    ) -> FgfxResult<CommandChainReadinessPlan> {
        build_command_chain_readiness_prepared(plan, list, self, islands, readiness_capacity)
    }

    pub fn build_resource_requirements_prepared(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
    ) -> FgfxResult<ResourceRequirementManifest> {
        self.build_resource_requirements_prepared_limited(
            plan,
            list,
            islands,
            readiness,
            usize::MAX,
        )
    }

    pub fn build_resource_requirements_prepared_limited(
        &self,
        plan: &FramePlan,
        list: &DisplayList,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirement_capacity: usize,
    ) -> FgfxResult<ResourceRequirementManifest> {
        build_resource_requirements_prepared(
            plan,
            list,
            self,
            islands,
            readiness,
            requirement_capacity,
        )
    }

    pub fn evaluate_cost_policy_prepared(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        policy: &CostPolicy,
    ) -> FgfxResult<CostPolicyReport> {
        self.evaluate_cost_policy_prepared_limited(
            islands,
            readiness,
            requirements,
            policy,
            usize::MAX,
        )
    }

    pub fn evaluate_cost_policy_prepared_limited(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        policy: &CostPolicy,
        decision_capacity: usize,
    ) -> FgfxResult<CostPolicyReport> {
        evaluate_cost_policy_prepared(
            self,
            islands,
            readiness,
            requirements,
            policy,
            decision_capacity,
        )
    }

    pub fn dry_run_encode_prepared(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        capability_rules: &CapabilityRuleReport,
        cost_policy: &CostPolicyReport,
    ) -> FgfxResult<DryRunEncodeReport> {
        self.dry_run_encode_prepared_limited(
            islands,
            readiness,
            requirements,
            capability_rules,
            cost_policy,
            usize::MAX,
        )
    }

    pub fn dry_run_encode_prepared_limited(
        &self,
        islands: &CommandIslandPlan,
        readiness: &CommandChainReadinessPlan,
        requirements: &ResourceRequirementManifest,
        capability_rules: &CapabilityRuleReport,
        cost_policy: &CostPolicyReport,
        item_capacity: usize,
    ) -> FgfxResult<DryRunEncodeReport> {
        dry_run_encode_prepared(
            self,
            islands,
            readiness,
            requirements,
            capability_rules,
            cost_policy,
            item_capacity,
        )
    }

    pub fn build_fallback_placements_prepared(
        &self,
        plan: &FramePlan,
        islands: &CommandIslandPlan,
        requirements: &ResourceRequirementManifest,
        contracts: &CommandIslandResourceContractPlan,
        abstract_lists: &AbstractCommandListManifest,
    ) -> FgfxResult<FallbackPlacementPlan> {
        self.build_fallback_placements_prepared_limited(
            plan,
            islands,
            requirements,
            contracts,
            abstract_lists,
            usize::MAX,
        )
    }

    pub fn build_fallback_placements_prepared_limited(
        &self,
        plan: &FramePlan,
        islands: &CommandIslandPlan,
        requirements: &ResourceRequirementManifest,
        contracts: &CommandIslandResourceContractPlan,
        abstract_lists: &AbstractCommandListManifest,
        placement_capacity: usize,
    ) -> FgfxResult<FallbackPlacementPlan> {
        build_fallback_placements_prepared(
            plan,
            self,
            islands,
            requirements,
            contracts,
            abstract_lists,
            placement_capacity,
        )
    }
}

impl FallbackPlacementPlan {
    pub fn build_workspace_budget_prepared(
        &self,
        policy: &FallbackWorkspaceBudgetPolicy,
    ) -> FgfxResult<FallbackWorkspaceBudgetReport> {
        self.build_workspace_budget_prepared_limited(policy, usize::MAX)
    }

    pub fn build_workspace_budget_prepared_limited(
        &self,
        policy: &FallbackWorkspaceBudgetPolicy,
        item_capacity: usize,
    ) -> FgfxResult<FallbackWorkspaceBudgetReport> {
        build_fallback_workspace_budget_prepared(self, policy, item_capacity)
    }
}

impl CommandIslandPlan {
    pub fn build_resource_contracts_prepared(
        &self,
        chains: &CommandChainPlan,
        requirements: &ResourceRequirementManifest,
    ) -> FgfxResult<CommandIslandResourceContractPlan> {
        self.build_resource_contracts_prepared_limited(chains, requirements, usize::MAX, usize::MAX)
    }

    pub fn build_resource_contracts_prepared_limited(
        &self,
        chains: &CommandChainPlan,
        requirements: &ResourceRequirementManifest,
        contract_capacity: usize,
        requirement_capacity: usize,
    ) -> FgfxResult<CommandIslandResourceContractPlan> {
        build_island_resource_contracts_prepared(
            chains,
            self,
            requirements,
            contract_capacity,
            requirement_capacity,
        )
    }

    pub fn build_abstract_command_lists_prepared(
        &self,
        list: &DisplayList,
        chains: &CommandChainPlan,
        contracts: &CommandIslandResourceContractPlan,
        dry_run: &DryRunEncodeReport,
    ) -> FgfxResult<AbstractCommandListManifest> {
        self.build_abstract_command_lists_prepared_limited(
            list,
            chains,
            contracts,
            dry_run,
            usize::MAX,
            usize::MAX,
        )
    }

    pub fn build_abstract_command_lists_prepared_limited(
        &self,
        list: &DisplayList,
        chains: &CommandChainPlan,
        contracts: &CommandIslandResourceContractPlan,
        dry_run: &DryRunEncodeReport,
        list_capacity: usize,
        packet_capacity: usize,
    ) -> FgfxResult<AbstractCommandListManifest> {
        build_abstract_command_lists_prepared(
            list,
            chains,
            self,
            contracts,
            dry_run,
            list_capacity,
            packet_capacity,
        )
    }
}

impl AbstractCommandListManifest {
    pub fn build_capacity_splits_prepared(
        &self,
        policy: &CommandListCapacityPolicy,
    ) -> FgfxResult<CommandListSplitPlan> {
        self.build_capacity_splits_prepared_limited(policy, usize::MAX)
    }

    pub fn build_capacity_splits_prepared_limited(
        &self,
        policy: &CommandListCapacityPolicy,
        segment_capacity: usize,
    ) -> FgfxResult<CommandListSplitPlan> {
        build_command_list_capacity_splits_prepared(self, policy, segment_capacity)
    }

    pub fn encode_adapter_prepared<A: AbstractEncodeAdapter + ?Sized>(
        &self,
        splits: &CommandListSplitPlan,
        adapter: &mut A,
    ) -> FgfxResult<EncodeAdapterReport> {
        self.encode_adapter_prepared_limited(splits, adapter, usize::MAX)
    }

    pub fn encode_adapter_prepared_limited<A: AbstractEncodeAdapter + ?Sized>(
        &self,
        splits: &CommandListSplitPlan,
        adapter: &mut A,
        item_capacity: usize,
    ) -> FgfxResult<EncodeAdapterReport> {
        build_encode_adapter_report_prepared(self, splits, adapter, item_capacity)
    }
}

pub trait AbstractEncodeAdapter {
    fn command_list_available(&self) -> bool {
        true
    }

    fn has_segment_begin(&self) -> bool {
        true
    }

    fn has_packet(&self) -> bool {
        true
    }

    fn has_segment_end(&self) -> bool {
        true
    }

    fn segment_begin(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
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
        AbstractEncodeResult::Continue
    }

    fn segment_end(
        &mut self,
        _manifest: &AbstractCommandListManifest,
        _splits: &CommandListSplitPlan,
        _segment_index: u32,
        _segment: &CommandListSplitSegment,
    ) -> AbstractEncodeResult {
        AbstractEncodeResult::Continue
    }
}

fn command_chain_native(chain: Option<&CommandChain>) -> bool {
    matches!(
        chain.map(|chain| chain.kind),
        Some(CommandChainKind::NativeHardware)
    )
}

fn command_chain_fallback(chain: &CommandChain) -> bool {
    chain.kind == CommandChainKind::SoftwareFallback
}

fn composite_bridges_surface(
    plan: &FramePlan,
    surface: &FallbackSurface,
    next_native: &CommandChain,
) -> bool {
    let next_first = next_native.first_pass;
    let next_end = next_native.first_pass + next_native.pass_count;
    if surface.composite_pass_index < next_first || surface.composite_pass_index >= next_end {
        return false;
    }
    plan.synthetic_composites.iter().any(|composite| {
        composite.source_surface_id == surface.id
            && composite.eligible_backend == PlannedBackend::Native
    })
}

fn command_island_bridge_reason(
    plan: &FramePlan,
    fallback: &CommandChain,
    next_native: Option<&CommandChain>,
) -> CommandIslandBreakReason {
    if plan.stats.fallback_surface_overflow || plan.stats.synthetic_composite_overflow {
        return CommandIslandBreakReason::FallbackOverflow;
    }
    if fallback.fallback == FallbackKind::OrderedDirectSoftware {
        return CommandIslandBreakReason::OrderedSoftware;
    }
    if fallback.fallback == FallbackKind::ReadbackRequired {
        return CommandIslandBreakReason::ReadbackRequired;
    }
    let Some(next_native) = next_native else {
        return CommandIslandBreakReason::MissingBridge;
    };
    if fallback.fallback != FallbackKind::IndependentPrerender
        || next_native.kind != CommandChainKind::NativeHardware
    {
        return CommandIslandBreakReason::MissingBridge;
    }

    let pass_end = fallback.first_pass + fallback.pass_count;
    for pass_index in fallback.first_pass..pass_end {
        let mut found_surface = false;
        for surface in plan
            .fallback_surfaces
            .iter()
            .filter(|surface| surface.producer_pass_index == pass_index)
        {
            found_surface = true;
            if !composite_bridges_surface(plan, surface, next_native) {
                return CommandIslandBreakReason::MissingBridge;
            }
        }
        if !found_surface {
            return CommandIslandBreakReason::MissingBridge;
        }
    }

    CommandIslandBreakReason::None
}

fn command_island_native_boundary_reason(
    previous: &CommandChain,
    next: &CommandChain,
) -> CommandIslandBreakReason {
    match previous.break_reason {
        CommandChainBreakReason::ChainCapacityOverflow => CommandIslandBreakReason::ChainOverflow,
        CommandChainBreakReason::SourcePlanOverflow => CommandIslandBreakReason::SourcePlanOverflow,
        CommandChainBreakReason::BarrierRequired if next.barrier_count > 0 => {
            CommandIslandBreakReason::BarrierRequired
        }
        CommandChainBreakReason::BarrierRequired => CommandIslandBreakReason::BarrierRequired,
        CommandChainBreakReason::Unsupported => CommandIslandBreakReason::Unsupported,
        CommandChainBreakReason::OrderedSoftware => CommandIslandBreakReason::OrderedSoftware,
        CommandChainBreakReason::SoftwareFallback | CommandChainBreakReason::StateNotEncodable => {
            CommandIslandBreakReason::MissingBridge
        }
        _ if next.barrier_count > 0 => CommandIslandBreakReason::BarrierRequired,
        _ => CommandIslandBreakReason::None,
    }
}

fn add_chain_to_island(island: &mut CommandIsland, chain: &CommandChain, bridged_fallback: bool) {
    let pass_end = chain.first_pass + chain.pass_count;
    let op_end = chain.first_op + chain.op_count;
    island.chain_count += 1;
    if pass_end > island.first_pass {
        island.pass_count = pass_end - island.first_pass;
    }
    if op_end > island.first_op {
        island.op_count = op_end - island.first_op;
    }
    if chain.kind == CommandChainKind::NativeHardware {
        island.native_chain_count += 1;
    }
    if bridged_fallback {
        island.bridged_fallback_count += chain.pass_count;
    }
    island.fallback_surface_count += chain.fallback_surface_count;
    island.synthetic_composite_count += chain.synthetic_composite_count;
    island.barrier_count += chain.barrier_count;
    cost_add(&mut island.cost, &chain.cost);
}

fn add_island_summary(plan: &mut CommandIslandPlan, island: &CommandIsland) {
    plan.native_island_count += 1;
    if island.bridged_fallback_count > 0 {
        plan.bridged_island_count += 1;
    }
    plan.bridged_fallback_count += island.bridged_fallback_count;
    plan.fallback_surface_count += island.fallback_surface_count;
    plan.synthetic_composite_count += island.synthetic_composite_count;
    plan.barrier_count += island.barrier_count;
    plan.estimated_submit_count += island.estimated_submit_count;
    plan.estimated_context_restart_count += island.estimated_context_restart_count;
}

fn build_command_islands_prepared(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    island_capacity: usize,
) -> FgfxResult<CommandIslandPlan> {
    let mut islands = CommandIslandPlan::new(island_capacity);
    islands.chain_overflow = chains.chain_overflow;
    islands.source_plan_overflow = chains.source_pass_overflow;
    islands.fallback_surface_overflow = plan.stats.fallback_surface_overflow;
    islands.synthetic_composite_overflow = plan.stats.synthetic_composite_overflow;

    let mut index = 0;
    while index < chains.chains.len() {
        let chain = &chains.chains[index];
        if !command_chain_native(Some(chain)) {
            index += 1;
            continue;
        }

        if islands.islands.len() == island_capacity {
            islands.island_overflow = true;
            if let Some(last) = islands.islands.last_mut() {
                last.break_reason = CommandIslandBreakReason::IslandCapacityOverflow;
            }
            return Ok(islands);
        }

        let estimated_context_restart_count = u32::from(!islands.islands.is_empty());
        let mut island = CommandIsland {
            graph_pass_index: chain.graph_pass_index,
            first_chain: index as u32,
            chain_count: 0,
            first_pass: chain.first_pass,
            pass_count: 0,
            first_op: chain.first_op,
            op_count: 0,
            native_chain_count: 0,
            bridged_fallback_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            barrier_count: 0,
            estimated_submit_count: 1,
            estimated_context_restart_count,
            cost: CostEstimate::default(),
            break_reason: CommandIslandBreakReason::None,
        };
        add_chain_to_island(&mut island, chain, false);

        let mut next_index = index + 1;
        while next_index < chains.chains.len() {
            let next = &chains.chains[next_index];
            if command_chain_native(Some(next)) {
                let reason =
                    command_island_native_boundary_reason(&chains.chains[next_index - 1], next);
                if reason != CommandIslandBreakReason::None {
                    island.break_reason = reason;
                    break;
                }
                add_chain_to_island(&mut island, next, false);
                next_index += 1;
                continue;
            }

            if command_chain_fallback(next) {
                let after = chains.chains.get(next_index + 1);
                let reason = command_island_bridge_reason(plan, next, after);
                if reason != CommandIslandBreakReason::None {
                    island.break_reason = reason;
                    break;
                }
                // `command_island_bridge_reason` has already proven `after`
                // exists and is native, so the unwrap documents a checked
                // invariant rather than accepting malformed input.
                //
                // `command_island_bridge_reason` 已确认 `after` 存在且是 native，
                // 所以这里的 unwrap 是已检查不变量的记录，不是接受坏输入。
                add_chain_to_island(&mut island, next, true);
                add_chain_to_island(&mut island, after.expect("bridge validated"), false);
                next_index += 2;
                continue;
            }

            island.break_reason = if next.kind == CommandChainKind::Unsupported {
                CommandIslandBreakReason::Unsupported
            } else {
                CommandIslandBreakReason::OrderedSoftware
            };
            break;
        }

        if next_index >= chains.chains.len()
            && island.break_reason == CommandIslandBreakReason::None
        {
            if chains.chain_overflow {
                island.break_reason = CommandIslandBreakReason::ChainOverflow;
            } else if chains.source_pass_overflow {
                island.break_reason = CommandIslandBreakReason::SourcePlanOverflow;
            }
        }

        add_island_summary(&mut islands, &island);
        islands.islands.push(island);
        index = next_index;
    }

    Ok(islands)
}

fn texture_reads_resource(texture: &Texture) -> bool {
    texture.has_resource_identity()
        || texture
            .surface
            .as_ref()
            .map(Surface::has_resource_identity)
            .unwrap_or(false)
}

fn material_reads_resource(material: &Material) -> bool {
    material.has_resource_identity()
        || material
            .texture
            .as_ref()
            .map(texture_reads_resource)
            .unwrap_or(false)
}

fn mesh_resource_bind_count(mesh: &Mesh) -> u32 {
    u32::from(mesh.has_resource_identity())
        + u32::from(mesh.vertex_buffer.has_resource_identity())
        + mesh
            .index_buffer
            .as_ref()
            .map(|index_buffer| u32::from(index_buffer.has_resource_identity()))
            .unwrap_or(0)
}

fn vertex_array_resource_bind_count(array: &VertexArray) -> u32 {
    array
        .index_buffer
        .as_ref()
        .map(|index_buffer| u32::from(index_buffer.has_resource_identity()))
        .unwrap_or(0)
}

fn command_resource_bind_count(command: &Command) -> u32 {
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            u32::from(src.has_resource_identity())
        }
        Command::MaskBlend { mask, .. } => u32::from(mask.has_resource_identity()),
        Command::DrawVertices { texture, .. } | Command::DrawVerticesTransform { texture, .. } => {
            texture
                .as_ref()
                .map(|texture| u32::from(texture.has_resource_identity()))
                .unwrap_or(0)
        }
        Command::DrawMesh { mesh, texture, .. }
        | Command::DrawMeshTransform { mesh, texture, .. } => {
            mesh_resource_bind_count(mesh)
                + texture
                    .as_ref()
                    .map(|texture| u32::from(texture.has_resource_identity()))
                    .unwrap_or(0)
        }
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. } => {
            u32::from(material_reads_resource(material))
        }
        Command::DrawMeshMaterial { mesh, material, .. }
        | Command::DrawMeshMaterialTransform { mesh, material, .. } => {
            mesh_resource_bind_count(mesh) + u32::from(material_reads_resource(material))
        }
        Command::DrawVertexArray { array, texture, .. }
        | Command::DrawVertexArrayTransform { array, texture, .. } => {
            vertex_array_resource_bind_count(array)
                + texture
                    .as_ref()
                    .map(|texture| u32::from(texture.has_resource_identity()))
                    .unwrap_or(0)
        }
        Command::DrawVertexArrayMaterial {
            array, material, ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            array, material, ..
        } => vertex_array_resource_bind_count(array) + u32::from(material_reads_resource(material)),
        _ => 0,
    }
}

fn command_chain_resource_bind_count(list: &DisplayList, chain: &CommandChain) -> u32 {
    list.commands
        .get(chain.first_op as usize..(chain.first_op + chain.op_count) as usize)
        .map(|commands| commands.iter().map(command_resource_bind_count).sum())
        .unwrap_or(0)
}

fn command_chain_state_change_count(list: &DisplayList, chain: &CommandChain) -> u32 {
    list.commands
        .get(chain.first_op as usize..(chain.first_op + chain.op_count) as usize)
        .map(|commands| {
            commands
                .iter()
                .filter(|command| command_is_state(command))
                .count() as u32
        })
        .unwrap_or(0)
}

fn command_chain_fallback_bridgeable(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    index: usize,
) -> bool {
    if index == 0 || index + 1 >= chains.chains.len() {
        return false;
    }
    let previous = &chains.chains[index - 1];
    let chain = &chains.chains[index];
    let next = chains.chains.get(index + 1);
    command_chain_native(Some(previous))
        && command_chain_fallback(chain)
        && command_island_bridge_reason(plan, chain, next) == CommandIslandBreakReason::None
}

fn command_chain_break_detail(
    chain: &CommandChain,
    fallback_bridgeable: bool,
) -> CommandChainBreakDetail {
    match chain.break_reason {
        CommandChainBreakReason::None => {
            if chain.kind == CommandChainKind::Unsupported {
                CommandChainBreakDetail::UnsupportedOp
            } else if chain.fallback == FallbackKind::ReadbackRequired {
                CommandChainBreakDetail::RequiresCpuReadback
            } else {
                CommandChainBreakDetail::None
            }
        }
        CommandChainBreakReason::Unsupported => CommandChainBreakDetail::UnsupportedOp,
        CommandChainBreakReason::StateNotEncodable => CommandChainBreakDetail::StateNotEncodable,
        CommandChainBreakReason::BarrierRequired => CommandChainBreakDetail::BarrierRequired,
        CommandChainBreakReason::ChainCapacityOverflow
        | CommandChainBreakReason::SourcePlanOverflow => CommandChainBreakDetail::CommandCapacity,
        CommandChainBreakReason::OrderedSoftware => {
            CommandChainBreakDetail::SemanticOrderDependency
        }
        CommandChainBreakReason::SoftwareFallback => {
            if chain.fallback == FallbackKind::ReadbackRequired {
                CommandChainBreakDetail::RequiresCpuReadback
            } else if !fallback_bridgeable {
                CommandChainBreakDetail::FallbackWorkspaceShortage
            } else {
                CommandChainBreakDetail::None
            }
        }
        CommandChainBreakReason::OutcomeChange | CommandChainBreakReason::FallbackKindChange => {
            CommandChainBreakDetail::SemanticOrderDependency
        }
    }
}

fn add_readiness_summary(plan: &mut CommandChainReadinessPlan, item: &CommandChainReadiness) {
    if item.submit_candidate {
        plan.submit_candidate_count += 1;
    }
    if item.fallback_bridgeable {
        plan.fallback_bridgeable_count += 1;
    }
    if item.needs_gpu_read_resource {
        plan.needs_gpu_read_resource_count += 1;
    }
    if item.needs_gpu_write_target {
        plan.needs_gpu_write_target_count += 1;
    }
    if item.needs_upload_handle {
        plan.needs_upload_handle_count += 1;
    }
    if item.needs_barrier {
        plan.needs_barrier_count += 1;
    }
    if item.has_readback_risk {
        plan.readback_risk_count += 1;
    }
    if item.break_detail == CommandChainBreakDetail::UnsupportedOp {
        plan.unsupported_break_count += 1;
    }
    if item.cost_pressure.command_capacity > 0 {
        plan.command_capacity_pressure_count += 1;
    }
}

fn build_command_chain_readiness_prepared(
    plan: &FramePlan,
    list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness_capacity: usize,
) -> FgfxResult<CommandChainReadinessPlan> {
    let mut readiness = CommandChainReadinessPlan::new(readiness_capacity);
    readiness.chain_overflow = chains.chain_overflow || islands.chain_overflow;
    readiness.source_plan_overflow = chains.source_pass_overflow || islands.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if chain.op_count > 0
            && (chain.first_op as usize >= list.commands.len()
                || chain.op_count as usize > list.commands.len() - chain.first_op as usize)
        {
            return Err(FgfxError::invalid("prepared readiness op range is invalid"));
        }
        if chain.pass_count > 0
            && (chain.first_pass as usize >= plan.passes.len()
                || chain.pass_count as usize > plan.passes.len() - chain.first_pass as usize)
        {
            return Err(FgfxError::invalid(
                "prepared readiness pass range is invalid",
            ));
        }
        if readiness.items.len() == readiness_capacity {
            readiness.readiness_overflow = true;
            return Ok(readiness);
        }

        let resource_binds = command_chain_resource_bind_count(list, chain);
        let fallback_bridgeable = command_chain_fallback_bridgeable(plan, chains, chain_index);
        let break_detail = command_chain_break_detail(chain, fallback_bridgeable);
        let needs_barrier = chain.barrier_count > 0
            || chain.break_reason == CommandChainBreakReason::BarrierRequired;
        let has_readback_risk = chain.fallback == FallbackKind::ReadbackRequired
            || break_detail == CommandChainBreakDetail::RequiresCpuReadback;
        let needs_upload_handle = resource_binds > 0;
        let submit_candidate = chain.kind == CommandChainKind::NativeHardware
            && !needs_upload_handle
            && !needs_barrier
            && chain.break_reason != CommandChainBreakReason::ChainCapacityOverflow
            && chain.break_reason != CommandChainBreakReason::SourcePlanOverflow;
        let command_capacity = u32::from(matches!(
            chain.break_reason,
            CommandChainBreakReason::ChainCapacityOverflow
                | CommandChainBreakReason::SourcePlanOverflow
        ));
        let item = CommandChainReadiness {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            kind: chain.kind,
            break_reason: chain.break_reason,
            break_detail,
            needs_gpu_read_resource: resource_binds > 0,
            needs_gpu_write_target: chain.kind == CommandChainKind::NativeHardware,
            needs_upload_handle,
            needs_barrier,
            has_readback_risk,
            fallback_bridgeable,
            submit_candidate,
            cost_pressure: CommandChainCostPressure {
                submit: chain.estimated_submit_count,
                context_restart: chain.estimated_context_restart_count,
                resource_bind: resource_binds,
                state_change: command_chain_state_change_count(list, chain),
                barrier_cache_ownership: chain.barrier_count
                    + u32::from(chain.cost.cache_flush_bytes > 0)
                    + u32::from(chain.cost.cache_invalidate_bytes > 0),
                fallback_allocation: chain.fallback_surface_count,
                fallback_composite: chain.synthetic_composite_count,
                command_capacity,
                ..CommandChainCostPressure::default()
            },
        };
        add_readiness_summary(&mut readiness, &item);
        readiness.items.push(item);
    }

    Ok(readiness)
}

fn command_chain_island_index(islands: &CommandIslandPlan, chain_index: u32) -> u32 {
    islands
        .islands
        .iter()
        .position(|island| {
            chain_index >= island.first_chain
                && chain_index - island.first_chain < island.chain_count
        })
        .map(|index| index as u32)
        .unwrap_or(u32::MAX)
}

fn command_chain_pass_for_op(plan: &FramePlan, chain: &CommandChain, op_index: u32) -> u32 {
    plan.passes
        .iter()
        .enumerate()
        .skip(chain.first_pass as usize)
        .take(chain.pass_count as usize)
        .find(|(_, pass)| op_index >= pass.first_op && op_index - pass.first_op < pass.op_count)
        .map(|(index, _)| index as u32)
        .unwrap_or(chain.first_pass)
}

fn add_resource_requirement_summary(
    manifest: &mut ResourceRequirementManifest,
    item: &ResourceRequirement,
) {
    match item.kind {
        ResourceRequirementKind::GpuReadResource => manifest.gpu_read_resource_count += 1,
        ResourceRequirementKind::GpuWriteTarget => manifest.gpu_write_target_count += 1,
        ResourceRequirementKind::UploadHandle => manifest.upload_handle_count += 1,
        ResourceRequirementKind::Barrier => manifest.barrier_count += 1,
        ResourceRequirementKind::FallbackSurface => manifest.fallback_surface_count += 1,
        ResourceRequirementKind::SyntheticComposite => manifest.synthetic_composite_count += 1,
        ResourceRequirementKind::ReadbackRisk => manifest.readback_risk_count += 1,
    }
    if item.anonymous {
        manifest.anonymous_count += 1;
    }
}

fn push_resource_requirement(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    kind: ResourceRequirementKind,
    resource_id: u64,
    generation: u64,
    anonymous: bool,
    desired_access: SurfaceState,
    completed_access: SurfaceState,
    barrier_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
) -> bool {
    if manifest.items.len() == manifest.capacity {
        manifest.requirement_overflow = true;
        return false;
    }

    let item = ResourceRequirement {
        chain_index,
        island_index,
        graph_pass_index: chain.graph_pass_index,
        pass_index,
        op_index,
        command_kind,
        kind,
        resource_id,
        generation,
        anonymous,
        desired_access,
        completed_access,
        barrier_count,
        fallback_surface_count,
        synthetic_composite_count,
    };
    add_resource_requirement_summary(manifest, &item);
    manifest.items.push(item);
    true
}

fn add_resource_ref_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    resource_id: u64,
    generation: u64,
) -> bool {
    if resource_id == 0 || generation == 0 {
        return true;
    }

    push_resource_requirement(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        ResourceRequirementKind::GpuReadResource,
        resource_id,
        generation,
        false,
        SurfaceState::GPU_READ,
        SurfaceState::empty(),
        0,
        0,
        0,
    ) && push_resource_requirement(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        ResourceRequirementKind::UploadHandle,
        resource_id,
        generation,
        false,
        SurfaceState::GPU_READ,
        SurfaceState::empty(),
        0,
        0,
        0,
    )
}

fn add_surface_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    surface: &Surface,
) -> bool {
    if !surface.has_resource_identity() {
        return true;
    }

    add_resource_ref_requirements(
        manifest,
        chain_index,
        island_index,
        chain,
        pass_index,
        op_index,
        command_kind,
        surface.resource_id,
        surface.generation,
    )
}

fn add_texture_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    texture: &Texture,
) -> bool {
    if texture.has_resource_identity() {
        add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            texture.resource_id,
            texture.generation,
        )
    } else if let Some(surface) = texture.surface.as_ref() {
        add_surface_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            surface,
        )
    } else {
        true
    }
}

fn add_material_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    material: &Material,
) -> bool {
    if material.has_resource_identity() {
        add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            material.resource_id,
            material.generation,
        )
    } else if let Some(texture) = material.texture.as_ref() {
        add_texture_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            texture,
        )
    } else {
        true
    }
}

fn add_mesh_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    mesh: &Mesh,
) -> bool {
    if mesh.has_resource_identity()
        && !add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mesh.resource_id,
            mesh.generation,
        )
    {
        return false;
    }
    if mesh.vertex_buffer.has_resource_identity()
        && !add_resource_ref_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mesh.vertex_buffer.resource_id,
            mesh.vertex_buffer.generation,
        )
    {
        return false;
    }
    if let Some(index_buffer) = mesh.index_buffer.as_ref() {
        if index_buffer.has_resource_identity()
            && !add_resource_ref_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                index_buffer.resource_id,
                index_buffer.generation,
            )
        {
            return false;
        }
    }
    true
}

fn add_vertex_array_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    chain_index: u32,
    island_index: u32,
    chain: &CommandChain,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    array: &VertexArray,
) -> bool {
    if let Some(index_buffer) = array.index_buffer.as_ref() {
        if index_buffer.has_resource_identity() {
            return add_resource_ref_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                index_buffer.resource_id,
                index_buffer.generation,
            );
        }
    }
    true
}

fn add_command_resource_requirements(
    manifest: &mut ResourceRequirementManifest,
    plan: &FramePlan,
    chain: &CommandChain,
    chain_index: u32,
    island_index: u32,
    op_index: u32,
    command: &Command,
) -> bool {
    let pass_index = command_chain_pass_for_op(plan, chain, op_index);
    let command_kind = command_kind_id(command);
    match command {
        Command::Blit { src, .. } | Command::BlitAffine { src, .. } => {
            add_surface_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                src,
            )
        }
        Command::MaskBlend { mask, .. } => add_surface_resource_requirements(
            manifest,
            chain_index,
            island_index,
            chain,
            pass_index,
            op_index,
            command_kind,
            mask,
        ),
        Command::DrawVertices { texture, .. } | Command::DrawVerticesTransform { texture, .. } => {
            texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawMesh { mesh, texture, .. }
        | Command::DrawMeshTransform { mesh, texture, .. } => {
            add_mesh_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                mesh,
            ) && texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. } => {
            add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        Command::DrawMeshMaterial { mesh, material, .. }
        | Command::DrawMeshMaterialTransform { mesh, material, .. } => {
            add_mesh_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                mesh,
            ) && add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        Command::DrawVertexArray { array, texture, .. }
        | Command::DrawVertexArrayTransform { array, texture, .. } => {
            add_vertex_array_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                array,
            ) && texture
                .as_ref()
                .map(|texture| {
                    add_surface_resource_requirements(
                        manifest,
                        chain_index,
                        island_index,
                        chain,
                        pass_index,
                        op_index,
                        command_kind,
                        texture,
                    )
                })
                .unwrap_or(true)
        }
        Command::DrawVertexArrayMaterial {
            array, material, ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            array, material, ..
        } => {
            add_vertex_array_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                array,
            ) && add_material_resource_requirements(
                manifest,
                chain_index,
                island_index,
                chain,
                pass_index,
                op_index,
                command_kind,
                material,
            )
        }
        _ => true,
    }
}

fn build_resource_requirements_prepared(
    plan: &FramePlan,
    list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirement_capacity: usize,
) -> FgfxResult<ResourceRequirementManifest> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared resource requirements need one readiness item per chain",
        ));
    }

    let mut manifest = ResourceRequirementManifest::new(requirement_capacity);
    manifest.readiness_overflow = readiness.readiness_overflow;
    manifest.chain_overflow =
        chains.chain_overflow || islands.chain_overflow || readiness.chain_overflow;
    manifest.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow;
    manifest.fallback_surface_overflow = islands.fallback_surface_overflow;
    manifest.synthetic_composite_overflow = islands.synthetic_composite_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if chain.op_count > 0
            && (chain.first_op as usize >= list.commands.len()
                || chain.op_count as usize > list.commands.len() - chain.first_op as usize)
        {
            return Err(FgfxError::invalid(
                "prepared resource requirement op range is invalid",
            ));
        }
        if chain.pass_count > 0
            && (chain.first_pass as usize >= plan.passes.len()
                || chain.pass_count as usize > plan.passes.len() - chain.first_pass as usize)
        {
            return Err(FgfxError::invalid(
                "prepared resource requirement pass range is invalid",
            ));
        }

        let readiness_item = &readiness.items[chain_index];
        if readiness_item.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared resource requirement readiness index is invalid",
            ));
        }
        let chain_index_u32 = chain_index as u32;
        let island_index = command_chain_island_index(islands, chain_index_u32);
        let pass_index = chain.first_pass;

        if readiness_item.needs_gpu_write_target
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::GpuWriteTarget,
                0,
                0,
                true,
                SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                0,
                0,
            )
        {
            return Ok(manifest);
        }

        for op_index in chain.first_op..chain.first_op + chain.op_count {
            if !add_command_resource_requirements(
                &mut manifest,
                plan,
                chain,
                chain_index_u32,
                island_index,
                op_index,
                &list.commands[op_index as usize],
            ) {
                return Ok(manifest);
            }
        }

        if readiness_item.needs_barrier
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::Barrier,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                if chain.barrier_count > 0 {
                    chain.barrier_count
                } else {
                    1
                },
                0,
                0,
            )
        {
            return Ok(manifest);
        }

        if chain.fallback_surface_count > 0
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::FallbackSurface,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                chain.fallback_surface_count,
                0,
            )
        {
            return Ok(manifest);
        }

        if chain.synthetic_composite_count > 0
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::SyntheticComposite,
                0,
                0,
                true,
                SurfaceState::GPU_READ | SurfaceState::GPU_WRITE,
                SurfaceState::empty(),
                0,
                0,
                chain.synthetic_composite_count,
            )
        {
            return Ok(manifest);
        }

        if readiness_item.has_readback_risk
            && !push_resource_requirement(
                &mut manifest,
                chain_index_u32,
                island_index,
                chain,
                pass_index,
                chain.first_op,
                u32::MAX,
                ResourceRequirementKind::ReadbackRisk,
                0,
                0,
                true,
                SurfaceState::CPU_READ,
                SurfaceState::empty(),
                0,
                0,
                0,
            )
        {
            return Ok(manifest);
        }
    }

    Ok(manifest)
}

fn island_contract_add_blocker(
    contract: &mut CommandIslandResourceContract,
    blocker: CommandIslandContractBlocker,
) {
    if blocker != CommandIslandContractBlocker::None {
        contract.blocker_mask |= blocker.bit();
    }
}

fn island_contract_add_requirement_summary(
    contract: &mut CommandIslandResourceContract,
    requirement: &ResourceRequirement,
) {
    match requirement.kind {
        ResourceRequirementKind::GpuReadResource => contract.gpu_read_resource_count += 1,
        ResourceRequirementKind::GpuWriteTarget => contract.gpu_write_target_count += 1,
        ResourceRequirementKind::UploadHandle => {
            contract.upload_handle_count += 1;
            island_contract_add_blocker(
                contract,
                CommandIslandContractBlocker::MissingUploadHandle,
            );
        }
        ResourceRequirementKind::Barrier => {
            contract.barrier_count += requirement.barrier_count.max(1);
            island_contract_add_blocker(contract, CommandIslandContractBlocker::BarrierRequired);
        }
        ResourceRequirementKind::FallbackSurface => {
            contract.fallback_surface_count += requirement.fallback_surface_count.max(1);
        }
        ResourceRequirementKind::SyntheticComposite => {
            contract.synthetic_composite_count += requirement.synthetic_composite_count.max(1);
        }
        ResourceRequirementKind::ReadbackRisk => {
            contract.readback_risk_count += 1;
            island_contract_add_blocker(contract, CommandIslandContractBlocker::ReadbackRisk);
        }
    }
    if requirement.anonymous {
        contract.anonymous_count += 1;
    }
}

fn island_contract_copy_requirement(
    plan: &mut CommandIslandResourceContractPlan,
    contract: &mut CommandIslandResourceContract,
    source: &ResourceRequirement,
    source_index: u32,
) -> bool {
    if plan.requirements.len() >= plan.requirement_capacity {
        plan.requirement_overflow = true;
        island_contract_add_blocker(
            contract,
            CommandIslandContractBlocker::RequirementCapacityOverflow,
        );
        return false;
    }

    plan.requirements.push(CommandIslandResourceRequirement {
        source_requirement_index: source_index,
        island_index: source.island_index,
        chain_index: source.chain_index,
        graph_pass_index: source.graph_pass_index,
        pass_index: source.pass_index,
        op_index: source.op_index,
        command_kind: source.command_kind,
        kind: source.kind,
        resource_id: source.resource_id,
        generation: source.generation,
        anonymous: source.anonymous,
        desired_access: source.desired_access,
        completed_access: source.completed_access,
        barrier_count: source.barrier_count,
        fallback_surface_count: source.fallback_surface_count,
        synthetic_composite_count: source.synthetic_composite_count,
    });
    contract.requirement_count += 1;
    island_contract_add_requirement_summary(contract, source);
    true
}

fn island_contract_add_source_blockers(
    plan: &CommandIslandResourceContractPlan,
    contract: &mut CommandIslandResourceContract,
) {
    if plan.source_requirement_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::RequirementOverflow);
    }
    if plan.island_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::IslandOverflow);
    }
    if plan.chain_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::ChainOverflow);
    }
    if plan.source_plan_overflow {
        island_contract_add_blocker(contract, CommandIslandContractBlocker::SourcePlanOverflow);
    }
    if plan.fallback_bridge_overflow {
        island_contract_add_blocker(
            contract,
            CommandIslandContractBlocker::FallbackBridgeOverflow,
        );
    }
}

fn island_contract_add_plan_summary(
    plan: &mut CommandIslandResourceContractPlan,
    contract: &CommandIslandResourceContract,
) {
    plan.gpu_read_resource_count += contract.gpu_read_resource_count;
    plan.gpu_write_target_count += contract.gpu_write_target_count;
    plan.upload_handle_count += contract.upload_handle_count;
    plan.barrier_count += contract.barrier_count;
    plan.fallback_surface_count += contract.fallback_surface_count;
    plan.synthetic_composite_count += contract.synthetic_composite_count;
    plan.readback_risk_count += contract.readback_risk_count;
    plan.anonymous_count += contract.anonymous_count;
    if contract.bridge_satisfied {
        plan.bridge_satisfied_count += 1;
    }
    if contract.submit_precondition_satisfied {
        plan.submit_precondition_satisfied_count += 1;
    }
}

fn build_island_resource_contracts_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    requirements: &ResourceRequirementManifest,
    contract_capacity: usize,
    requirement_capacity: usize,
) -> FgfxResult<CommandIslandResourceContractPlan> {
    let mut plan = CommandIslandResourceContractPlan::new(contract_capacity, requirement_capacity);
    plan.source_requirement_overflow = requirements.requirement_overflow;
    plan.island_overflow = islands.island_overflow;
    plan.chain_overflow =
        chains.chain_overflow || islands.chain_overflow || requirements.chain_overflow;
    plan.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || requirements.source_plan_overflow;
    plan.fallback_bridge_overflow = islands.fallback_surface_overflow
        || islands.synthetic_composite_overflow
        || requirements.fallback_surface_overflow
        || requirements.synthetic_composite_overflow;

    for requirement in &requirements.items {
        if requirement.island_index == u32::MAX {
            plan.unassigned_requirement_count += 1;
        } else if requirement.island_index as usize >= islands.islands.len() {
            return Err(FgfxError::invalid(
                "prepared island resource contract requirement island index is invalid",
            ));
        }
    }

    for (island_index, island) in islands.islands.iter().enumerate() {
        if plan.contracts.len() >= plan.capacity {
            plan.contract_overflow = true;
            if let Some(last) = plan.contracts.last_mut() {
                island_contract_add_blocker(
                    last,
                    CommandIslandContractBlocker::ContractCapacityOverflow,
                );
            }
            return Ok(plan);
        }

        let mut contract = CommandIslandResourceContract {
            island_index: island_index as u32,
            graph_pass_index: island.graph_pass_index,
            first_chain: island.first_chain,
            chain_count: island.chain_count,
            first_pass: island.first_pass,
            pass_count: island.pass_count,
            first_op: island.first_op,
            op_count: island.op_count,
            first_requirement: plan.requirements.len() as u32,
            requirement_count: 0,
            gpu_read_resource_count: 0,
            gpu_write_target_count: 0,
            upload_handle_count: 0,
            barrier_count: 0,
            fallback_surface_count: 0,
            synthetic_composite_count: 0,
            readback_risk_count: 0,
            anonymous_count: 0,
            blocker_mask: 0,
            bridge_satisfied: false,
            submit_precondition_satisfied: false,
        };
        island_contract_add_source_blockers(&plan, &mut contract);

        for (source_index, requirement) in requirements.items.iter().enumerate() {
            if requirement.island_index != island_index as u32 {
                continue;
            }
            if !island_contract_copy_requirement(
                &mut plan,
                &mut contract,
                requirement,
                source_index as u32,
            ) {
                break;
            }
        }

        contract.bridge_satisfied = island.bridged_fallback_count == 0
            || (!plan.fallback_bridge_overflow
                && contract.fallback_surface_count >= island.fallback_surface_count
                && contract.synthetic_composite_count >= island.synthetic_composite_count);
        if !contract.bridge_satisfied {
            island_contract_add_blocker(
                &mut contract,
                CommandIslandContractBlocker::MissingFallbackBridge,
            );
        }
        contract.submit_precondition_satisfied = contract.blocker_mask == 0;
        island_contract_add_plan_summary(&mut plan, &contract);
        plan.contracts.push(contract);
    }

    Ok(plan)
}

const COST_POLICY_REASONS: [CostPolicyReason; 20] = [
    CostPolicyReason::RoleExcluded,
    CostPolicyReason::NotNative,
    CostPolicyReason::NotSubmitCandidate,
    CostPolicyReason::MissingUploadHandle,
    CostPolicyReason::BarrierRequired,
    CostPolicyReason::ReadbackRisk,
    CostPolicyReason::FallbackBridgeRequired,
    CostPolicyReason::CostSubmit,
    CostPolicyReason::CostContextRestart,
    CostPolicyReason::CostTargetSwitch,
    CostPolicyReason::CostResourceBind,
    CostPolicyReason::CostStateChange,
    CostPolicyReason::CostBarrierCacheOwnership,
    CostPolicyReason::CostFallbackAllocation,
    CostPolicyReason::CostFallbackComposite,
    CostPolicyReason::CostCommandCapacity,
    CostPolicyReason::ReadinessOverflow,
    CostPolicyReason::ResourceRequirementOverflow,
    CostPolicyReason::ChainOverflow,
    CostPolicyReason::SourcePlanOverflow,
];

fn cost_policy_add_reason(decision: &mut CostPolicyDecision, reason: CostPolicyReason) {
    if reason == CostPolicyReason::None {
        return;
    }
    if decision.primary_reason == CostPolicyReason::None {
        decision.primary_reason = reason;
    }
    decision.reason_mask |= reason.bit();
}

fn cost_policy_requirement_count(
    requirements: &ResourceRequirementManifest,
    chain_index: u32,
) -> u32 {
    requirements
        .items
        .iter()
        .filter(|item| item.chain_index == chain_index)
        .count() as u32
}

fn cost_policy_add_reason_summary(report: &mut CostPolicyReport, reason: CostPolicyReason) {
    match reason {
        CostPolicyReason::None => {}
        CostPolicyReason::RoleExcluded => report.role_excluded_count += 1,
        CostPolicyReason::NotNative => report.not_native_count += 1,
        CostPolicyReason::NotSubmitCandidate => report.not_submit_candidate_count += 1,
        CostPolicyReason::MissingUploadHandle => report.missing_upload_handle_count += 1,
        CostPolicyReason::BarrierRequired => report.barrier_required_count += 1,
        CostPolicyReason::ReadbackRisk => report.readback_risk_count += 1,
        CostPolicyReason::FallbackBridgeRequired => report.fallback_bridge_required_count += 1,
        CostPolicyReason::CostSubmit => report.cost_submit_count += 1,
        CostPolicyReason::CostContextRestart => report.cost_context_restart_count += 1,
        CostPolicyReason::CostTargetSwitch => report.cost_target_switch_count += 1,
        CostPolicyReason::CostResourceBind => report.cost_resource_bind_count += 1,
        CostPolicyReason::CostStateChange => report.cost_state_change_count += 1,
        CostPolicyReason::CostBarrierCacheOwnership => {
            report.cost_barrier_cache_ownership_count += 1
        }
        CostPolicyReason::CostFallbackAllocation => report.cost_fallback_allocation_count += 1,
        CostPolicyReason::CostFallbackComposite => report.cost_fallback_composite_count += 1,
        CostPolicyReason::CostCommandCapacity => report.cost_command_capacity_count += 1,
        CostPolicyReason::ReadinessOverflow => report.readiness_overflow_count += 1,
        CostPolicyReason::ResourceRequirementOverflow => {
            report.resource_requirement_overflow_count += 1
        }
        CostPolicyReason::ChainOverflow => report.chain_overflow_count += 1,
        CostPolicyReason::SourcePlanOverflow => report.source_plan_overflow_count += 1,
    }
}

fn cost_policy_add_summary(report: &mut CostPolicyReport, decision: &CostPolicyDecision) {
    if decision.accepted {
        report.accepted_count += 1;
        return;
    }
    report.blocked_count += 1;
    for reason in COST_POLICY_REASONS {
        if decision.reason_mask & reason.bit() != 0 {
            cost_policy_add_reason_summary(report, reason);
        }
    }
}

fn cost_policy_evaluate_pressure(decision: &mut CostPolicyDecision, policy: &CostPolicy) {
    let pressure = decision.cost_pressure;
    if pressure.submit > policy.max_submit {
        cost_policy_add_reason(decision, CostPolicyReason::CostSubmit);
    }
    if pressure.context_restart > policy.max_context_restart {
        cost_policy_add_reason(decision, CostPolicyReason::CostContextRestart);
    }
    if pressure.target_switch > policy.max_target_switch {
        cost_policy_add_reason(decision, CostPolicyReason::CostTargetSwitch);
    }
    if pressure.resource_bind > policy.max_resource_bind {
        cost_policy_add_reason(decision, CostPolicyReason::CostResourceBind);
    }
    if pressure.state_change > policy.max_state_change {
        cost_policy_add_reason(decision, CostPolicyReason::CostStateChange);
    }
    if pressure.barrier_cache_ownership > policy.max_barrier_cache_ownership {
        cost_policy_add_reason(decision, CostPolicyReason::CostBarrierCacheOwnership);
    }
    if pressure.fallback_allocation > policy.max_fallback_allocation {
        cost_policy_add_reason(decision, CostPolicyReason::CostFallbackAllocation);
    }
    if pressure.fallback_composite > policy.max_fallback_composite {
        cost_policy_add_reason(decision, CostPolicyReason::CostFallbackComposite);
    }
    if pressure.command_capacity > policy.max_command_capacity {
        cost_policy_add_reason(decision, CostPolicyReason::CostCommandCapacity);
    }
}

fn evaluate_cost_policy_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirements: &ResourceRequirementManifest,
    policy: &CostPolicy,
    decision_capacity: usize,
) -> FgfxResult<CostPolicyReport> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared cost policy needs one readiness item per chain",
        ));
    }

    let mut report = CostPolicyReport::new(decision_capacity);
    report.readiness_overflow = readiness.readiness_overflow;
    report.requirement_overflow = requirements.requirement_overflow;
    report.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || readiness.chain_overflow
        || requirements.chain_overflow;
    report.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow
        || requirements.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        let ready = &readiness.items[chain_index];
        if ready.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared cost policy readiness index is invalid",
            ));
        }
        if report.decisions.len() == decision_capacity {
            report.decision_overflow = true;
            return Ok(report);
        }

        let mut decision = CostPolicyDecision {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            original_submit_candidate: ready.submit_candidate,
            accepted: false,
            primary_reason: CostPolicyReason::None,
            reason_mask: 0,
            needs_upload_handle: ready.needs_upload_handle,
            needs_barrier: ready.needs_barrier,
            has_readback_risk: ready.has_readback_risk,
            fallback_bridgeable: ready.fallback_bridgeable,
            resource_requirement_count: cost_policy_requirement_count(
                requirements,
                chain_index as u32,
            ),
            cost_pressure: ready.cost_pressure,
        };

        if !policy.hardware_candidate {
            cost_policy_add_reason(&mut decision, CostPolicyReason::RoleExcluded);
        }
        if chain.kind != CommandChainKind::NativeHardware {
            cost_policy_add_reason(&mut decision, CostPolicyReason::NotNative);
        }
        if !ready.submit_candidate {
            cost_policy_add_reason(&mut decision, CostPolicyReason::NotSubmitCandidate);
        }
        if ready.needs_upload_handle && !policy.allow_missing_upload_handle {
            cost_policy_add_reason(&mut decision, CostPolicyReason::MissingUploadHandle);
        }
        if ready.needs_barrier && !policy.allow_required_barrier {
            cost_policy_add_reason(&mut decision, CostPolicyReason::BarrierRequired);
        }
        if ready.has_readback_risk && !policy.allow_readback_risk {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ReadbackRisk);
        }
        if ready.fallback_bridgeable && !policy.allow_fallback_bridge_dependency {
            cost_policy_add_reason(&mut decision, CostPolicyReason::FallbackBridgeRequired);
        }
        if readiness.readiness_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ReadinessOverflow);
        }
        if requirements.requirement_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ResourceRequirementOverflow);
        }
        if report.chain_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::ChainOverflow);
        }
        if report.source_plan_overflow {
            cost_policy_add_reason(&mut decision, CostPolicyReason::SourcePlanOverflow);
        }
        cost_policy_evaluate_pressure(&mut decision, policy);

        decision.accepted = decision.reason_mask == 0
            && policy.hardware_candidate
            && ready.submit_candidate
            && chain.kind == CommandChainKind::NativeHardware;
        cost_policy_add_summary(&mut report, &decision);
        report.decisions.push(decision);
    }

    Ok(report)
}

fn dry_run_add_blocker(item: &mut DryRunEncodeItem, blocker: DryRunEncodeBlocker) {
    if blocker == DryRunEncodeBlocker::None {
        return;
    }
    if item.primary_blocker == DryRunEncodeBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

fn dry_run_add_blocker_summary(report: &mut DryRunEncodeReport, blocker: DryRunEncodeBlocker) {
    match blocker {
        DryRunEncodeBlocker::None => {}
        DryRunEncodeBlocker::RoleExcluded => report.role_excluded_count += 1,
        DryRunEncodeBlocker::NotNative => report.not_native_count += 1,
        DryRunEncodeBlocker::CostPolicyBlocked => report.cost_policy_blocked_count += 1,
        DryRunEncodeBlocker::MissingUploadHandle => report.missing_upload_handle_count += 1,
        DryRunEncodeBlocker::BarrierRequired => report.barrier_required_count += 1,
        DryRunEncodeBlocker::ReadbackRisk => report.readback_risk_count += 1,
        DryRunEncodeBlocker::FallbackBridgeRequired => report.fallback_bridge_required_count += 1,
        DryRunEncodeBlocker::CapabilityBlocker => report.capability_blocker_count += 1,
        DryRunEncodeBlocker::ResourceRequirementBlocker => {
            report.resource_requirement_blocker_count += 1
        }
        DryRunEncodeBlocker::CommandListUnavailable => report.command_list_unavailable_count += 1,
        DryRunEncodeBlocker::CommandCapacity => report.command_capacity_count += 1,
        DryRunEncodeBlocker::StateNotEncodable => report.state_not_encodable_count += 1,
        DryRunEncodeBlocker::UnsupportedOp => report.unsupported_op_count += 1,
        DryRunEncodeBlocker::ValidationFailed => report.validation_failed_count += 1,
        DryRunEncodeBlocker::SourceOverflow => report.source_overflow_count += 1,
        DryRunEncodeBlocker::ReportOverflow => report.report_overflow_count += 1,
    }
}

fn dry_run_add_cost_reason(item: &mut DryRunEncodeItem, reason: CostPolicyReason) {
    match reason {
        CostPolicyReason::None => {}
        CostPolicyReason::RoleExcluded => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::RoleExcluded)
        }
        CostPolicyReason::NotNative => dry_run_add_blocker(item, DryRunEncodeBlocker::NotNative),
        CostPolicyReason::MissingUploadHandle => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::MissingUploadHandle)
        }
        CostPolicyReason::BarrierRequired => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::BarrierRequired)
        }
        CostPolicyReason::ReadbackRisk => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::ReadbackRisk)
        }
        CostPolicyReason::FallbackBridgeRequired => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::FallbackBridgeRequired)
        }
        CostPolicyReason::CostCommandCapacity => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CommandCapacity)
        }
        CostPolicyReason::ReadinessOverflow
        | CostPolicyReason::ResourceRequirementOverflow
        | CostPolicyReason::ChainOverflow
        | CostPolicyReason::SourcePlanOverflow => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::SourceOverflow)
        }
        CostPolicyReason::NotSubmitCandidate
        | CostPolicyReason::CostSubmit
        | CostPolicyReason::CostContextRestart
        | CostPolicyReason::CostTargetSwitch
        | CostPolicyReason::CostResourceBind
        | CostPolicyReason::CostStateChange
        | CostPolicyReason::CostBarrierCacheOwnership
        | CostPolicyReason::CostFallbackAllocation
        | CostPolicyReason::CostFallbackComposite => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CostPolicyBlocked)
        }
    }
}

fn dry_run_add_capability_blocker(item: &mut DryRunEncodeItem, blocker: CapabilityBlocker) {
    if blocker == CapabilityBlocker::None {
        return;
    }
    dry_run_add_blocker(item, DryRunEncodeBlocker::CapabilityBlocker);
    match blocker {
        CapabilityBlocker::None => {}
        CapabilityBlocker::CommandListUnavailable => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CommandListUnavailable)
        }
        CapabilityBlocker::StateNotEncodable => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::StateNotEncodable)
        }
        CapabilityBlocker::ValidationFailed => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::ValidationFailed)
        }
        CapabilityBlocker::ProfileDisabled
        | CapabilityBlocker::OpUnsupported
        | CapabilityBlocker::SourceFormatUnsupported
        | CapabilityBlocker::TargetFormatUnsupported
        | CapabilityBlocker::BlendModeUnsupported
        | CapabilityBlocker::ResourceNotEncodable
        | CapabilityBlocker::ThreeDStateUnsupported
        | CapabilityBlocker::MaterialUnsupported
        | CapabilityBlocker::VertexLayoutUnsupported
        | CapabilityBlocker::TextureFeedbackUnsupported => {
            dry_run_add_blocker(item, DryRunEncodeBlocker::UnsupportedOp)
        }
    }
}

fn dry_run_add_cost_policy_blockers(item: &mut DryRunEncodeItem, decision: &CostPolicyDecision) {
    if !decision.accepted {
        dry_run_add_blocker(item, DryRunEncodeBlocker::CostPolicyBlocked);
    }
    for reason in COST_POLICY_REASONS {
        if decision.reason_mask & reason.bit() != 0 {
            dry_run_add_cost_reason(item, reason);
        }
    }
}

fn dry_run_requirement_count(requirements: &ResourceRequirementManifest, chain_index: u32) -> u32 {
    requirements
        .items
        .iter()
        .filter(|item| item.chain_index == chain_index)
        .count() as u32
}

fn dry_run_add_requirement_blockers(
    item: &mut DryRunEncodeItem,
    requirements: &ResourceRequirementManifest,
    chain_index: u32,
) {
    for requirement in requirements
        .items
        .iter()
        .filter(|requirement| requirement.chain_index == chain_index)
    {
        match requirement.kind {
            ResourceRequirementKind::UploadHandle => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::MissingUploadHandle);
            }
            ResourceRequirementKind::Barrier => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::BarrierRequired);
            }
            ResourceRequirementKind::ReadbackRisk => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::ResourceRequirementBlocker);
                dry_run_add_blocker(item, DryRunEncodeBlocker::ReadbackRisk);
            }
            ResourceRequirementKind::FallbackSurface
            | ResourceRequirementKind::SyntheticComposite => {
                dry_run_add_blocker(item, DryRunEncodeBlocker::FallbackBridgeRequired);
            }
            ResourceRequirementKind::GpuReadResource | ResourceRequirementKind::GpuWriteTarget => {}
        }
    }
}

fn dry_run_rule_in_chain(rule: &CapabilityRule, chain: &CommandChain) -> bool {
    rule.graph_pass_index == chain.graph_pass_index
        && rule.op_index >= chain.first_op
        && rule.op_index - chain.first_op < chain.op_count
}

fn dry_run_add_capability_blockers(
    item: &mut DryRunEncodeItem,
    rules: &CapabilityRuleReport,
    chain: &CommandChain,
) {
    for rule in rules
        .rules
        .iter()
        .filter(|rule| dry_run_rule_in_chain(rule, chain))
    {
        item.capability_blocker_mask |= rule.blocker_mask;
        if !rule.native_supported {
            dry_run_add_blocker(item, DryRunEncodeBlocker::CapabilityBlocker);
        }
        dry_run_add_capability_blocker(item, rule.primary_blocker);
    }
}

fn dry_run_add_overflow_blockers(item: &mut DryRunEncodeItem, report: &DryRunEncodeReport) {
    if report.readiness_overflow
        || report.requirement_overflow
        || report.capability_rule_overflow
        || report.cost_policy_overflow
        || report.chain_overflow
        || report.source_plan_overflow
    {
        dry_run_add_blocker(item, DryRunEncodeBlocker::SourceOverflow);
    }
}

fn dry_run_add_item_summary(report: &mut DryRunEncodeReport, item: &DryRunEncodeItem) {
    match item.status {
        DryRunEncodeStatus::Encoded => report.encoded_count += 1,
        DryRunEncodeStatus::Blocked => report.blocked_count += 1,
        DryRunEncodeStatus::Skipped => report.skipped_count += 1,
    }
    for blocker in [
        DryRunEncodeBlocker::RoleExcluded,
        DryRunEncodeBlocker::NotNative,
        DryRunEncodeBlocker::CostPolicyBlocked,
        DryRunEncodeBlocker::MissingUploadHandle,
        DryRunEncodeBlocker::BarrierRequired,
        DryRunEncodeBlocker::ReadbackRisk,
        DryRunEncodeBlocker::FallbackBridgeRequired,
        DryRunEncodeBlocker::CapabilityBlocker,
        DryRunEncodeBlocker::ResourceRequirementBlocker,
        DryRunEncodeBlocker::CommandListUnavailable,
        DryRunEncodeBlocker::CommandCapacity,
        DryRunEncodeBlocker::StateNotEncodable,
        DryRunEncodeBlocker::UnsupportedOp,
        DryRunEncodeBlocker::ValidationFailed,
        DryRunEncodeBlocker::SourceOverflow,
        DryRunEncodeBlocker::ReportOverflow,
    ] {
        if item.blocker_mask & blocker.bit() != 0 {
            dry_run_add_blocker_summary(report, blocker);
        }
    }
    report.estimated_command_count += item.estimated_command_count;
    report.estimated_command_bytes += item.estimated_command_bytes;
}

fn dry_run_encode_prepared(
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    readiness: &CommandChainReadinessPlan,
    requirements: &ResourceRequirementManifest,
    capability_rules: &CapabilityRuleReport,
    cost_policy: &CostPolicyReport,
    item_capacity: usize,
) -> FgfxResult<DryRunEncodeReport> {
    if readiness.items.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared dry-run encode needs one readiness item per chain",
        ));
    }
    if cost_policy.decisions.len() != chains.chains.len() {
        return Err(FgfxError::invalid(
            "prepared dry-run encode needs one cost-policy decision per chain",
        ));
    }

    let mut report = DryRunEncodeReport::new(item_capacity);
    report.readiness_overflow = readiness.readiness_overflow;
    report.requirement_overflow = requirements.requirement_overflow;
    report.capability_rule_overflow = capability_rules.rule_overflow;
    report.cost_policy_overflow = cost_policy.decision_overflow;
    report.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || readiness.chain_overflow
        || requirements.chain_overflow
        || cost_policy.chain_overflow;
    report.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || readiness.source_plan_overflow
        || requirements.source_plan_overflow
        || capability_rules.source_pass_overflow
        || cost_policy.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        let ready = &readiness.items[chain_index];
        let decision = &cost_policy.decisions[chain_index];
        if ready.chain_index != chain_index as u32 || decision.chain_index != chain_index as u32 {
            return Err(FgfxError::invalid(
                "prepared dry-run encode chain indexes are invalid",
            ));
        }
        if report.items.len() == item_capacity {
            report.item_overflow = true;
            report.report_overflow_count += 1;
            return Ok(report);
        }

        let mut item = DryRunEncodeItem {
            chain_index: chain_index as u32,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            status: DryRunEncodeStatus::Skipped,
            primary_blocker: DryRunEncodeBlocker::None,
            blocker_mask: 0,
            cost_policy_accepted: decision.accepted,
            cost_policy_reason_mask: decision.reason_mask,
            capability_blocker_mask: 0,
            resource_requirement_count: dry_run_requirement_count(requirements, chain_index as u32),
            estimated_command_count: chain.op_count
                + chain.barrier_count
                + chain.fallback_surface_count
                + chain.synthetic_composite_count
                + decision.cost_pressure.resource_bind
                + decision.cost_pressure.state_change,
            estimated_command_bytes: 0,
            cost_pressure: decision.cost_pressure,
        };
        item.estimated_command_bytes = item.estimated_command_count * 16;

        dry_run_add_cost_policy_blockers(&mut item, decision);
        dry_run_add_requirement_blockers(&mut item, requirements, chain_index as u32);
        dry_run_add_capability_blockers(&mut item, capability_rules, chain);
        dry_run_add_overflow_blockers(&mut item, &report);

        let role_excluded = item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0;
        let not_native = chain.kind != CommandChainKind::NativeHardware
            || item.blocker_mask & DryRunEncodeBlocker::NotNative.bit() != 0;
        item.status = if item.blocker_mask == 0
            && decision.accepted
            && chain.kind == CommandChainKind::NativeHardware
        {
            DryRunEncodeStatus::Encoded
        } else if role_excluded || not_native {
            DryRunEncodeStatus::Skipped
        } else {
            DryRunEncodeStatus::Blocked
        };

        dry_run_add_item_summary(&mut report, &item);
        report.items.push(item);
    }

    Ok(report)
}

const ABSTRACT_COMMAND_LIST_BLOCKERS: [AbstractCommandListBlocker; 13] = [
    AbstractCommandListBlocker::RoleExcluded,
    AbstractCommandListBlocker::DryRunNotEncoded,
    AbstractCommandListBlocker::MissingUploadHandle,
    AbstractCommandListBlocker::BarrierRequired,
    AbstractCommandListBlocker::ReadbackRisk,
    AbstractCommandListBlocker::FallbackBridgeRequired,
    AbstractCommandListBlocker::CapabilityBlocker,
    AbstractCommandListBlocker::ResourceContractBlocker,
    AbstractCommandListBlocker::CommandListUnavailable,
    AbstractCommandListBlocker::CommandCapacity,
    AbstractCommandListBlocker::SourceOverflow,
    AbstractCommandListBlocker::ListCapacityOverflow,
    AbstractCommandListBlocker::PacketCapacityOverflow,
];

fn abstract_list_add_blocker(list: &mut AbstractCommandList, blocker: AbstractCommandListBlocker) {
    if blocker == AbstractCommandListBlocker::None {
        return;
    }
    if list.primary_blocker == AbstractCommandListBlocker::None {
        list.primary_blocker = blocker;
    }
    list.blocker_mask |= blocker.bit();
}

fn abstract_packet_kind_from_requirement(
    kind: ResourceRequirementKind,
) -> AbstractCommandPacketKind {
    match kind {
        ResourceRequirementKind::GpuWriteTarget => AbstractCommandPacketKind::BindTarget,
        ResourceRequirementKind::GpuReadResource | ResourceRequirementKind::UploadHandle => {
            AbstractCommandPacketKind::BindResource
        }
        ResourceRequirementKind::Barrier => AbstractCommandPacketKind::Barrier,
        ResourceRequirementKind::FallbackSurface => AbstractCommandPacketKind::FallbackSurface,
        ResourceRequirementKind::SyntheticComposite => AbstractCommandPacketKind::FallbackComposite,
        ResourceRequirementKind::ReadbackRisk => AbstractCommandPacketKind::ReadbackBlocker,
    }
}

fn abstract_list_add_packet_summary(
    manifest: &mut AbstractCommandListManifest,
    list: &mut AbstractCommandList,
    kind: AbstractCommandPacketKind,
) {
    match kind {
        AbstractCommandPacketKind::BindTarget => {
            list.bind_target_count += 1;
            manifest.bind_target_count += 1;
        }
        AbstractCommandPacketKind::BindResource => {
            list.bind_resource_count += 1;
            manifest.bind_resource_count += 1;
        }
        AbstractCommandPacketKind::Barrier => {
            list.barrier_count += 1;
            manifest.barrier_count += 1;
        }
        AbstractCommandPacketKind::Command => {
            list.command_count += 1;
            manifest.command_count += 1;
        }
        AbstractCommandPacketKind::FallbackSurface => {
            list.fallback_surface_count += 1;
            manifest.fallback_surface_count += 1;
        }
        AbstractCommandPacketKind::FallbackComposite => {
            list.fallback_composite_count += 1;
            manifest.fallback_composite_count += 1;
        }
        AbstractCommandPacketKind::ReadbackBlocker => {
            list.readback_blocker_count += 1;
            manifest.readback_blocker_count += 1;
        }
    }
    list.packet_count += 1;
    list.estimated_packet_count += 1;
    list.estimated_packet_bytes += 16;
    manifest.estimated_packet_count += 1;
    manifest.estimated_packet_bytes += 16;
}

#[allow(clippy::too_many_arguments)]
fn abstract_list_add_packet(
    manifest: &mut AbstractCommandListManifest,
    list: &mut AbstractCommandList,
    kind: AbstractCommandPacketKind,
    island_index: u32,
    chain_index: u32,
    graph_pass_index: u32,
    pass_index: u32,
    op_index: u32,
    command_kind: u32,
    source_requirement_index: u32,
    resource_id: u64,
    generation: u64,
    anonymous: bool,
    desired_access: SurfaceState,
    completed_access: SurfaceState,
) -> bool {
    if manifest.packets.len() >= manifest.packet_capacity {
        manifest.packet_overflow = true;
        abstract_list_add_blocker(list, AbstractCommandListBlocker::PacketCapacityOverflow);
        return false;
    }

    let packet = AbstractCommandPacket {
        list_index: manifest.lists.len() as u32,
        island_index,
        chain_index,
        graph_pass_index,
        pass_index,
        op_index,
        command_kind,
        source_requirement_index,
        kind,
        resource_id,
        generation,
        anonymous,
        desired_access,
        completed_access,
    };
    manifest.packets.push(packet);
    abstract_list_add_packet_summary(manifest, list, kind);
    true
}

fn abstract_list_add_contract_blockers(list: &mut AbstractCommandList, mask: u32) {
    if mask == 0 {
        return;
    }

    abstract_list_add_blocker(list, AbstractCommandListBlocker::ResourceContractBlocker);
    if mask & CommandIslandContractBlocker::MissingUploadHandle.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::MissingUploadHandle);
    }
    if mask & CommandIslandContractBlocker::BarrierRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::BarrierRequired);
    }
    if mask & CommandIslandContractBlocker::ReadbackRisk.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ReadbackRisk);
    }
    if mask
        & (CommandIslandContractBlocker::MissingFallbackBridge.bit()
            | CommandIslandContractBlocker::FallbackBridgeOverflow.bit())
        != 0
    {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::FallbackBridgeRequired);
    }
    if mask
        & (CommandIslandContractBlocker::RequirementOverflow.bit()
            | CommandIslandContractBlocker::IslandOverflow.bit()
            | CommandIslandContractBlocker::ChainOverflow.bit()
            | CommandIslandContractBlocker::SourcePlanOverflow.bit()
            | CommandIslandContractBlocker::ContractCapacityOverflow.bit()
            | CommandIslandContractBlocker::RequirementCapacityOverflow.bit())
        != 0
    {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
    }
}

fn abstract_list_add_dry_run_blockers(
    list: &mut AbstractCommandList,
    dry_run: Option<&DryRunEncodeItem>,
) {
    let Some(item) = dry_run else {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
        abstract_list_add_blocker(list, AbstractCommandListBlocker::DryRunNotEncoded);
        return;
    };

    if item.status != DryRunEncodeStatus::Encoded {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::DryRunNotEncoded);
    }
    if item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::RoleExcluded);
    }
    if item.blocker_mask & DryRunEncodeBlocker::MissingUploadHandle.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::MissingUploadHandle);
    }
    if item.blocker_mask & DryRunEncodeBlocker::BarrierRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::BarrierRequired);
    }
    if item.blocker_mask & DryRunEncodeBlocker::ReadbackRisk.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ReadbackRisk);
    }
    if item.blocker_mask & DryRunEncodeBlocker::FallbackBridgeRequired.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::FallbackBridgeRequired);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CapabilityBlocker.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CapabilityBlocker);
    }
    if item.blocker_mask & DryRunEncodeBlocker::ResourceRequirementBlocker.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::ResourceContractBlocker);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CommandListUnavailable.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CommandListUnavailable);
    }
    if item.blocker_mask & DryRunEncodeBlocker::CommandCapacity.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::CommandCapacity);
    }
    if item.blocker_mask & DryRunEncodeBlocker::SourceOverflow.bit() != 0 {
        abstract_list_add_blocker(list, AbstractCommandListBlocker::SourceOverflow);
    }
}

fn abstract_list_add_manifest_summary(
    manifest: &mut AbstractCommandListManifest,
    list: &AbstractCommandList,
) {
    match list.status {
        AbstractCommandListStatus::Ready => manifest.ready_count += 1,
        AbstractCommandListStatus::Blocked => manifest.blocked_count += 1,
        AbstractCommandListStatus::Skipped => manifest.skipped_count += 1,
    }
    if list.ready_for_future_submit {
        manifest.ready_for_future_submit_count += 1;
    }

    for blocker in ABSTRACT_COMMAND_LIST_BLOCKERS {
        if list.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            AbstractCommandListBlocker::None => {}
            AbstractCommandListBlocker::RoleExcluded => manifest.role_excluded_count += 1,
            AbstractCommandListBlocker::DryRunNotEncoded => manifest.dry_run_not_encoded_count += 1,
            AbstractCommandListBlocker::MissingUploadHandle => {
                manifest.missing_upload_handle_count += 1
            }
            AbstractCommandListBlocker::BarrierRequired => manifest.barrier_required_count += 1,
            AbstractCommandListBlocker::ReadbackRisk => manifest.readback_risk_count += 1,
            AbstractCommandListBlocker::FallbackBridgeRequired => {
                manifest.fallback_bridge_required_count += 1
            }
            AbstractCommandListBlocker::CapabilityBlocker => manifest.capability_blocker_count += 1,
            AbstractCommandListBlocker::ResourceContractBlocker => {
                manifest.resource_contract_blocker_count += 1
            }
            AbstractCommandListBlocker::CommandListUnavailable => {
                manifest.command_list_unavailable_count += 1
            }
            AbstractCommandListBlocker::CommandCapacity => manifest.command_capacity_count += 1,
            AbstractCommandListBlocker::SourceOverflow => manifest.source_overflow_count += 1,
            AbstractCommandListBlocker::ListCapacityOverflow => {
                manifest.list_capacity_overflow_count += 1
            }
            AbstractCommandListBlocker::PacketCapacityOverflow => {
                manifest.packet_capacity_overflow_count += 1
            }
        }
    }
}

fn build_abstract_command_lists_prepared(
    display_list: &DisplayList,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    contracts: &CommandIslandResourceContractPlan,
    dry_run: &DryRunEncodeReport,
    list_capacity: usize,
    packet_capacity: usize,
) -> FgfxResult<AbstractCommandListManifest> {
    let mut manifest = AbstractCommandListManifest::new(list_capacity, packet_capacity);
    manifest.contract_overflow = contracts.contract_overflow
        || contracts.requirement_overflow
        || contracts.source_requirement_overflow
        || contracts.island_overflow
        || contracts.fallback_bridge_overflow;
    manifest.dry_run_overflow = dry_run.item_overflow
        || dry_run.readiness_overflow
        || dry_run.requirement_overflow
        || dry_run.capability_rule_overflow
        || dry_run.cost_policy_overflow;
    manifest.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || contracts.chain_overflow
        || dry_run.chain_overflow;
    manifest.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || contracts.source_plan_overflow
        || dry_run.source_plan_overflow;

    for contract in &contracts.contracts {
        if contract.island_index as usize >= islands.islands.len() {
            return Err(FgfxError::invalid(
                "prepared abstract command list contract island index is invalid",
            ));
        }
        if contract.first_requirement as usize + contract.requirement_count as usize
            > contracts.requirements.len()
        {
            return Err(FgfxError::invalid(
                "prepared abstract command list requirement range is invalid",
            ));
        }
        if contract.first_chain as usize + contract.chain_count as usize > chains.chains.len() {
            return Err(FgfxError::invalid(
                "prepared abstract command list chain range is invalid",
            ));
        }
    }

    for contract in &contracts.contracts {
        if manifest.lists.len() >= manifest.list_capacity {
            manifest.list_overflow = true;
            if let Some(last) = manifest.lists.last_mut() {
                abstract_list_add_blocker(last, AbstractCommandListBlocker::ListCapacityOverflow);
            }
            return Ok(manifest);
        }

        let mut list = AbstractCommandList {
            island_index: contract.island_index,
            graph_pass_index: contract.graph_pass_index,
            first_chain: contract.first_chain,
            chain_count: contract.chain_count,
            first_pass: contract.first_pass,
            pass_count: contract.pass_count,
            first_op: contract.first_op,
            op_count: contract.op_count,
            first_packet: manifest.packets.len() as u32,
            packet_count: 0,
            status: AbstractCommandListStatus::Skipped,
            primary_blocker: AbstractCommandListBlocker::None,
            blocker_mask: 0,
            ready_for_future_submit: false,
            bind_target_count: 0,
            bind_resource_count: 0,
            barrier_count: 0,
            command_count: 0,
            fallback_surface_count: 0,
            fallback_composite_count: 0,
            readback_blocker_count: 0,
            estimated_packet_count: 0,
            estimated_packet_bytes: 0,
        };

        abstract_list_add_contract_blockers(&mut list, contract.blocker_mask);
        if manifest.contract_overflow
            || manifest.chain_overflow
            || manifest.source_plan_overflow
            || manifest.dry_run_overflow
        {
            abstract_list_add_blocker(&mut list, AbstractCommandListBlocker::SourceOverflow);
        }

        for offset in 0..contract.requirement_count as usize {
            let requirement = &contracts.requirements[contract.first_requirement as usize + offset];
            if requirement.island_index != contract.island_index {
                return Err(FgfxError::invalid(
                    "prepared abstract command list requirement island index is invalid",
                ));
            }
            let kind = abstract_packet_kind_from_requirement(requirement.kind);
            if !abstract_list_add_packet(
                &mut manifest,
                &mut list,
                kind,
                contract.island_index,
                requirement.chain_index,
                requirement.graph_pass_index,
                requirement.pass_index,
                requirement.op_index,
                requirement.command_kind,
                requirement.source_requirement_index,
                requirement.resource_id,
                requirement.generation,
                requirement.anonymous,
                requirement.desired_access,
                requirement.completed_access,
            ) {
                break;
            }
        }

        let mut role_excluded = false;
        let mut all_native_encoded = true;
        let mut any_native = false;
        for offset in 0..contract.chain_count as usize {
            let chain_index = contract.first_chain as usize + offset;
            let chain = &chains.chains[chain_index];
            if chain.kind != CommandChainKind::NativeHardware {
                continue;
            }

            any_native = true;
            let dry = dry_run.items.get(chain_index);
            if !dry
                .map(|item| {
                    item.chain_index == chain_index as u32
                        && item.status == DryRunEncodeStatus::Encoded
                })
                .unwrap_or(false)
            {
                all_native_encoded = false;
            }
            if dry
                .map(|item| item.blocker_mask & DryRunEncodeBlocker::RoleExcluded.bit() != 0)
                .unwrap_or(false)
            {
                role_excluded = true;
            }
            abstract_list_add_dry_run_blockers(&mut list, dry);

            for op_offset in 0..chain.op_count as usize {
                let op_index = chain.first_op as usize + op_offset;
                let command = display_list.commands.get(op_index).ok_or_else(|| {
                    FgfxError::invalid("prepared abstract command list command range is invalid")
                })?;
                if !abstract_list_add_packet(
                    &mut manifest,
                    &mut list,
                    AbstractCommandPacketKind::Command,
                    contract.island_index,
                    chain_index as u32,
                    chain.graph_pass_index,
                    chain.first_pass,
                    op_index as u32,
                    command_kind_id(command),
                    u32::MAX,
                    0,
                    0,
                    true,
                    SurfaceState::empty(),
                    SurfaceState::empty(),
                ) {
                    break;
                }
            }
        }

        list.ready_for_future_submit = any_native
            && all_native_encoded
            && contract.submit_precondition_satisfied
            && list.blocker_mask == 0;
        list.status = if list.ready_for_future_submit {
            AbstractCommandListStatus::Ready
        } else if role_excluded || !any_native {
            AbstractCommandListStatus::Skipped
        } else {
            AbstractCommandListStatus::Blocked
        };

        abstract_list_add_manifest_summary(&mut manifest, &list);
        manifest.lists.push(list);
    }

    Ok(manifest)
}

const COMMAND_LIST_SPLIT_BLOCKERS: [CommandListSplitBlocker; 5] = [
    CommandListSplitBlocker::SourceBlocked,
    CommandListSplitBlocker::SourceSkipped,
    CommandListSplitBlocker::InvalidPolicy,
    CommandListSplitBlocker::SourceOverflow,
    CommandListSplitBlocker::SegmentCapacityOverflow,
];

fn command_list_split_add_blocker(
    segment: &mut CommandListSplitSegment,
    blocker: CommandListSplitBlocker,
) {
    if blocker == CommandListSplitBlocker::None {
        return;
    }
    if segment.primary_blocker == CommandListSplitBlocker::None {
        segment.primary_blocker = blocker;
    }
    segment.blocker_mask |= blocker.bit();
}

fn command_list_split_policy_valid(policy: &CommandListCapacityPolicy) -> bool {
    policy.max_packets > 0
        && policy.max_command_packets > 0
        && policy.max_barrier_packets > 0
        && policy.max_bind_packets > 0
        && policy.max_fallback_bridge_packets > 0
        && policy.max_estimated_bytes > 0
}

fn command_list_split_packet_counts(
    segment: &mut CommandListSplitSegment,
    kind: AbstractCommandPacketKind,
) {
    match kind {
        AbstractCommandPacketKind::BindTarget => segment.bind_target_count += 1,
        AbstractCommandPacketKind::BindResource => segment.bind_resource_count += 1,
        AbstractCommandPacketKind::Barrier => segment.barrier_count += 1,
        AbstractCommandPacketKind::Command => segment.command_count += 1,
        AbstractCommandPacketKind::FallbackSurface => segment.fallback_surface_count += 1,
        AbstractCommandPacketKind::FallbackComposite => segment.fallback_composite_count += 1,
        AbstractCommandPacketKind::ReadbackBlocker => segment.readback_blocker_count += 1,
    }
    segment.packet_count += 1;
    segment.estimated_packet_count += 1;
    segment.estimated_packet_bytes += 16;
}

fn command_list_split_would_exceed(
    segment: &CommandListSplitSegment,
    kind: AbstractCommandPacketKind,
    policy: &CommandListCapacityPolicy,
) -> Option<CommandListSplitReason> {
    let bind_count = segment.bind_target_count
        + segment.bind_resource_count
        + matches!(
            kind,
            AbstractCommandPacketKind::BindTarget | AbstractCommandPacketKind::BindResource
        ) as u32;
    let fallback_bridge_count = segment.fallback_surface_count
        + segment.fallback_composite_count
        + matches!(
            kind,
            AbstractCommandPacketKind::FallbackSurface
                | AbstractCommandPacketKind::FallbackComposite
        ) as u32;
    let command_count = segment.command_count + (kind == AbstractCommandPacketKind::Command) as u32;
    let barrier_count = segment.barrier_count + (kind == AbstractCommandPacketKind::Barrier) as u32;

    if segment.packet_count + 1 > policy.max_packets {
        return Some(CommandListSplitReason::PacketCapacity);
    }
    if command_count > policy.max_command_packets {
        return Some(CommandListSplitReason::CommandCapacity);
    }
    if barrier_count > policy.max_barrier_packets {
        return Some(CommandListSplitReason::BarrierCapacity);
    }
    if bind_count > policy.max_bind_packets {
        return Some(CommandListSplitReason::BindCapacity);
    }
    if fallback_bridge_count > policy.max_fallback_bridge_packets {
        return Some(CommandListSplitReason::FallbackBridgeCapacity);
    }
    if segment.estimated_packet_bytes + 16 > policy.max_estimated_bytes {
        return Some(CommandListSplitReason::ByteCapacity);
    }
    None
}

fn command_list_split_new_segment(
    source_list: &AbstractCommandList,
    source_list_index: u32,
    first_packet: u32,
    continuation_index: u32,
    reason: CommandListSplitReason,
) -> CommandListSplitSegment {
    CommandListSplitSegment {
        source_list_index,
        island_index: source_list.island_index,
        graph_pass_index: source_list.graph_pass_index,
        first_chain: source_list.first_chain,
        chain_count: source_list.chain_count,
        first_pass: source_list.first_pass,
        pass_count: source_list.pass_count,
        first_op: source_list.first_op,
        op_count: source_list.op_count,
        first_packet,
        packet_count: 0,
        status: CommandListSplitStatus::Blocked,
        split_reason: reason,
        primary_blocker: CommandListSplitBlocker::None,
        blocker_mask: 0,
        ready_for_future_submit: false,
        continuation_index,
        rebind_target_needed: continuation_index > 0 && source_list.bind_target_count > 0,
        rebind_resources_needed: continuation_index > 0 && source_list.bind_resource_count > 0,
        bind_target_count: 0,
        bind_resource_count: 0,
        barrier_count: 0,
        command_count: 0,
        fallback_surface_count: 0,
        fallback_composite_count: 0,
        readback_blocker_count: 0,
        estimated_packet_count: 0,
        estimated_packet_bytes: 0,
    }
}

fn command_list_split_add_summary(
    plan: &mut CommandListSplitPlan,
    segment: &CommandListSplitSegment,
) {
    match segment.status {
        CommandListSplitStatus::Ready => plan.ready_count += 1,
        CommandListSplitStatus::Blocked => plan.blocked_count += 1,
        CommandListSplitStatus::Skipped => plan.skipped_count += 1,
    }
    if segment.ready_for_future_submit {
        plan.ready_for_future_submit_count += 1;
    }
    if segment.continuation_index > 0 {
        plan.continuation_count += 1;
    }
    if segment.rebind_target_needed {
        plan.rebind_target_count += 1;
    }
    if segment.rebind_resources_needed {
        plan.rebind_resources_count += 1;
    }
    plan.bind_target_count += segment.bind_target_count;
    plan.bind_resource_count += segment.bind_resource_count;
    plan.barrier_count += segment.barrier_count;
    plan.command_count += segment.command_count;
    plan.fallback_surface_count += segment.fallback_surface_count;
    plan.fallback_composite_count += segment.fallback_composite_count;
    plan.readback_blocker_count += segment.readback_blocker_count;
    plan.estimated_packet_count += segment.estimated_packet_count;
    plan.estimated_packet_bytes += segment.estimated_packet_bytes;

    match segment.split_reason {
        CommandListSplitReason::PacketCapacity => {
            plan.split_count += 1;
            plan.packet_capacity_split_count += 1;
        }
        CommandListSplitReason::CommandCapacity => {
            plan.split_count += 1;
            plan.command_capacity_split_count += 1;
        }
        CommandListSplitReason::BarrierCapacity => {
            plan.split_count += 1;
            plan.barrier_capacity_split_count += 1;
        }
        CommandListSplitReason::BindCapacity => {
            plan.split_count += 1;
            plan.bind_capacity_split_count += 1;
        }
        CommandListSplitReason::FallbackBridgeCapacity => {
            plan.split_count += 1;
            plan.fallback_bridge_capacity_split_count += 1
        }
        CommandListSplitReason::ByteCapacity => {
            plan.split_count += 1;
            plan.byte_capacity_split_count += 1;
        }
        _ => {}
    }

    for blocker in COMMAND_LIST_SPLIT_BLOCKERS {
        if segment.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            CommandListSplitBlocker::None => {}
            CommandListSplitBlocker::SourceBlocked => plan.source_blocked_count += 1,
            CommandListSplitBlocker::SourceSkipped => plan.source_skipped_count += 1,
            CommandListSplitBlocker::InvalidPolicy => plan.invalid_policy_count += 1,
            CommandListSplitBlocker::SourceOverflow => plan.source_overflow_count += 1,
            CommandListSplitBlocker::SegmentCapacityOverflow => {
                plan.segment_capacity_overflow_count += 1
            }
        }
    }
}

fn command_list_split_push(
    plan: &mut CommandListSplitPlan,
    segment: CommandListSplitSegment,
) -> bool {
    if plan.segments.len() >= plan.capacity {
        plan.segment_overflow = true;
        plan.segment_capacity_overflow_count += 1;
        return false;
    }
    command_list_split_add_summary(plan, &segment);
    plan.segments.push(segment);
    true
}

fn command_list_split_source_overflow(manifest: &AbstractCommandListManifest) -> bool {
    manifest.list_overflow
        || manifest.packet_overflow
        || manifest.contract_overflow
        || manifest.dry_run_overflow
        || manifest.chain_overflow
        || manifest.source_plan_overflow
}

fn command_list_split_blocked_segment(
    source_list: &AbstractCommandList,
    source_list_index: u32,
    reason: CommandListSplitReason,
    blocker: CommandListSplitBlocker,
) -> CommandListSplitSegment {
    let mut segment = command_list_split_new_segment(
        source_list,
        source_list_index,
        source_list.first_packet,
        0,
        reason,
    );
    segment.packet_count = source_list.packet_count;
    segment.estimated_packet_count = source_list.estimated_packet_count;
    segment.estimated_packet_bytes = source_list.estimated_packet_bytes;
    segment.bind_target_count = source_list.bind_target_count;
    segment.bind_resource_count = source_list.bind_resource_count;
    segment.barrier_count = source_list.barrier_count;
    segment.command_count = source_list.command_count;
    segment.fallback_surface_count = source_list.fallback_surface_count;
    segment.fallback_composite_count = source_list.fallback_composite_count;
    segment.readback_blocker_count = source_list.readback_blocker_count;
    segment.ready_for_future_submit = false;
    segment.status = match blocker {
        CommandListSplitBlocker::SourceSkipped => CommandListSplitStatus::Skipped,
        _ => CommandListSplitStatus::Blocked,
    };
    command_list_split_add_blocker(&mut segment, blocker);
    segment
}

fn build_command_list_capacity_splits_prepared(
    manifest: &AbstractCommandListManifest,
    policy: &CommandListCapacityPolicy,
    segment_capacity: usize,
) -> FgfxResult<CommandListSplitPlan> {
    let mut plan = CommandListSplitPlan::new(segment_capacity);
    plan.source_list_overflow = manifest.list_overflow;
    plan.source_packet_overflow = manifest.packet_overflow;
    plan.source_contract_overflow = manifest.contract_overflow;
    plan.source_dry_run_overflow = manifest.dry_run_overflow;
    plan.source_chain_overflow = manifest.chain_overflow;
    plan.source_plan_overflow = manifest.source_plan_overflow;

    let valid_policy = command_list_split_policy_valid(policy);
    let source_overflow = command_list_split_source_overflow(manifest);

    for (source_list_index, source_list) in manifest.lists.iter().enumerate() {
        let packet_start = source_list.first_packet as usize;
        let packet_end = packet_start + source_list.packet_count as usize;
        if packet_end > manifest.packets.len() {
            return Err(FgfxError::invalid(
                "prepared command-list split packet range is invalid",
            ));
        }

        if !valid_policy {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::InvalidPolicy,
                CommandListSplitBlocker::InvalidPolicy,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_overflow {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceOverflow,
                CommandListSplitBlocker::SourceOverflow,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_list.status == AbstractCommandListStatus::Blocked {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceBlocked,
                CommandListSplitBlocker::SourceBlocked,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        if source_list.status == AbstractCommandListStatus::Skipped {
            let segment = command_list_split_blocked_segment(
                source_list,
                source_list_index as u32,
                CommandListSplitReason::SourceSkipped,
                CommandListSplitBlocker::SourceSkipped,
            );
            if !command_list_split_push(&mut plan, segment) {
                return Ok(plan);
            }
            continue;
        }

        let mut continuation_index = 0u32;
        let mut split_reason = CommandListSplitReason::None;
        let mut segment = command_list_split_new_segment(
            source_list,
            source_list_index as u32,
            source_list.first_packet,
            continuation_index,
            split_reason,
        );

        for packet_index in packet_start..packet_end {
            let packet = &manifest.packets[packet_index];
            if packet.list_index != source_list_index as u32 {
                return Err(FgfxError::invalid(
                    "prepared command-list split packet list index is invalid",
                ));
            }

            if segment.packet_count > 0 {
                if let Some(reason) = command_list_split_would_exceed(&segment, packet.kind, policy)
                {
                    segment.status = CommandListSplitStatus::Ready;
                    segment.ready_for_future_submit = source_list.ready_for_future_submit;
                    if !command_list_split_push(&mut plan, segment) {
                        return Ok(plan);
                    }
                    continuation_index += 1;
                    split_reason = reason;
                    segment = command_list_split_new_segment(
                        source_list,
                        source_list_index as u32,
                        packet_index as u32,
                        continuation_index,
                        split_reason,
                    );
                }
            }

            command_list_split_packet_counts(&mut segment, packet.kind);
        }

        segment.status = CommandListSplitStatus::Ready;
        segment.ready_for_future_submit = source_list.ready_for_future_submit;
        if !command_list_split_push(&mut plan, segment) {
            return Ok(plan);
        }
    }

    Ok(plan)
}

const ENCODE_ADAPTER_BLOCKERS: [EncodeAdapterBlocker; 8] = [
    EncodeAdapterBlocker::SourceBlocked,
    EncodeAdapterBlocker::SourceSkipped,
    EncodeAdapterBlocker::MissingCallback,
    EncodeAdapterBlocker::AdapterRejected,
    EncodeAdapterBlocker::UnsupportedPacket,
    EncodeAdapterBlocker::CommandListUnavailable,
    EncodeAdapterBlocker::SourceOverflow,
    EncodeAdapterBlocker::ReportCapacityOverflow,
];

fn encode_adapter_add_blocker(item: &mut EncodeAdapterItem, blocker: EncodeAdapterBlocker) {
    if blocker == EncodeAdapterBlocker::None {
        return;
    }
    if item.primary_blocker == EncodeAdapterBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

fn encode_adapter_item_from_segment(
    segment: &CommandListSplitSegment,
    segment_index: u32,
) -> EncodeAdapterItem {
    EncodeAdapterItem {
        source_list_index: segment.source_list_index,
        segment_index,
        island_index: segment.island_index,
        graph_pass_index: segment.graph_pass_index,
        first_chain: segment.first_chain,
        chain_count: segment.chain_count,
        first_pass: segment.first_pass,
        pass_count: segment.pass_count,
        first_op: segment.first_op,
        op_count: segment.op_count,
        first_packet: segment.first_packet,
        packet_count: segment.packet_count,
        status: EncodeAdapterStatus::Blocked,
        primary_blocker: EncodeAdapterBlocker::None,
        blocker_mask: 0,
        ready_for_future_submit: segment.ready_for_future_submit,
        continuation_index: segment.continuation_index,
        rebind_target_needed: segment.rebind_target_needed,
        rebind_resources_needed: segment.rebind_resources_needed,
        bind_target_count: segment.bind_target_count,
        bind_resource_count: segment.bind_resource_count,
        barrier_count: segment.barrier_count,
        command_count: segment.command_count,
        fallback_surface_count: segment.fallback_surface_count,
        fallback_composite_count: segment.fallback_composite_count,
        readback_blocker_count: segment.readback_blocker_count,
        estimated_packet_count: segment.estimated_packet_count,
        estimated_packet_bytes: segment.estimated_packet_bytes,
    }
}

fn encode_adapter_result_blocker(result: AbstractEncodeResult) -> EncodeAdapterBlocker {
    match result {
        AbstractEncodeResult::Continue => EncodeAdapterBlocker::None,
        AbstractEncodeResult::Reject => EncodeAdapterBlocker::AdapterRejected,
        AbstractEncodeResult::Unsupported => EncodeAdapterBlocker::UnsupportedPacket,
    }
}

fn encode_adapter_add_summary(report: &mut EncodeAdapterReport, item: &EncodeAdapterItem) {
    match item.status {
        EncodeAdapterStatus::Accepted => report.accepted_count += 1,
        EncodeAdapterStatus::Blocked => report.blocked_count += 1,
        EncodeAdapterStatus::Skipped => report.skipped_count += 1,
    }
    if item.status == EncodeAdapterStatus::Accepted && item.ready_for_future_submit {
        report.ready_for_future_submit_count += 1;
    }
    if item.continuation_index > 0 {
        report.continuation_count += 1;
    }
    if item.rebind_target_needed {
        report.rebind_target_count += 1;
    }
    if item.rebind_resources_needed {
        report.rebind_resources_count += 1;
    }

    report.bind_target_count += item.bind_target_count;
    report.bind_resource_count += item.bind_resource_count;
    report.barrier_count += item.barrier_count;
    report.command_count += item.command_count;
    report.fallback_surface_count += item.fallback_surface_count;
    report.fallback_composite_count += item.fallback_composite_count;
    report.readback_blocker_count += item.readback_blocker_count;
    report.estimated_packet_count += item.estimated_packet_count;
    report.estimated_packet_bytes += item.estimated_packet_bytes;

    for blocker in ENCODE_ADAPTER_BLOCKERS {
        if item.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            EncodeAdapterBlocker::None => {}
            EncodeAdapterBlocker::SourceBlocked => report.source_blocked_count += 1,
            EncodeAdapterBlocker::SourceSkipped => report.source_skipped_count += 1,
            EncodeAdapterBlocker::MissingCallback => report.missing_callback_count += 1,
            EncodeAdapterBlocker::AdapterRejected => report.adapter_rejected_count += 1,
            EncodeAdapterBlocker::UnsupportedPacket => report.unsupported_packet_count += 1,
            EncodeAdapterBlocker::CommandListUnavailable => {
                report.command_list_unavailable_count += 1
            }
            EncodeAdapterBlocker::SourceOverflow => report.source_overflow_count += 1,
            EncodeAdapterBlocker::ReportCapacityOverflow => {
                report.report_capacity_overflow_count += 1
            }
        }
    }
}

fn encode_adapter_push(report: &mut EncodeAdapterReport, item: EncodeAdapterItem) -> bool {
    if report.items.len() >= report.capacity {
        report.report_overflow = true;
        report.report_capacity_overflow_count += 1;
        return false;
    }
    encode_adapter_add_summary(report, &item);
    report.items.push(item);
    true
}

fn encode_adapter_source_overflow(splits: &CommandListSplitPlan) -> bool {
    splits.segment_overflow
        || splits.source_list_overflow
        || splits.source_packet_overflow
        || splits.source_contract_overflow
        || splits.source_dry_run_overflow
        || splits.source_chain_overflow
        || splits.source_plan_overflow
}

fn build_encode_adapter_report_prepared<A: AbstractEncodeAdapter + ?Sized>(
    manifest: &AbstractCommandListManifest,
    splits: &CommandListSplitPlan,
    adapter: &mut A,
    item_capacity: usize,
) -> FgfxResult<EncodeAdapterReport> {
    let mut report = EncodeAdapterReport::new(item_capacity);
    report.source_list_overflow = splits.source_list_overflow;
    report.source_packet_overflow = splits.source_packet_overflow;
    report.source_contract_overflow = splits.source_contract_overflow;
    report.source_dry_run_overflow = splits.source_dry_run_overflow;
    report.source_chain_overflow = splits.source_chain_overflow;
    report.source_plan_overflow = splits.source_plan_overflow;
    report.source_split_overflow = splits.segment_overflow;

    let source_overflow = encode_adapter_source_overflow(splits);
    // The adapter walk is a dry contract check. Only ready split segments invoke
    // callbacks; blocked/skipped segments are recorded without backend side
    // effects.
    //
    // adapter walk 是 dry contract check。只有 ready split segment 会触发回调；
    // blocked/skipped segment 只记录到报告中，不产生后端副作用。
    for (segment_index, segment) in splits.segments.iter().enumerate() {
        if segment.source_list_index as usize >= manifest.lists.len() {
            return Err(FgfxError::invalid(
                "prepared encode-adapter source list index is invalid",
            ));
        }
        let packet_start = segment.first_packet as usize;
        let packet_end = packet_start + segment.packet_count as usize;
        if packet_end > manifest.packets.len() {
            return Err(FgfxError::invalid(
                "prepared encode-adapter packet range is invalid",
            ));
        }

        let mut item = encode_adapter_item_from_segment(segment, segment_index as u32);
        if source_overflow {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceOverflow);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if segment.status == CommandListSplitStatus::Skipped {
            item.status = EncodeAdapterStatus::Skipped;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceSkipped);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if segment.status == CommandListSplitStatus::Blocked {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::SourceBlocked);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if !adapter.command_list_available() {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::CommandListUnavailable);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }
        if !adapter.has_segment_begin() || !adapter.has_packet() || !adapter.has_segment_end() {
            item.status = EncodeAdapterStatus::Blocked;
            encode_adapter_add_blocker(&mut item, EncodeAdapterBlocker::MissingCallback);
            if !encode_adapter_push(&mut report, item) {
                return Ok(report);
            }
            continue;
        }

        let mut blocked = false;
        let begin = adapter.segment_begin(manifest, splits, segment_index as u32, segment);
        let blocker = encode_adapter_result_blocker(begin);
        if blocker != EncodeAdapterBlocker::None {
            blocked = true;
            encode_adapter_add_blocker(&mut item, blocker);
        }

        for packet_index in packet_start..packet_end {
            if blocked {
                break;
            }
            let packet = &manifest.packets[packet_index];
            if packet.list_index != segment.source_list_index {
                return Err(FgfxError::invalid(
                    "prepared encode-adapter packet list index is invalid",
                ));
            }
            let result = adapter.packet(
                manifest,
                splits,
                segment_index as u32,
                segment,
                packet_index as u32,
                packet,
            );
            let blocker = encode_adapter_result_blocker(result);
            if blocker != EncodeAdapterBlocker::None {
                blocked = true;
                encode_adapter_add_blocker(&mut item, blocker);
            }
        }

        if !blocked {
            let end = adapter.segment_end(manifest, splits, segment_index as u32, segment);
            let blocker = encode_adapter_result_blocker(end);
            if blocker != EncodeAdapterBlocker::None {
                blocked = true;
                encode_adapter_add_blocker(&mut item, blocker);
            }
        }

        item.status = if blocked {
            EncodeAdapterStatus::Blocked
        } else {
            EncodeAdapterStatus::Accepted
        };
        if !encode_adapter_push(&mut report, item) {
            return Ok(report);
        }
    }

    Ok(report)
}

const FALLBACK_PLACEMENT_BLOCKERS: [FallbackPlacementBlocker; 13] = [
    FallbackPlacementBlocker::RoleExcluded,
    FallbackPlacementBlocker::NotSoftwareFallback,
    FallbackPlacementBlocker::OrderedDependency,
    FallbackPlacementBlocker::ReadbackRequired,
    FallbackPlacementBlocker::MissingFallbackSurface,
    FallbackPlacementBlocker::MissingSyntheticComposite,
    FallbackPlacementBlocker::BridgeTargetMismatch,
    FallbackPlacementBlocker::WorkspaceCapacity,
    FallbackPlacementBlocker::BarrierRequired,
    FallbackPlacementBlocker::ResourceContractBlocker,
    FallbackPlacementBlocker::AbstractListNotReady,
    FallbackPlacementBlocker::SourcePlanOverflow,
    FallbackPlacementBlocker::PlacementCapacityOverflow,
];

fn fallback_placement_add_blocker(
    placement: &mut FallbackPlacement,
    blocker: FallbackPlacementBlocker,
) {
    if blocker == FallbackPlacementBlocker::None {
        return;
    }
    if placement.primary_blocker == FallbackPlacementBlocker::None {
        placement.primary_blocker = blocker;
    }
    placement.blocker_mask |= blocker.bit();
}

fn fallback_placement_contract_for_island(
    contracts: &CommandIslandResourceContractPlan,
    island_index: u32,
) -> Option<&CommandIslandResourceContract> {
    contracts
        .contracts
        .iter()
        .find(|contract| contract.island_index == island_index)
}

fn fallback_placement_abstract_list_for_island(
    abstract_lists: &AbstractCommandListManifest,
    island_index: u32,
) -> Option<&AbstractCommandList> {
    abstract_lists
        .lists
        .iter()
        .find(|list| list.island_index == island_index)
}

fn fallback_placement_island_index_for_chain(islands: &CommandIslandPlan, chain_index: u32) -> u32 {
    islands
        .islands
        .iter()
        .position(|island| {
            chain_index >= island.first_chain
                && chain_index - island.first_chain < island.chain_count
        })
        .map(|index| index as u32)
        .unwrap_or(u32::MAX)
}

#[allow(clippy::type_complexity)]
fn fallback_placement_find_bridge(
    plan: &FramePlan,
    chain: &CommandChain,
    island: &CommandIsland,
) -> (bool, u32, u32, FallbackCacheHint, bool, u32) {
    let mut found = false;
    let mut surface_index = u32::MAX;
    let mut composite_index = u32::MAX;
    let mut cache_hint = FallbackCacheHint::None;
    let mut cache_key_stable = false;
    let mut estimated_bytes = 0u32;
    let pass_end = chain.first_pass + chain.pass_count;

    for pass in chain.first_pass..pass_end {
        let mut pass_found = false;
        for (index, surface) in plan.fallback_surfaces.iter().enumerate() {
            if surface.producer_pass_index != pass {
                continue;
            }
            pass_found = true;
            found = true;
            if surface_index == u32::MAX {
                surface_index = index as u32;
            }
            if cache_hint == FallbackCacheHint::None {
                cache_hint = surface.cache_hint;
            }
            cache_key_stable |= surface.cache_key_stable;
            estimated_bytes = estimated_bytes.saturating_add(surface.estimated_bytes);

            for (composite_idx, composite) in plan.synthetic_composites.iter().enumerate() {
                if composite.source_surface_id == surface.id
                    && composite.eligible_backend == PlannedBackend::Native
                    && surface.composite_pass_index >= island.first_pass
                    && surface.composite_pass_index - island.first_pass < island.pass_count
                {
                    if composite_index == u32::MAX {
                        composite_index = composite_idx as u32;
                    }
                    break;
                }
            }
        }
        if !pass_found {
            return (false, u32::MAX, u32::MAX, FallbackCacheHint::None, false, 0);
        }
    }

    (
        found,
        surface_index,
        composite_index,
        cache_hint,
        cache_key_stable,
        estimated_bytes,
    )
}

fn fallback_placement_add_summary(plan: &mut FallbackPlacementPlan, placement: &FallbackPlacement) {
    match placement.kind {
        FallbackPlacementKind::None => {}
        FallbackPlacementKind::OrderedDirect => plan.ordered_direct_count += 1,
        FallbackPlacementKind::IndependentPrerender => plan.independent_prerender_count += 1,
        FallbackPlacementKind::BridgedPrerender => plan.bridged_prerender_count += 1,
        FallbackPlacementKind::CacheReuseCandidate => plan.cache_reuse_candidate_count += 1,
        FallbackPlacementKind::Blocked => plan.blocked_count += 1,
    }
    if placement.bridgeable {
        plan.bridgeable_count += 1;
    }
    if placement.pre_renderable {
        plan.pre_renderable_count += 1;
    }
    if placement.cacheable {
        plan.cacheable_count += 1;
    }
    if placement.preserves_island {
        plan.preserves_island_count += 1;
    }
    plan.estimated_temporary_bytes = plan
        .estimated_temporary_bytes
        .saturating_add(placement.estimated_temporary_bytes);
    plan.synthetic_composite_count = plan
        .synthetic_composite_count
        .saturating_add(placement.synthetic_composite_count);

    for blocker in FALLBACK_PLACEMENT_BLOCKERS {
        if placement.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            FallbackPlacementBlocker::None => {}
            FallbackPlacementBlocker::RoleExcluded => plan.role_excluded_count += 1,
            FallbackPlacementBlocker::NotSoftwareFallback => plan.not_software_fallback_count += 1,
            FallbackPlacementBlocker::OrderedDependency => plan.ordered_dependency_count += 1,
            FallbackPlacementBlocker::ReadbackRequired => plan.readback_required_count += 1,
            FallbackPlacementBlocker::MissingFallbackSurface => {
                plan.missing_fallback_surface_count += 1
            }
            FallbackPlacementBlocker::MissingSyntheticComposite => {
                plan.missing_synthetic_composite_count += 1
            }
            FallbackPlacementBlocker::BridgeTargetMismatch => {
                plan.bridge_target_mismatch_count += 1
            }
            FallbackPlacementBlocker::WorkspaceCapacity => plan.workspace_capacity_count += 1,
            FallbackPlacementBlocker::BarrierRequired => plan.barrier_required_count += 1,
            FallbackPlacementBlocker::ResourceContractBlocker => {
                plan.resource_contract_blocker_count += 1
            }
            FallbackPlacementBlocker::AbstractListNotReady => {
                plan.abstract_list_not_ready_count += 1
            }
            FallbackPlacementBlocker::SourcePlanOverflow => plan.source_plan_overflow_count += 1,
            FallbackPlacementBlocker::PlacementCapacityOverflow => {
                plan.placement_capacity_overflow_count += 1
            }
        }
    }
}

fn build_fallback_placements_prepared(
    plan: &FramePlan,
    chains: &CommandChainPlan,
    islands: &CommandIslandPlan,
    requirements: &ResourceRequirementManifest,
    contracts: &CommandIslandResourceContractPlan,
    abstract_lists: &AbstractCommandListManifest,
    placement_capacity: usize,
) -> FgfxResult<FallbackPlacementPlan> {
    let mut placements = FallbackPlacementPlan::new(placement_capacity);
    placements.source_plan_overflow = chains.source_pass_overflow
        || islands.source_plan_overflow
        || requirements.source_plan_overflow
        || contracts.source_plan_overflow
        || abstract_lists.source_plan_overflow;
    placements.chain_overflow = chains.chain_overflow
        || islands.chain_overflow
        || requirements.chain_overflow
        || contracts.chain_overflow
        || abstract_lists.chain_overflow;
    placements.island_overflow = islands.island_overflow || contracts.island_overflow;
    placements.requirement_overflow = requirements.requirement_overflow
        || requirements.readiness_overflow
        || requirements.fallback_surface_overflow
        || requirements.synthetic_composite_overflow
        || contracts.requirement_overflow
        || contracts.source_requirement_overflow
        || contracts.fallback_bridge_overflow;
    placements.contract_overflow = contracts.contract_overflow
        || contracts.requirement_overflow
        || contracts.fallback_bridge_overflow;
    placements.abstract_list_overflow = abstract_lists.list_overflow
        || abstract_lists.packet_overflow
        || abstract_lists.contract_overflow
        || abstract_lists.dry_run_overflow
        || abstract_lists.chain_overflow
        || abstract_lists.source_plan_overflow;

    for (chain_index, chain) in chains.chains.iter().enumerate() {
        if !command_chain_fallback(chain) {
            placements.non_fallback_chain_count += 1;
            continue;
        }

        if placements.placements.len() >= placements.capacity {
            placements.placement_overflow = true;
            if let Some(last) = placements.placements.last_mut() {
                fallback_placement_add_blocker(
                    last,
                    FallbackPlacementBlocker::PlacementCapacityOverflow,
                );
            }
            placements.placement_capacity_overflow_count += 1;
            return Ok(placements);
        }

        let island_index = fallback_placement_island_index_for_chain(islands, chain_index as u32);
        let island = if island_index == u32::MAX {
            None
        } else {
            islands.islands.get(island_index as usize)
        };
        let contract = if island_index == u32::MAX {
            None
        } else {
            fallback_placement_contract_for_island(contracts, island_index)
        };
        let abstract_list = if island_index == u32::MAX {
            None
        } else {
            fallback_placement_abstract_list_for_island(abstract_lists, island_index)
        };

        let mut placement = FallbackPlacement {
            chain_index: chain_index as u32,
            island_index,
            graph_pass_index: chain.graph_pass_index,
            first_pass: chain.first_pass,
            pass_count: chain.pass_count,
            first_op: chain.first_op,
            op_count: chain.op_count,
            fallback: chain.fallback,
            fallback_surface_index: u32::MAX,
            synthetic_composite_index: u32::MAX,
            cache_hint: FallbackCacheHint::None,
            cache_key_stable: false,
            bridgeable: false,
            pre_renderable: false,
            cacheable: false,
            preserves_island: false,
            estimated_temporary_bytes: 0,
            synthetic_composite_count: 0,
            kind: FallbackPlacementKind::None,
            primary_blocker: FallbackPlacementBlocker::None,
            blocker_mask: 0,
        };

        if placements.source_plan_overflow
            || placements.chain_overflow
            || placements.island_overflow
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::SourcePlanOverflow,
            );
        }
        if placements.requirement_overflow
            || placements.contract_overflow
            || plan.stats.fallback_surface_overflow
            || plan.stats.synthetic_composite_overflow
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::WorkspaceCapacity,
            );
        }
        if chain.barrier_count > 0 || chain.break_reason == CommandChainBreakReason::BarrierRequired
        {
            fallback_placement_add_blocker(
                &mut placement,
                FallbackPlacementBlocker::BarrierRequired,
            );
        }
        if let Some(contract) = contract {
            if contract.blocker_mask != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ResourceContractBlocker,
                );
            }
            if contract.blocker_mask & CommandIslandContractBlocker::BarrierRequired.bit() != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::BarrierRequired,
                );
            }
            if contract.blocker_mask & CommandIslandContractBlocker::ReadbackRisk.bit() != 0 {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ReadbackRequired,
                );
            }
        }
        if let Some(list) = abstract_list {
            if !list.ready_for_future_submit {
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::AbstractListNotReady,
                );
                if list.blocker_mask & AbstractCommandListBlocker::RoleExcluded.bit() != 0 {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::RoleExcluded,
                    );
                }
            }
        }

        let (has_surface, surface_index, composite_index, cache_hint, cache_key_stable, bytes) =
            island
                .map(|island| fallback_placement_find_bridge(plan, chain, island))
                .unwrap_or((false, u32::MAX, u32::MAX, FallbackCacheHint::None, false, 0));
        placement.fallback_surface_index = surface_index;
        placement.synthetic_composite_index = composite_index;
        placement.cache_hint = cache_hint;
        placement.cache_key_stable = cache_key_stable;
        placement.estimated_temporary_bytes = bytes;
        let has_composite = composite_index != u32::MAX;
        placement.synthetic_composite_count = if has_composite {
            chain.synthetic_composite_count
        } else {
            0
        };
        placement.cacheable = cache_hint != FallbackCacheHint::None && cache_key_stable;
        placement.bridgeable = island
            .map(|island| island.bridged_fallback_count > 0 && has_surface && has_composite)
            .unwrap_or(false);
        placement.preserves_island = placement.bridgeable;
        placement.pre_renderable =
            chain.fallback == FallbackKind::IndependentPrerender && has_surface && has_composite;

        match chain.fallback {
            FallbackKind::OrderedDirectSoftware => {
                placement.kind = FallbackPlacementKind::OrderedDirect;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::OrderedDependency,
                );
            }
            FallbackKind::ReadbackRequired => {
                placement.kind = FallbackPlacementKind::Blocked;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::ReadbackRequired,
                );
            }
            FallbackKind::IndependentPrerender => {
                if !has_surface {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::MissingFallbackSurface,
                    );
                }
                if !has_composite {
                    fallback_placement_add_blocker(
                        &mut placement,
                        FallbackPlacementBlocker::MissingSyntheticComposite,
                    );
                }
                placement.kind = if placement.blocker_mask != 0 {
                    FallbackPlacementKind::Blocked
                } else if placement.preserves_island {
                    FallbackPlacementKind::BridgedPrerender
                } else if placement.cacheable {
                    FallbackPlacementKind::CacheReuseCandidate
                } else {
                    FallbackPlacementKind::IndependentPrerender
                };
            }
            FallbackKind::None => {
                placement.kind = FallbackPlacementKind::Blocked;
                fallback_placement_add_blocker(
                    &mut placement,
                    FallbackPlacementBlocker::NotSoftwareFallback,
                );
            }
        }

        fallback_placement_add_summary(&mut placements, &placement);
        placements.placements.push(placement);
    }

    Ok(placements)
}

const FALLBACK_WORKSPACE_BUDGET_BLOCKERS: [FallbackWorkspaceBudgetBlocker; 13] = [
    FallbackWorkspaceBudgetBlocker::OrderedDirect,
    FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate,
    FallbackWorkspaceBudgetBlocker::PlacementBlocked,
    FallbackWorkspaceBudgetBlocker::TemporaryBytes,
    FallbackWorkspaceBudgetBlocker::SyntheticComposites,
    FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow,
    FallbackWorkspaceBudgetBlocker::SourcePlanOverflow,
    FallbackWorkspaceBudgetBlocker::ChainOverflow,
    FallbackWorkspaceBudgetBlocker::IslandOverflow,
    FallbackWorkspaceBudgetBlocker::RequirementOverflow,
    FallbackWorkspaceBudgetBlocker::ContractOverflow,
    FallbackWorkspaceBudgetBlocker::AbstractListOverflow,
    FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow,
];

fn fallback_workspace_budget_add_blocker(
    item: &mut FallbackWorkspaceBudgetItem,
    blocker: FallbackWorkspaceBudgetBlocker,
) {
    if blocker == FallbackWorkspaceBudgetBlocker::None {
        return;
    }
    if item.primary_blocker == FallbackWorkspaceBudgetBlocker::None {
        item.primary_blocker = blocker;
    }
    item.blocker_mask |= blocker.bit();
}

fn fallback_workspace_budget_add_summary(
    report: &mut FallbackWorkspaceBudgetReport,
    item: &FallbackWorkspaceBudgetItem,
) {
    match item.status {
        FallbackWorkspaceBudgetStatus::Fit => report.fit_count += 1,
        FallbackWorkspaceBudgetStatus::Blocked => report.blocked_count += 1,
        FallbackWorkspaceBudgetStatus::OverBudget => report.over_budget_count += 1,
        FallbackWorkspaceBudgetStatus::Skipped => report.skipped_count += 1,
    }
    if item.bridgeable {
        report.bridgeable_count += 1;
    }
    if item.pre_renderable {
        report.pre_renderable_count += 1;
    }
    if item.cacheable {
        report.cacheable_count += 1;
    }
    if item.preserves_island {
        report.preserves_island_count += 1;
    }
    report.estimated_temporary_bytes = report
        .estimated_temporary_bytes
        .saturating_add(item.estimated_temporary_bytes);
    report.synthetic_composite_count = report
        .synthetic_composite_count
        .saturating_add(item.synthetic_composite_count);

    for blocker in FALLBACK_WORKSPACE_BUDGET_BLOCKERS {
        if item.blocker_mask & blocker.bit() == 0 {
            continue;
        }
        match blocker {
            FallbackWorkspaceBudgetBlocker::None => {}
            FallbackWorkspaceBudgetBlocker::OrderedDirect => report.ordered_direct_count += 1,
            FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate => {
                report.not_workspace_candidate_count += 1
            }
            FallbackWorkspaceBudgetBlocker::PlacementBlocked => report.placement_blocked_count += 1,
            FallbackWorkspaceBudgetBlocker::TemporaryBytes => {
                report.temporary_bytes_over_budget_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SyntheticComposites => {
                report.synthetic_composite_over_budget_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow => {
                report.source_placement_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::SourcePlanOverflow => {
                report.source_plan_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ChainOverflow => report.chain_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::IslandOverflow => report.island_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::RequirementOverflow => {
                report.requirement_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ContractOverflow => report.contract_overflow_count += 1,
            FallbackWorkspaceBudgetBlocker::AbstractListOverflow => {
                report.abstract_list_overflow_count += 1
            }
            FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow => {
                report.report_capacity_overflow_count += 1
            }
        }
    }
}

fn fallback_workspace_budget_push(
    report: &mut FallbackWorkspaceBudgetReport,
    item: FallbackWorkspaceBudgetItem,
) -> bool {
    if report.items.len() >= report.capacity {
        report.report_overflow = true;
        report.report_capacity_overflow_count += 1;
        return false;
    }
    fallback_workspace_budget_add_summary(report, &item);
    report.items.push(item);
    true
}

fn build_fallback_workspace_budget_prepared(
    placements: &FallbackPlacementPlan,
    policy: &FallbackWorkspaceBudgetPolicy,
    item_capacity: usize,
) -> FgfxResult<FallbackWorkspaceBudgetReport> {
    let mut report = FallbackWorkspaceBudgetReport::new(item_capacity);
    report.source_placement_overflow = placements.placement_overflow;
    report.source_plan_overflow = placements.source_plan_overflow;
    report.chain_overflow = placements.chain_overflow;
    report.island_overflow = placements.island_overflow;
    report.requirement_overflow = placements.requirement_overflow;
    report.contract_overflow = placements.contract_overflow;
    report.abstract_list_overflow = placements.abstract_list_overflow;

    // Workspace budget is pressure accounting over placement rows only. It does
    // not allocate fallback surfaces or change cache state.
    //
    // workspace budget 只对 placement row 做压力统计，不分配 fallback surface，
    // 也不改变 cache 状态。
    for (index, placement) in placements.placements.iter().enumerate() {
        let mut item = FallbackWorkspaceBudgetItem {
            source_placement_index: index as u32,
            chain_index: placement.chain_index,
            island_index: placement.island_index,
            graph_pass_index: placement.graph_pass_index,
            first_pass: placement.first_pass,
            pass_count: placement.pass_count,
            first_op: placement.first_op,
            op_count: placement.op_count,
            fallback: placement.fallback,
            placement_kind: placement.kind,
            placement_primary_blocker: placement.primary_blocker,
            placement_blocker_mask: placement.blocker_mask,
            fallback_surface_index: placement.fallback_surface_index,
            synthetic_composite_index: placement.synthetic_composite_index,
            cache_hint: placement.cache_hint,
            cache_key_stable: placement.cache_key_stable,
            bridgeable: placement.bridgeable,
            pre_renderable: placement.pre_renderable,
            cacheable: placement.cacheable,
            preserves_island: placement.preserves_island,
            estimated_temporary_bytes: placement.estimated_temporary_bytes,
            synthetic_composite_count: placement.synthetic_composite_count,
            status: FallbackWorkspaceBudgetStatus::Skipped,
            primary_blocker: FallbackWorkspaceBudgetBlocker::None,
            blocker_mask: 0,
        };

        if report.source_placement_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow,
            );
        }
        if report.source_plan_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SourcePlanOverflow,
            );
        }
        if report.chain_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::ChainOverflow,
            );
        }
        if report.island_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::IslandOverflow,
            );
        }
        if report.requirement_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::RequirementOverflow,
            );
        }
        if report.contract_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::ContractOverflow,
            );
        }
        if report.abstract_list_overflow {
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::AbstractListOverflow,
            );
        }

        let workspace_candidate = matches!(
            placement.kind,
            FallbackPlacementKind::BridgedPrerender
                | FallbackPlacementKind::IndependentPrerender
                | FallbackPlacementKind::CacheReuseCandidate
        );
        if placement.kind == FallbackPlacementKind::OrderedDirect {
            item.status = FallbackWorkspaceBudgetStatus::Skipped;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::OrderedDirect,
            );
        } else if placement.kind == FallbackPlacementKind::Blocked || placement.blocker_mask != 0 {
            item.status = FallbackWorkspaceBudgetStatus::Blocked;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::PlacementBlocked,
            );
        } else if !workspace_candidate {
            item.status = FallbackWorkspaceBudgetStatus::Skipped;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate,
            );
        } else if placement.estimated_temporary_bytes > policy.max_temporary_bytes {
            item.status = FallbackWorkspaceBudgetStatus::OverBudget;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::TemporaryBytes,
            );
        } else if placement.synthetic_composite_count > policy.max_synthetic_composites {
            item.status = FallbackWorkspaceBudgetStatus::OverBudget;
            fallback_workspace_budget_add_blocker(
                &mut item,
                FallbackWorkspaceBudgetBlocker::SyntheticComposites,
            );
        } else {
            item.status = FallbackWorkspaceBudgetStatus::Fit;
        }

        if !fallback_workspace_budget_push(&mut report, item) {
            if let Some(last) = report.items.last_mut() {
                fallback_workspace_budget_add_blocker(
                    last,
                    FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow,
                );
            }
            return Ok(report);
        }
    }

    Ok(report)
}

fn command_blend(command: &Command) -> Blend {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer
        | Command::Clear { .. } => Blend::Replace,
        Command::FillRect { blend, .. }
        | Command::StrokeRect { blend, .. }
        | Command::StrokeRectStyled { blend, .. }
        | Command::FillRoundedRect { blend, .. }
        | Command::FillRoundedRectRadii { blend, .. }
        | Command::StrokeRoundedRect { blend, .. }
        | Command::StrokeRoundedRectRadii { blend, .. }
        | Command::FillEllipse { blend, .. }
        | Command::StrokeEllipse { blend, .. }
        | Command::StrokeEllipseStyled { blend, .. }
        | Command::Line { blend, .. }
        | Command::LineStyled { blend, .. }
        | Command::GradientRect { blend, .. }
        | Command::Blit { blend, .. }
        | Command::BlitAffine { blend, .. }
        | Command::MaskBlend { blend, .. }
        | Command::FillPath { blend, .. }
        | Command::StrokePath { blend, .. }
        | Command::StrokePathStyled { blend, .. } => *blend,
        Command::DrawVertices { state, .. }
        | Command::DrawMesh { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawMeshMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawMeshTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawMeshMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state.blend,
    }
}

const FNV64_OFFSET: u64 = 14_695_981_039_346_656_037;
const FNV64_PRIME: u64 = 1_099_511_628_211;

fn hash_byte(hash: u64, value: u8) -> u64 {
    (hash ^ value as u64).wrapping_mul(FNV64_PRIME)
}

fn hash_u32(mut hash: u64, value: u32) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

fn hash_u64(mut hash: u64, value: u64) -> u64 {
    for byte in value.to_le_bytes() {
        hash = hash_byte(hash, byte);
    }
    hash
}

fn hash_i32(hash: u64, value: i32) -> u64 {
    hash_u32(hash, value as u32)
}

fn hash_bool(hash: u64, value: bool) -> u64 {
    hash_byte(hash, u8::from(value))
}

fn hash_rect(mut hash: u64, rect: Rect) -> u64 {
    hash = hash_i32(hash, rect.x);
    hash = hash_i32(hash, rect.y);
    hash = hash_i32(hash, rect.w);
    hash_i32(hash, rect.h)
}

fn hash_color(mut hash: u64, color: Color) -> u64 {
    hash = hash_byte(hash, color.r);
    hash = hash_byte(hash, color.g);
    hash = hash_byte(hash, color.b);
    hash_byte(hash, color.a)
}

fn hash_points(mut hash: u64, points: &[Point]) -> u64 {
    hash = hash_u32(hash, points.len() as u32);
    for point in points {
        hash = hash_i32(hash, point.x);
        hash = hash_i32(hash, point.y);
    }
    hash
}

pub fn command_kind_id(command: &Command) -> u32 {
    match command {
        Command::Clear { .. } => 0,
        Command::FillRect { .. } => 1,
        Command::StrokeRect { .. } => 2,
        Command::StrokeRectStyled { .. } => 3,
        Command::FillRoundedRect { .. } => 4,
        Command::FillRoundedRectRadii { .. } => 5,
        Command::StrokeRoundedRect { .. } => 6,
        Command::StrokeRoundedRectRadii { .. } => 7,
        Command::FillEllipse { .. } => 8,
        Command::StrokeEllipse { .. } => 9,
        Command::StrokeEllipseStyled { .. } => 10,
        Command::Line { .. } => 11,
        Command::LineStyled { .. } => 12,
        Command::GradientRect { .. } => 13,
        Command::Blit { .. } => 14,
        Command::BlitAffine { .. } => 15,
        Command::MaskBlend { .. } => 16,
        Command::FillPath { .. } => 17,
        Command::StrokePath { .. } => 18,
        Command::StrokePathStyled { .. } => 19,
        Command::DrawVertices { .. } => 20,
        Command::DrawMesh { .. } => 21,
        Command::DrawVerticesMaterial { .. } => 22,
        Command::DrawMeshMaterial { .. } => 23,
        Command::DrawVerticesTransform { .. } => 24,
        Command::DrawMeshTransform { .. } => 25,
        Command::DrawVerticesMaterialTransform { .. } => 26,
        Command::DrawMeshMaterialTransform { .. } => 27,
        Command::DrawVertexArray { .. } => 28,
        Command::DrawVertexArrayMaterial { .. } => 29,
        Command::DrawVertexArrayTransform { .. } => 30,
        Command::DrawVertexArrayMaterialTransform { .. } => 31,
        Command::PushState => 32,
        Command::PopState => 33,
        Command::ClipRect { .. } => 34,
        Command::SetTransform { .. } => 35,
        Command::ConcatTransform { .. } => 36,
        Command::ResetTransform => 37,
        Command::SetOpacity { .. } => 38,
        Command::BeginLayer { .. } => 39,
        Command::EndLayer => 40,
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PlanEncodeResult {
    Continue,
    PassConsumed,
    Abort,
}

pub trait PlanEncoder {
    fn frame_begin(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn caps(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn plan_summary(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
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
        PlanEncodeResult::Continue
    }

    fn op(
        &mut self,
        _pass_index: usize,
        _op_index: usize,
        _pass: &RenderPass,
        _command: &Command,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }

    fn pass_end(
        &mut self,
        _pass_index: usize,
        _pass: &RenderPass,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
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
        PlanEncodeResult::Continue
    }

    fn frame_end(
        &mut self,
        _list: &DisplayList,
        _target: &Surface,
        _plan: &FramePlan,
    ) -> PlanEncodeResult {
        PlanEncodeResult::Continue
    }
}

fn encode_result(result: PlanEncodeResult) -> FgfxResult<PlanEncodeResult> {
    if result == PlanEncodeResult::Abort {
        Err(FgfxError::unsupported("plan encoder aborted"))
    } else {
        Ok(result)
    }
}

pub fn encode_frame_plan<E: PlanEncoder + ?Sized>(
    encoder: &mut E,
    list: &DisplayList,
    target: &Surface,
    plan: &FramePlan,
) -> FgfxResult<()> {
    encode_result(encoder.frame_begin(list, target, plan))?;
    encode_result(encoder.caps(list, target, plan))?;
    encode_result(encoder.plan_summary(list, target, plan))?;

    for (pass_index, pass) in plan.passes.iter().enumerate() {
        for barrier_index in pass.barrier_first..pass.barrier_first + pass.barrier_count {
            let Some(barrier) = plan.barriers.ops.get(barrier_index as usize).copied() else {
                break;
            };
            encode_result(encoder.barrier(
                pass_index,
                barrier_index as usize,
                barrier,
                list,
                target,
                plan,
            ))?;
        }

        let consumed = encode_result(encoder.pass_begin(pass_index, pass, list, target, plan))?
            == PlanEncodeResult::PassConsumed;

        if !consumed {
            for op_offset in 0..pass.op_count {
                let op_index = pass.first_op + op_offset;
                let Some(command) = list.commands.get(op_index as usize) else {
                    break;
                };
                encode_result(encoder.op(
                    pass_index,
                    op_index as usize,
                    pass,
                    command,
                    list,
                    target,
                    plan,
                ))?;
            }
        }

        encode_result(encoder.pass_end(pass_index, pass, list, target, plan))?;
    }

    for (surface_index, surface) in plan.fallback_surfaces.iter().enumerate() {
        encode_result(encoder.fallback_surface(surface_index, surface, list, target, plan))?;
    }

    for (composite_index, composite) in plan.synthetic_composites.iter().enumerate() {
        encode_result(encoder.synthetic_composite(composite_index, composite, list, target, plan))?;
    }

    encode_result(encoder.frame_end(list, target, plan))?;
    Ok(())
}

fn command_cache_hint(command: Option<&Command>) -> FallbackCacheHint {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => FallbackCacheHint::StaticCommand,
        Some(Command::MaskBlend { .. }) | Some(Command::BlitAffine { .. }) => {
            FallbackCacheHint::ExternalResourceDependent
        }
        _ => FallbackCacheHint::None,
    }
}

fn command_cache_key(command: Option<&Command>, bounds: Rect) -> u64 {
    let Some(command) = command else {
        return 0;
    };

    let mut hash = FNV64_OFFSET;
    hash = hash_u32(hash, command_kind_id(command));
    hash = hash_rect(hash, bounds);
    hash = hash_u32(hash, command_blend(command) as u32);

    match command {
        Command::GradientRect {
            rect,
            c0,
            c1,
            vertical,
            ..
        } => {
            hash = hash_rect(hash, *rect);
            hash = hash_color(hash, *c0);
            hash = hash_color(hash, *c1);
            hash = hash_bool(hash, *vertical);
        }
        Command::MaskBlend {
            mask,
            mask_rect,
            dst_rect,
            color,
            ..
        } => {
            if mask.has_resource_identity() {
                hash = hash_u64(hash, mask.resource_id);
                hash = hash_u64(hash, mask.generation);
            } else {
                hash = hash_u64(hash, mask.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, mask.width);
            hash = hash_u32(hash, mask.height);
            hash = hash_u32(hash, mask.stride);
            hash = hash_u32(hash, mask.format as u32);
            hash = hash_rect(hash, *mask_rect);
            hash = hash_rect(hash, *dst_rect);
            hash = hash_color(hash, *color);
        }
        Command::BlitAffine {
            src,
            src_rect,
            dst_bounds,
            dst_to_src,
            filter,
            alpha_mode,
            ..
        } => {
            if src.has_resource_identity() {
                hash = hash_u64(hash, src.resource_id);
                hash = hash_u64(hash, src.generation);
            } else {
                hash = hash_u64(hash, src.pixels.as_ptr() as usize as u64);
            }
            hash = hash_u32(hash, src.width);
            hash = hash_u32(hash, src.height);
            hash = hash_u32(hash, src.stride);
            hash = hash_u32(hash, src.format as u32);
            hash = hash_rect(hash, *src_rect);
            hash = hash_rect(hash, *dst_bounds);
            hash = hash_i32(hash, dst_to_src.m00);
            hash = hash_i32(hash, dst_to_src.m01);
            hash = hash_i32(hash, dst_to_src.m02);
            hash = hash_i32(hash, dst_to_src.m10);
            hash = hash_i32(hash, dst_to_src.m11);
            hash = hash_i32(hash, dst_to_src.m12);
            hash = hash_u32(hash, *filter as u32);
            hash = hash_u32(hash, *alpha_mode as u32);
        }
        Command::FillPath { points, color, .. } => {
            hash = hash_points(hash, points);
            hash = hash_color(hash, *color);
        }
        Command::StrokePath {
            points,
            closed,
            color,
            ..
        } => {
            hash = hash_points(hash, points);
            hash = hash_bool(hash, *closed);
            hash = hash_color(hash, *color);
        }
        _ => {}
    }

    if hash == 0 {
        1
    } else {
        hash
    }
}

fn command_cache_key_stable(command: Option<&Command>) -> bool {
    match command {
        Some(Command::GradientRect { .. })
        | Some(Command::FillPath { .. })
        | Some(Command::StrokePath { .. }) => true,
        Some(Command::MaskBlend { mask, .. }) => mask.has_resource_identity(),
        Some(Command::BlitAffine { src, .. }) => src.has_resource_identity(),
        _ => false,
    }
}

fn command_dependent_resource_id(command: Option<&Command>) -> u64 {
    match command {
        Some(Command::MaskBlend { mask, .. }) if mask.has_resource_identity() => mask.resource_id,
        Some(Command::BlitAffine { src, .. }) if src.has_resource_identity() => src.resource_id,
        _ => 0,
    }
}

fn next_native_pass(passes: &[RenderPass], pass_index: usize) -> u32 {
    passes
        .iter()
        .enumerate()
        .skip(pass_index + 1)
        .find(|(_, pass)| pass.kind == RenderPassKind::Native)
        .map(|(index, _)| index as u32)
        .unwrap_or(pass_index as u32)
}

fn downgrade_fallback_pass(pass: &mut RenderPass, target: &Surface) {
    pass.fallback = FallbackKind::OrderedDirectSoftware;
    pass.cost = estimate_pass_cost(
        pass.outcome,
        pass.op_count,
        pass.bounds,
        target,
        pass.barrier_count,
        pass.fallback,
    );
}

fn build_virtual_fallbacks(
    list: &DisplayList,
    passes: &mut [RenderPass],
    target: &Surface,
    surface_capacity: usize,
    composite_capacity: usize,
) -> (Vec<FallbackSurface>, Vec<SyntheticComposite>, bool, bool) {
    let mut surfaces = if surface_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(surface_capacity)
    };
    let mut composites = if composite_capacity == usize::MAX {
        Vec::new()
    } else {
        Vec::with_capacity(composite_capacity)
    };
    let mut surface_overflow = false;
    let mut composite_overflow = false;

    for pass_index in 0..passes.len() {
        if passes[pass_index].fallback != FallbackKind::IndependentPrerender {
            continue;
        }

        if surfaces.len() == surface_capacity || composites.len() == composite_capacity {
            surface_overflow = true;
            composite_overflow = true;
            downgrade_fallback_pass(&mut passes[pass_index], target);
            continue;
        }

        let bounds = passes[pass_index].bounds.normalize();
        let stride = bounds.w.max(0) as u32 * target.format.bytes_per_pixel() as u32;
        let estimated_bytes = stride * bounds.h.max(0) as u32;
        let id = surfaces.len() as u32;
        let composite_pass_index = next_native_pass(passes, pass_index);
        let first_op = passes[pass_index].first_op;
        let op_count = passes[pass_index].op_count;
        let command = list.commands.get(first_op as usize);
        let blend = command.map(command_blend).unwrap_or(Blend::Replace);

        surfaces.push(FallbackSurface {
            id,
            bounds,
            format: target.format,
            stride,
            estimated_bytes,
            producer_pass_index: pass_index as u32,
            composite_pass_index,
            cache_hint: command_cache_hint(command),
            cache_key: command_cache_key(command, bounds),
            cache_key_stable: command_cache_key_stable(command),
            dependent_resource_id: command_dependent_resource_id(command),
        });
        composites.push(SyntheticComposite {
            source_surface_id: id,
            target_bounds: bounds,
            blend,
            insert_after_op: first_op + op_count - 1,
            eligible_backend: PlannedBackend::Native,
        });
    }

    (surfaces, composites, surface_overflow, composite_overflow)
}

pub fn region_area(region: &Region) -> u64 {
    region
        .rects
        .iter()
        .map(|rect| {
            let rect = rect.normalize();
            if rect.is_empty() {
                0
            } else {
                rect.w as u64 * rect.h as u64
            }
        })
        .sum()
}

pub fn build_tiles_into(dirty: &Region, target: &Surface, policy: TilePolicy, tiles: &mut Region) {
    let target_bounds = target.bounds();
    let tile_width = policy.tile_width.max(1) as i32;
    let tile_height = policy.tile_height.max(1) as i32;
    let fallback = dirty.bounds().intersection(target_bounds);

    tiles.clear();
    for rect in &dirty.rects {
        let rect = rect.intersection(target_bounds);
        if rect.is_empty() {
            continue;
        }

        let x_start = rect.x / tile_width * tile_width;
        let y_start = rect.y / tile_height * tile_height;
        let x_end = rect.x + rect.w;
        let y_end = rect.y + rect.h;
        let mut y = y_start;
        while y < y_end {
            let mut x = x_start;
            while x < x_end {
                let tile = Rect::new(x, y, tile_width, tile_height)
                    .intersection(rect)
                    .intersection(target_bounds);
                tiles.append_tile(tile, fallback);
                if tiles.overflow {
                    return;
                }
                x += tile_width;
            }
            y += tile_height;
        }
    }
}
