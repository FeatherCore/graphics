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
