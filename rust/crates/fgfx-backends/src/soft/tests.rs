//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;
use fgfx_core::{
    FallbackCacheHint, FgfxStatus, FramePlanLimits, GlyphAtlas, GlyphInstance, IndexBuffer, Light,
    Mesh, Point, Rect, RenderState3d, ResourceKind, ResourceRegistry, TextGlyph, TextLayout,
    IDENTITY_MVP,
};

struct LimitedBackend;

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

    fn render(&self, list: &DisplayList, target: &mut Surface) -> FgfxResult<Diagnostics> {
        SoftBackend.render(list, target)
    }
}

fn planned_limits() -> FramePlanLimits {
    FramePlanLimits {
        dirty_capacity: 8,
        tile_capacity: 16,
        barrier_capacity: 8,
        pass_capacity: 8,
        fallback_surface_capacity: 4,
        composite_capacity: 4,
    }
}

fn render_reference_and_planned(
    list: &DisplayList,
    target: &Surface,
    scratch_limit: usize,
) -> (Surface, Surface, ExecutorStats) {
    let mut reference = target.clone();
    let mut planned = target.clone();
    let plan = list.plan_for_backend(
        target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    let stats = SoftBackend
        .render_planned(list, &mut planned, &plan, scratch_limit)
        .unwrap();
    SoftBackend.render(list, &mut reference).unwrap();
    (reference, planned, stats)
}

fn render_reference_and_planned_with_cache(
    list: &DisplayList,
    target: &Surface,
    scratch_limit: usize,
    cache: &mut FallbackCache,
) -> (Surface, Surface, ExecutorStats) {
    let mut reference = target.clone();
    let mut planned = target.clone();
    let plan = list.plan_for_backend(
        target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    let stats = SoftBackend
        .render_planned_with_cache(list, &mut planned, &plan, scratch_limit, cache)
        .unwrap();
    SoftBackend.render(list, &mut reference).unwrap();
    (reference, planned, stats)
}

fn render_reference_and_planned_with_layer_workspace(
    list: &DisplayList,
    target: &Surface,
    scratch_limit: usize,
) -> (Surface, Surface, ExecutorStats) {
    let mut reference = target.clone();
    let mut planned = target.clone();
    let plan = list.plan_for_backend(
        target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    let mut reference_workspace = LayerWorkspace::new(4096);
    let mut planned_workspace = LayerWorkspace::new(4096);
    SoftBackend
        .render_with_workspace(list, &mut reference, &mut reference_workspace)
        .unwrap();
    let stats = SoftBackend
        .render_planned_with_workspace(
            list,
            &mut planned,
            &plan,
            scratch_limit,
            &mut planned_workspace,
        )
        .unwrap();
    (reference, planned, stats)
}

fn quad_source() -> Surface {
    let mut surface = Surface::new(4, 4, Format::Rgba8888);
    let pixels = [
        255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 0, 255, 0,
        255, 255, 255, 255, 0, 255, 255, 128, 128, 128, 255, 64, 0, 0, 255, 0, 64, 0, 255, 0, 0,
        64, 255, 64, 64, 64, 255, 255, 128, 0, 255, 0, 128, 255, 255, 128, 0, 255, 255, 255, 255,
        128, 255,
    ];
    surface.pixels.copy_from_slice(&pixels);
    surface
}

fn affine_identity_to(x: i32, y: i32) -> Transform2d {
    Transform2d {
        m00: 65_536,
        m01: 0,
        m02: -x * 65_536,
        m10: 0,
        m11: 65_536,
        m12: -y * 65_536,
    }
}

#[test]
fn fill_rect_draws_expected_pixel() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.fill_rect(
        Rect {
            x: 2,
            y: 3,
            w: 5,
            h: 6,
        },
        Color::rgba(255, 32, 16, 255),
        Blend::Replace,
    );

    let diag = SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(diag.op_count, 2);
    assert_eq!(read_pixel(&target, 4, 4), Color::rgba(255, 32, 16, 255));
}

#[test]
fn triangle_updates_color_and_depth() {
    let mut target = Surface::new(32, 32, Format::Rgba8888).with_depth();
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
        Vertex::new(0.8, -0.8, 0.2, Color::rgba(0, 255, 0, 255)),
        Vertex::new(0.0, 0.8, 0.2, Color::rgba(0, 0, 255, 255)),
    ];
    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            depth_func: DepthFunc::Less,
            depth_write: true,
            ..RenderState3d::default()
        },
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let center = read_pixel(&target, 16, 16);
    assert!(center.r != 0 || center.g != 0 || center.b != 0);
    assert!(target.depth.as_ref().unwrap()[16 * 32 + 16] < 1.0);
}

#[test]
fn draw_mesh_matches_equivalent_draw_vertices() {
    let vertices = vec![
        Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
        Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
        Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 0, 0, 255)),
    ];
    let mesh = Mesh::new(
        Primitive::Triangles,
        vertices.clone(),
        Some(IndexBuffer::u16(vec![0, 1, 2])),
    );
    let mut vertices_list = DisplayList::default();
    vertices_list.clear(Color::rgba(0, 0, 0, 255));
    vertices_list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    let mut mesh_list = DisplayList::default();
    mesh_list.clear(Color::rgba(0, 0, 0, 255));
    mesh_list
        .draw_mesh(mesh, None, IDENTITY_MVP, RenderState3d::default())
        .unwrap();

    let mut vertices_target = Surface::new(16, 16, Format::Rgba8888);
    let mut mesh_target = Surface::new(16, 16, Format::Rgba8888);
    SoftBackend
        .render(&vertices_list, &mut vertices_target)
        .unwrap();
    SoftBackend.render(&mesh_list, &mut mesh_target).unwrap();
    assert_eq!(vertices_target.pixels, mesh_target.pixels);
}

#[test]
fn material_modes_render_through_fixed_pipeline() {
    let mesh = Mesh::new(
        Primitive::Triangles,
        vec![
            Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 0, 0, 255)),
            Vertex::new(0.8, -0.8, 0.2, Color::rgba(0, 255, 0, 255)),
            Vertex::new(0.0, 0.8, 0.2, Color::rgba(0, 0, 255, 255)),
        ],
        Some(IndexBuffer::u16(vec![0, 1, 2])),
    );
    let mut texture_surface = Surface::new(2, 2, Format::Rgba8888);
    texture_surface.pixels = vec![
        24, 192, 64, 255, 24, 192, 64, 255, 24, 192, 64, 255, 24, 192, 64, 255,
    ];
    let texture = fgfx_core::Texture::new(texture_surface);

    let mut solid_list = DisplayList::default();
    solid_list.clear(Color::rgba(0, 0, 0, 255));
    solid_list
        .draw_mesh_material(
            mesh.clone(),
            Material::new(
                MaterialMode::SolidColor,
                Color::rgba(180, 48, 220, 255),
                None,
            ),
            IDENTITY_MVP,
            RenderState3d::default(),
        )
        .unwrap();
    let mut solid_target = Surface::new(32, 32, Format::Rgba8888);
    SoftBackend.render(&solid_list, &mut solid_target).unwrap();
    assert_eq!(
        read_pixel(&solid_target, 16, 16),
        Color::rgba(180, 48, 220, 255)
    );

    let mut textured_list = DisplayList::default();
    textured_list.clear(Color::rgba(0, 0, 0, 255));
    textured_list
        .draw_mesh_material(
            mesh,
            Material::new(
                MaterialMode::Textured,
                Color::rgba(128, 255, 128, 255),
                Some(texture),
            ),
            IDENTITY_MVP,
            RenderState3d::default(),
        )
        .unwrap();
    let mut textured_target = Surface::new(32, 32, Format::Rgba8888);
    SoftBackend
        .render(&textured_list, &mut textured_target)
        .unwrap();
    assert_eq!(
        read_pixel(&textured_target, 16, 16),
        Color::rgba(12, 192, 32, 255)
    );
}

#[test]
fn lambert_lighting_affects_material_rgb_only() {
    let mesh = Mesh::new(
        Primitive::Triangles,
        vec![
            Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 255)),
            Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 255)),
            Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 255, 255, 255)),
        ],
        None,
    );
    let mut material = Material::new(
        MaterialMode::SolidColor,
        Color::rgba(200, 100, 50, 255),
        None,
    );
    material.shading = MaterialShading::Lambert;

    let mut directional_state = RenderState3d::default();
    directional_state.lights.push(Light::directional(
        0.0,
        0.0,
        1.0,
        Color::rgba(255, 255, 255, 255),
    ));

    let mut list = DisplayList::default();
    list.clear(Color::rgba(0, 0, 0, 255));
    list.draw_mesh_material(
        mesh.clone(),
        material.clone(),
        IDENTITY_MVP,
        directional_state,
    )
    .unwrap();
    let mut target = Surface::new(32, 32, Format::Rgba8888);
    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 16, 16), Color::rgba(200, 100, 50, 255));

    let mut point_state = RenderState3d::default();
    point_state.ambient_light = Color::rgba(32, 32, 32, 255);
    point_state.lights.push(Light::point(
        0.0,
        0.0,
        1.0,
        4.0,
        Color::rgba(255, 255, 255, 255),
    ));

    let mut point_list = DisplayList::default();
    point_list.clear(Color::rgba(0, 0, 0, 255));
    point_list
        .draw_mesh_material(mesh, material, IDENTITY_MVP, point_state)
        .unwrap();
    let mut point_target = Surface::new(32, 32, Format::Rgba8888);
    SoftBackend.render(&point_list, &mut point_target).unwrap();
    let center = read_pixel(&point_target, 16, 16);
    assert!(center.r > 32 && center.g > 16 && center.b > 8);
    assert_eq!(center.a, 255);
}

#[test]
fn points_and_lines_respect_3d_clip_and_color_mask() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let points = vec![
        Vertex::new(-0.733_333, 0.733_333, 0.2, Color::rgba(255, 0, 0, 255)),
        Vertex::new(-0.333_333, 0.333_333, 0.2, Color::rgba(255, 0, 0, 255)),
    ];
    let line = vec![
        Vertex::new(-0.466_667, -0.466_667, 0.2, Color::rgba(255, 255, 0, 255)),
        Vertex::new(0.466_667, 0.466_667, 0.2, Color::rgba(255, 255, 0, 255)),
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.push_state().unwrap();
    list.clip_rect(Rect::new(4, 4, 8, 8));
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Points,
        vertices: points,
        indices: vec![1, 0],
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Lines,
        vertices: line,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            color_write_mask: ColorWriteMask::G,
            ..RenderState3d::default()
        },
    });
    list.pop_state().unwrap();

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 2, 2), Color::rgba(0, 0, 0, 255));
    assert_eq!(read_pixel(&target, 5, 5), Color::rgba(255, 0, 0, 255));
    assert_eq!(read_pixel(&target, 8, 7), Color::rgba(0, 255, 0, 255));
}

#[test]
fn rgb565_texture_blends_through_3d_pipeline() {
    let mut target = Surface::new(24, 24, Format::Rgba8888);
    let mut texture = Surface::new(2, 2, Format::Rgb565);
    texture.pixels = vec![0x1f, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x1f, 0x00];
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex::new(-0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 128)),
        Vertex::new(0.8, -0.8, 0.2, Color::rgba(255, 255, 255, 128)),
        Vertex::new(0.0, 0.8, 0.2, Color::rgba(255, 255, 255, 128)),
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(255, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: Some(texture),
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            blend: Blend::SrcOver,
            ..RenderState3d::default()
        },
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let center = read_pixel(&target, 12, 12);
    assert!((126..=128).contains(&center.r));
    assert_eq!(center.g, 0);
    assert!((127..=129).contains(&center.b));
    assert_eq!(center.a, 255);
}

#[test]
fn near_plane_clips_lines() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex {
            x: 0.0,
            y: 0.0,
            z: 0.0,
            w: -0.000_001,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: 0.2,
            y: 0.0,
            z: 0.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(0, 255, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Lines,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let pixel = read_pixel(&target, 10, 8);
    assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
}

#[test]
fn near_plane_clips_triangles() {
    let mut target = Surface::new(24, 24, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex {
            x: 0.0,
            y: 0.0,
            z: 0.0,
            w: -0.000_001,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: -0.4,
            y: -0.4,
            z: 0.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(0, 255, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: 0.4,
            y: -0.4,
            z: 0.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(0, 0, 255, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let pixel = read_pixel(&target, 12, 18);
    assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
}

#[test]
fn near_plane_rejects_all_behind_triangles() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex {
            x: -0.2,
            y: -0.2,
            z: 0.0,
            w: -0.000_001,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: 0.2,
            y: -0.2,
            z: 0.0,
            w: -0.000_001,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: 0.0,
            y: 0.2,
            z: 0.0,
            w: -0.000_001,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 0, 0, 255));
}

#[test]
fn frustum_rejects_points_outside_z_even_without_depth_clip() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![Vertex {
        x: 0.0,
        y: 0.0,
        z: 2.0,
        w: 1.0,
        u: 0.0,
        v: 0.0,
        color: Color::rgba(255, 0, 0, 255),
        normal_x: 0.0,
        normal_y: 0.0,
        normal_z: 1.0,
    }];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Points,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 0, 0, 255));
}

#[test]
fn depth_clip_mode_clamp_allows_far_point() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![Vertex {
        x: 0.0,
        y: 0.0,
        z: 2.0,
        w: 1.0,
        u: 0.0,
        v: 0.0,
        color: Color::rgba(255, 0, 0, 255),
        normal_x: 0.0,
        normal_y: 0.0,
        normal_z: 1.0,
    }];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Points,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            depth_clip_mode: DepthClipMode::Clamp,
            depth_clip: true,
            ..RenderState3d::default()
        },
    });

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 8, 8), Color::rgba(255, 0, 0, 255));
}

#[test]
fn depth_clip_mode_disabled_keeps_depth_clip_guard() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let rejected = vec![Vertex {
        x: 0.0,
        y: 0.0,
        z: 2.0,
        w: 1.0,
        u: 0.0,
        v: 0.0,
        color: Color::rgba(255, 0, 0, 255),
        normal_x: 0.0,
        normal_y: 0.0,
        normal_z: 1.0,
    }];
    let accepted = vec![Vertex {
        color: Color::rgba(0, 255, 0, 255),
        ..rejected[0]
    }];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Points,
        vertices: rejected,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            depth_clip_mode: DepthClipMode::Disabled,
            depth_clip: true,
            ..RenderState3d::default()
        },
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Points,
        vertices: accepted,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d {
            depth_clip_mode: DepthClipMode::Disabled,
            depth_clip: false,
            ..RenderState3d::default()
        },
    });

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 8, 8), Color::rgba(0, 255, 0, 255));
}

#[test]
fn frustum_clips_lines_against_xy_planes() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex::new(-0.2, 0.0, 0.0, Color::rgba(0, 255, 0, 255)),
        Vertex::new(2.0, 0.0, 0.0, Color::rgba(255, 0, 0, 255)),
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Lines,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let pixel = read_pixel(&target, 9, 8);
    assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
}

#[test]
fn frustum_clips_triangles_against_z_planes() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    let vertices = vec![
        Vertex {
            x: 0.0,
            y: 0.8,
            z: 2.0,
            w: 1.0,
            u: 0.5,
            v: 1.0,
            color: Color::rgba(255, 0, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: -0.6,
            y: -0.6,
            z: 0.0,
            w: 1.0,
            u: 0.0,
            v: 0.0,
            color: Color::rgba(0, 255, 0, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
        Vertex {
            x: 0.6,
            y: -0.6,
            z: 0.0,
            w: 1.0,
            u: 1.0,
            v: 0.0,
            color: Color::rgba(0, 0, 255, 255),
            normal_x: 0.0,
            normal_y: 0.0,
            normal_z: 1.0,
        },
    ];

    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.commands.push(Command::DrawVertices {
        primitive: Primitive::Triangles,
        vertices,
        indices: Vec::new(),
        texture: None,
        mvp: IDENTITY_MVP,
        state: RenderState3d::default(),
    });

    SoftBackend.render(&list, &mut target).unwrap();
    let pixel = read_pixel(&target, 8, 10);
    assert!(pixel.r != 0 || pixel.g != 0 || pixel.b != 0);
}

#[test]
fn fill_path_uses_even_odd_polygon() {
    let mut target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.fill_path(
        vec![
            Point { x: 4, y: 4 },
            Point { x: 12, y: 4 },
            Point { x: 8, y: 12 },
        ],
        Color::rgba(255, 255, 0, 255),
        Blend::Replace,
    );

    SoftBackend.render(&list, &mut target).unwrap();
    assert_eq!(read_pixel(&target, 8, 6), Color::rgba(255, 255, 0, 255));
}

#[test]
fn soft_estimate_is_deterministic() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();

    list.fill_rect(
        Rect {
            x: 2,
            y: 2,
            w: 4,
            h: 4,
        },
        Color::rgba(255, 0, 0, 255),
        Blend::Replace,
    );

    let plan = list.plan_for_backend(
        &target,
        &SoftBackend,
        Default::default(),
        FramePlanLimits {
            dirty_capacity: 4,
            tile_capacity: 8,
            barrier_capacity: 4,
            pass_capacity: 4,
            fallback_surface_capacity: 4,
            composite_capacity: 4,
        },
    );

    assert_eq!(plan.cost.cpu_cycles, 256);
    assert_eq!(plan.cost.gpu_cycles, 0);
    assert_eq!(plan.cost.bus_bytes_written, 64);
    assert_eq!(plan.cost.submit_count, 1);
    assert_eq!(plan.cost.barrier_count, 0);
    assert_eq!(plan.cost.command_bytes, 32);
}

#[test]
fn planned_gradient_fallback_matches_soft() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 32, 32),
        Color::rgba(16, 16, 16, 255),
        Blend::Replace,
    );
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });
    list.fill_rect(
        Rect::new(20, 20, 6, 6),
        Color::rgba(0, 255, 0, 255),
        Blend::Replace,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::StaticCommand
    );
    assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
    assert!(plan.fallback_surfaces[0].cache_key_stable);
    assert_eq!(plan.stats.cacheable_fallback_count, 1);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.native_soft_emulated_passes, 2);
    assert_eq!(stats.independent_fallback_passes, 1);
    assert_eq!(stats.fallback_downgrades, 0);
    assert!(stats.high_watermark > 0);
}

#[test]
fn planned_mask_fallback_matches_soft() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut mask = Surface::new(4, 4, Format::A8);
    for (index, byte) in mask.pixels.iter_mut().enumerate() {
        *byte = (index * 16) as u8;
    }

    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(32, 32, 32, 255),
        Blend::Replace,
    );
    list.commands.push(Command::MaskBlend {
        mask,
        mask_rect: Rect::new(0, 0, 4, 4),
        dst_rect: Rect::new(4, 4, 4, 4),
        color: Color::rgba(255, 255, 0, 255),
        blend: Blend::SrcOver,
    });

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::ExternalResourceDependent
    );
    assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
    assert!(!plan.fallback_surfaces[0].cache_key_stable);
    assert_eq!(plan.stats.resource_dependent_fallback_count, 1);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 1);
}

#[test]
fn glyph_run_helper_matches_manual_mask_blends() {
    let mut atlas = GlyphAtlas::new(8, 4, 2);
    atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
    atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();
    let color = Color::rgba(200, 20, 40, 255);
    let clear = Color::rgba(4, 5, 6, 255);

    let (mask_a, rect_a) = atlas.mask_surface(1).unwrap();
    let (mask_b, rect_b) = atlas.mask_surface(2).unwrap();
    let mut manual = DisplayList::default();
    manual.clear(clear);
    manual.commands.push(Command::MaskBlend {
        mask: mask_a,
        mask_rect: rect_a,
        dst_rect: Rect::new(1, 1, 2, 2),
        color,
        blend: Blend::SrcOver,
    });
    manual.commands.push(Command::MaskBlend {
        mask: mask_b,
        mask_rect: rect_b,
        dst_rect: Rect::new(4, 2, 2, 2),
        color,
        blend: Blend::SrcOver,
    });

    let mut expanded = DisplayList::default();
    expanded.clear(clear);
    expanded
        .glyph_run_mask_blend(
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
            color,
            Blend::SrcOver,
        )
        .unwrap();

    let mut manual_target = Surface::new(8, 5, Format::Rgba8888);
    let mut expanded_target = manual_target.clone();
    SoftBackend.render(&manual, &mut manual_target).unwrap();
    SoftBackend.render(&expanded, &mut expanded_target).unwrap();
    assert_eq!(manual_target.pixels, expanded_target.pixels);
}

#[test]
fn text_mask_blend_helper_matches_manual_mask_blends() {
    let mut atlas = GlyphAtlas::new(8, 4, 2);
    atlas.upload(1, 2, 2, &[255, 128, 64, 0], 2).unwrap();
    atlas.upload(2, 2, 2, &[0, 64, 128, 255], 2).unwrap();
    let color = Color::rgba(200, 20, 40, 255);
    let clear = Color::rgba(4, 5, 6, 255);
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

    let (mask_a, rect_a) = atlas.mask_surface(1).unwrap();
    let (mask_b, rect_b) = atlas.mask_surface(2).unwrap();
    let mut manual = DisplayList::default();
    manual.clear(clear);
    manual.commands.push(Command::MaskBlend {
        mask: mask_a,
        mask_rect: rect_a,
        dst_rect: Rect::new(2, 1, 2, 2),
        color,
        blend: Blend::SrcOver,
    });
    manual.commands.push(Command::MaskBlend {
        mask: mask_b,
        mask_rect: rect_b,
        dst_rect: Rect::new(4, 2, 2, 2),
        color,
        blend: Blend::SrcOver,
    });

    let mut expanded = DisplayList::default();
    expanded.clear(clear);
    expanded
        .text_mask_blend(&atlas, &layout, color, Blend::SrcOver)
        .unwrap();

    let mut manual_target = Surface::new(10, 6, Format::Rgba8888);
    let mut expanded_target = manual_target.clone();
    SoftBackend.render(&manual, &mut manual_target).unwrap();
    SoftBackend.render(&expanded, &mut expanded_target).unwrap();
    assert_eq!(manual_target.pixels, expanded_target.pixels);
}

#[test]
fn planned_path_fallback_downgrades_but_matches_soft() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(8, 8, 8, 255),
        Blend::Replace,
    );
    list.fill_path(
        vec![
            Point { x: 4, y: 4 },
            Point { x: 12, y: 4 },
            Point { x: 8, y: 12 },
        ],
        Color::rgba(255, 0, 255, 255),
        Blend::Replace,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.fallback_downgrades, 1);
    assert_eq!(stats.downgraded_unsafe_fallbacks, 1);
    assert_eq!(stats.ordered_direct_passes, 1);
}

#[test]
fn planned_fill_path_src_over_fallback_matches_soft() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(16, 24, 32, 255),
        Blend::Replace,
    );
    list.fill_path(
        vec![
            Point { x: 4, y: 4 },
            Point { x: 12, y: 4 },
            Point { x: 8, y: 12 },
        ],
        Color::rgba(255, 0, 255, 160),
        Blend::SrcOver,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::StaticCommand
    );
    assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 1);
    assert_eq!(stats.executed_path_fallbacks, 1);
    assert_eq!(stats.fallback_downgrades, 0);
}

#[test]
fn planned_stateful_fill_path_is_ordered_direct() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(8, 12, 16, 255),
        Blend::Replace,
    );
    list.push_state().unwrap();
    list.clip_rect(Rect::new(3, 3, 10, 10));
    list.set_opacity(128);
    list.set_transform(Transform2d {
        m00: 65_536,
        m01: 0,
        m02: 2 * 65_536,
        m10: 0,
        m11: 65_536,
        m12: 1 * 65_536,
    });
    list.fill_path(
        vec![
            Point { x: 2, y: 2 },
            Point { x: 10, y: 2 },
            Point { x: 6, y: 10 },
        ],
        Color::rgba(255, 0, 0, 255),
        Blend::SrcOver,
    );
    list.pop_state().unwrap();

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.fallback_surfaces.len(), 0);
    assert_eq!(plan.stats.fallback_independent, 0);
    assert_eq!(plan.stats.fallback_ordered_direct, 1);
    assert_eq!(
        plan.passes
            .iter()
            .filter(|pass| pass.fallback == FallbackKind::OrderedDirectSoftware)
            .count(),
        1
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.ordered_direct_passes, 1);
}

#[test]
fn planned_stateful_bounded_fallbacks_are_ordered_direct() {
    let target = Surface::new(24, 24, Format::Rgba8888);
    let src = quad_source();
    let mut mask = Surface::new(4, 4, Format::A8);
    mask.pixels.copy_from_slice(&[
        255, 196, 96, 0, 196, 255, 128, 32, 96, 128, 255, 196, 0, 32, 196, 255,
    ]);

    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 24, 24),
        Color::rgba(8, 12, 16, 255),
        Blend::Replace,
    );
    list.push_state().unwrap();
    list.clip_rect(Rect::new(2, 2, 18, 18));
    list.set_opacity(176);
    list.set_transform(Transform2d {
        m00: 65_536,
        m01: 0,
        m02: 65_536,
        m10: 0,
        m11: 65_536,
        m12: 65_536,
    });
    list.gradient_rect(
        Rect::new(3, 3, 8, 6),
        Color::rgba(255, 32, 16, 255),
        Color::rgba(16, 32, 255, 255),
        true,
        Blend::SrcOver,
    );
    list.mask_blend(
        mask,
        Rect::new(0, 0, 4, 4),
        Rect::new(10, 4, 8, 8),
        Color::rgba(40, 220, 120, 192),
        Blend::SrcOver,
    )
    .unwrap();
    list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(6, 12, 8, 8),
        affine_identity_to(6, 12),
        Filter::Nearest,
        Blend::Add,
        AlphaMode::Straight,
    );
    list.pop_state().unwrap();

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.fallback_surfaces.len(), 0);
    assert_eq!(plan.synthetic_composites.len(), 0);
    assert_eq!(plan.stats.fallback_independent, 0);
    assert_eq!(plan.stats.fallback_ordered_direct, 1);
    assert_eq!(
        plan.passes
            .iter()
            .filter(|pass| pass.fallback == FallbackKind::OrderedDirectSoftware)
            .count(),
        1
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.ordered_direct_passes, 1);
}

#[test]
fn planned_stroke_path_add_fallback_matches_soft() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(4, 8, 12, 255),
        Blend::Replace,
    );
    list.commands.push(Command::StrokePath {
        points: vec![
            Point { x: 3, y: 3 },
            Point { x: 12, y: 3 },
            Point { x: 12, y: 12 },
            Point { x: 3, y: 12 },
        ],
        closed: true,
        color: Color::rgba(32, 64, 128, 96),
        blend: Blend::Add,
    });

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 1);
    assert_eq!(stats.executed_path_fallbacks, 1);
    assert_eq!(stats.fallback_downgrades, 0);
}

#[test]
fn planned_affine_fallback_matches_soft() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let src = quad_source();
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(8, 12, 16, 255),
        Blend::Replace,
    );
    list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.fallback_surfaces.len(), 1);
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::ExternalResourceDependent
    );
    assert_ne!(plan.fallback_surfaces[0].cache_key, 0);
    assert!(!plan.fallback_surfaces[0].cache_key_stable);
    assert_eq!(plan.stats.resource_dependent_fallback_count, 1);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 1);
    assert_eq!(stats.fallback_downgrades, 0);
}

#[test]
fn planned_affine_replace_fallback_downgrades() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let src = quad_source();
    let mut list = DisplayList::default();
    list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::Replace,
        AlphaMode::Straight,
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.passes[0].fallback, FallbackKind::OrderedDirectSoftware);
    assert!(plan.fallback_surfaces.is_empty());
    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
}

#[test]
fn planned_scratch_shortage_downgrades() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 8);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.fallback_downgrades, 1);
    assert_eq!(stats.scratch_downgrades, 1);
}

#[test]
fn planned_affine_scratch_shortage_downgrades() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let src = quad_source();
    let mut list = DisplayList::default();
    list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 8);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.fallback_downgrades, 1);
    assert_eq!(stats.scratch_downgrades, 1);
}

#[test]
fn planned_path_point_scratch_shortage_downgrades() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_path(
        vec![
            Point { x: 4, y: 4 },
            Point { x: 12, y: 4 },
            Point { x: 8, y: 12 },
        ],
        Color::rgba(255, 0, 255, 160),
        Blend::SrcOver,
    );

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 330);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.fallback_downgrades, 1);
    assert_eq!(stats.scratch_downgrades, 1);
}

#[test]
fn planned_gradient_fallback_cache_hit_with_tiny_scratch() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let mut cache = FallbackCache::new(4096, 2);
    let (reference, first, first_stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, first.pixels);
    assert_eq!(first_stats.cache_misses, 1);
    assert_eq!(first_stats.cache_stores, 1);
    assert_eq!(first_stats.cache_hits, 0);
    assert!(first_stats.cache_bytes_used > 0);

    let (reference, second, second_stats) =
        render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
    assert_eq!(reference.pixels, second.pixels);
    assert_eq!(second_stats.cache_hits, 1);
    assert_eq!(second_stats.cache_misses, 0);
    assert_eq!(second_stats.fallback_downgrades, 0);
}

#[test]
fn planned_path_fallback_cache_hit() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_path(
        vec![
            Point { x: 4, y: 4 },
            Point { x: 12, y: 4 },
            Point { x: 8, y: 12 },
        ],
        Color::rgba(255, 0, 255, 160),
        Blend::SrcOver,
    );

    let mut cache = FallbackCache::new(1024, 2);
    let (reference, first, first_stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, first.pixels);
    assert_eq!(first_stats.cache_misses, 1);
    assert_eq!(first_stats.cache_stores, 1);
    assert_eq!(first_stats.executed_path_fallbacks, 1);

    let (reference, second, second_stats) =
        render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
    assert_eq!(reference.pixels, second.pixels);
    assert_eq!(second_stats.cache_hits, 1);
    assert_eq!(second_stats.scratch_downgrades, 0);
}

#[test]
fn planned_affine_fallback_uses_cache_with_resource_identity() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut src = quad_source();
    let mut registry = ResourceRegistry::new(1);
    registry
        .register_surface(&mut src, ResourceKind::Image, 0)
        .unwrap();

    let mut list = DisplayList::default();
    list.blit_affine(
        src.clone(),
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::ExternalResourceDependent
    );
    assert!(plan.fallback_surfaces[0].cache_key_stable);
    assert_eq!(plan.stats.cacheable_fallback_count, 1);
    assert_eq!(plan.stats.resource_dependent_fallback_count, 1);

    let mut cache = FallbackCache::new(2048, 2);
    let (reference, first, first_stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, first.pixels);
    assert_eq!(first_stats.cache_misses, 1);
    assert_eq!(first_stats.cache_stores, 1);
    assert_eq!(first_stats.cache_hits, 0);

    let (reference, second, second_stats) =
        render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
    assert_eq!(reference.pixels, second.pixels);
    assert_eq!(second_stats.cache_hits, 1);
    assert_eq!(second_stats.cache_misses, 0);
    assert_eq!(second_stats.cache_stores, 0);

    registry.bump(src.resource_id).unwrap();
    let slot = src.resource_slot.unwrap();
    registry.attach_surface(&mut src, slot).unwrap();
    let mut updated_list = DisplayList::default();
    updated_list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );

    let (reference, third, third_stats) =
        render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, third.pixels);
    assert_eq!(third_stats.cache_hits, 0);
    assert_eq!(third_stats.cache_misses, 1);
    assert_eq!(third_stats.cache_stores, 1);
}

#[test]
fn planned_mask_fallback_does_not_use_cache() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut mask = Surface::new(4, 4, Format::A8);
    for (index, byte) in mask.pixels.iter_mut().enumerate() {
        *byte = (index * 16) as u8;
    }

    let mut list = DisplayList::default();
    list.commands.push(Command::MaskBlend {
        mask,
        mask_rect: Rect::new(0, 0, 4, 4),
        dst_rect: Rect::new(4, 4, 4, 4),
        color: Color::rgba(255, 255, 0, 255),
        blend: Blend::SrcOver,
    });

    let mut cache = FallbackCache::new(1024, 2);
    let (reference, planned, stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.cache_hits, 0);
    assert_eq!(stats.cache_misses, 0);
    assert_eq!(stats.cache_stores, 0);
}

#[test]
fn planned_mask_fallback_uses_cache_with_resource_identity() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut mask = Surface::new(4, 4, Format::A8);
    let mut registry = ResourceRegistry::new(1);
    for (index, byte) in mask.pixels.iter_mut().enumerate() {
        *byte = (index * 16) as u8;
    }
    registry
        .register_surface(&mut mask, ResourceKind::Mask, 0)
        .unwrap();

    let mut list = DisplayList::default();
    list.commands.push(Command::MaskBlend {
        mask: mask.clone(),
        mask_rect: Rect::new(0, 0, 4, 4),
        dst_rect: Rect::new(4, 4, 4, 4),
        color: Color::rgba(255, 255, 0, 255),
        blend: Blend::SrcOver,
    });

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(
        plan.fallback_surfaces[0].cache_hint,
        FallbackCacheHint::ExternalResourceDependent
    );
    assert!(plan.fallback_surfaces[0].cache_key_stable);
    assert_eq!(plan.stats.cacheable_fallback_count, 1);
    assert_eq!(plan.stats.resource_dependent_fallback_count, 1);

    let mut cache = FallbackCache::new(2048, 2);
    let (reference, first, first_stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, first.pixels);
    assert_eq!(first_stats.cache_misses, 1);
    assert_eq!(first_stats.cache_stores, 1);
    assert_eq!(first_stats.cache_hits, 0);

    let (reference, second, second_stats) =
        render_reference_and_planned_with_cache(&list, &target, 0, &mut cache);
    assert_eq!(reference.pixels, second.pixels);
    assert_eq!(second_stats.cache_hits, 1);
    assert_eq!(second_stats.cache_misses, 0);
    assert_eq!(second_stats.cache_stores, 0);

    registry.bump(mask.resource_id).unwrap();
    let slot = mask.resource_slot.unwrap();
    registry.attach_surface(&mut mask, slot).unwrap();
    let mut updated_list = DisplayList::default();
    updated_list.commands.push(Command::MaskBlend {
        mask: mask.clone(),
        mask_rect: Rect::new(0, 0, 4, 4),
        dst_rect: Rect::new(4, 4, 4, 4),
        color: Color::rgba(255, 255, 0, 255),
        blend: Blend::SrcOver,
    });

    let (reference, third, third_stats) =
        render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, third.pixels);
    assert_eq!(third_stats.cache_hits, 0);
    assert_eq!(third_stats.cache_misses, 1);
    assert_eq!(third_stats.cache_stores, 1);

    cache.invalidate_resource(mask.resource_id);
    let (reference, fourth, fourth_stats) =
        render_reference_and_planned_with_cache(&updated_list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, fourth.pixels);
    assert_eq!(fourth_stats.cache_hits, 0);
    assert_eq!(fourth_stats.cache_misses, 1);
    assert_eq!(fourth_stats.cache_stores, 1);
}

#[test]
fn planned_cache_store_failure_keeps_pixels_correct() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let mut cache = FallbackCache::new(8, 1);
    let (reference, planned, stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.cache_misses, 1);
    assert_eq!(stats.cache_stores, 0);
    assert_eq!(stats.cache_store_failures, 1);
}

#[test]
fn planned_affine_cache_store_failure_keeps_pixels_correct() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut src = quad_source();
    let mut registry = ResourceRegistry::new(1);
    registry
        .register_surface(&mut src, ResourceKind::Image, 0)
        .unwrap();

    let mut list = DisplayList::default();
    list.blit_affine(
        src,
        Rect::new(0, 0, 4, 4),
        Rect::new(4, 4, 4, 4),
        affine_identity_to(4, 4),
        Filter::Nearest,
        Blend::SrcOver,
        AlphaMode::Straight,
    );

    let mut cache = FallbackCache::new(8, 1);
    let (reference, planned, stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.cache_misses, 1);
    assert_eq!(stats.cache_stores, 0);
    assert_eq!(stats.cache_store_failures, 1);
}

#[test]
fn cache_policy_budget_reject_keeps_pixels_correct() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let mut cache = FallbackCache::new(4096, 2);
    cache.set_policy(CachePolicy {
        cache_class: CacheClass::FallbackSurface,
        default_priority: CachePriority::Normal,
        byte_budget: 8,
        entry_budget: 2,
        allow_evict: true,
        allow_store: true,
    });
    let (reference, planned, stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.cache_misses, 1);
    assert_eq!(stats.cache_stores, 0);
    assert_eq!(stats.cache_store_failures, 1);
    assert_eq!(stats.cache_policy_budget_failures, 1);
}

#[test]
fn cache_policy_class_mismatch_keeps_default_behavior() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let mut cache = FallbackCache::new(4096, 2);
    cache.set_policy(CachePolicy {
        cache_class: CacheClass::Mask,
        default_priority: CachePriority::Normal,
        byte_budget: 8,
        entry_budget: 1,
        allow_evict: false,
        allow_store: true,
    });
    let (reference, planned, stats) =
        render_reference_and_planned_with_cache(&list, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.cache_misses, 1);
    assert_eq!(stats.cache_stores, 1);
    assert_eq!(stats.cache_store_failures, 0);
}

#[test]
fn cache_policy_lru_eviction_and_pinned_protection() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list_a = DisplayList::default();
    let mut list_b = DisplayList::default();
    list_a.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(255, 0, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });
    list_b.commands.push(Command::GradientRect {
        rect: Rect::new(4, 4, 12, 12),
        c0: Color::rgba(0, 255, 0, 255),
        c1: Color::rgba(0, 0, 255, 255),
        vertical: true,
        blend: Blend::Replace,
    });

    let mut cache = FallbackCache::new(4096, 1);
    cache.set_policy(CachePolicy {
        cache_class: CacheClass::FallbackSurface,
        default_priority: CachePriority::Normal,
        byte_budget: 4096,
        entry_budget: 1,
        allow_evict: true,
        allow_store: true,
    });
    let (_, _, first_stats) =
        render_reference_and_planned_with_cache(&list_a, &target, 4096, &mut cache);
    assert_eq!(first_stats.cache_stores, 1);
    let (reference, planned, second_stats) =
        render_reference_and_planned_with_cache(&list_b, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(second_stats.cache_stores, 1);
    assert_eq!(second_stats.cache_evictions, 1);

    cache.clear();
    cache.set_policy(CachePolicy {
        cache_class: CacheClass::FallbackSurface,
        default_priority: CachePriority::Pinned,
        byte_budget: 4096,
        entry_budget: 1,
        allow_evict: true,
        allow_store: true,
    });
    let (_, _, pinned_stats) =
        render_reference_and_planned_with_cache(&list_a, &target, 4096, &mut cache);
    assert_eq!(pinned_stats.cache_stores, 1);

    cache.set_policy(CachePolicy {
        cache_class: CacheClass::FallbackSurface,
        default_priority: CachePriority::Normal,
        byte_budget: 4096,
        entry_budget: 1,
        allow_evict: true,
        allow_store: true,
    });
    let (reference, planned, protected_stats) =
        render_reference_and_planned_with_cache(&list_b, &target, 4096, &mut cache);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(protected_stats.cache_stores, 0);
    assert_eq!(protected_stats.cache_store_failures, 1);
    assert_eq!(protected_stats.cache_policy_pinned_skips, 1);
}

#[test]
fn planned_layer_requires_workspace() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.begin_layer(Rect::new(4, 4, 8, 8), 128, Blend::SrcOver)
        .unwrap();
    list.fill_rect(
        Rect::new(4, 4, 8, 8),
        Color::rgba(0, 255, 0, 255),
        Blend::Replace,
    );
    list.end_layer().unwrap();
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.stats.layer_pass_count, 1);
    assert_eq!(plan.stats.layer_fallback_count, 1);

    let mut planned = target.clone();
    let err = SoftBackend
        .render_planned(&list, &mut planned, &plan, 0)
        .unwrap_err();
    assert_eq!(err.status(), FgfxStatus::NoMem);
    assert_eq!(err.message(), "layer workspace required");
    assert_eq!(err.stats.layer_passes, 1);
    assert_eq!(err.stats.layer_fallback_passes, 1);
}

#[test]
fn planned_layer_matches_soft_workspace() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::Clear {
        color: Color::rgba(20, 30, 40, 255),
    });
    list.begin_layer(Rect::new(4, 4, 8, 8), 192, Blend::SrcOver)
        .unwrap();
    list.fill_rect(
        Rect::new(4, 4, 8, 8),
        Color::rgba(0, 200, 0, 255),
        Blend::Replace,
    );
    list.begin_layer(Rect::new(6, 6, 4, 4), 128, Blend::Add)
        .unwrap();
    list.fill_rect(
        Rect::new(6, 6, 4, 4),
        Color::rgba(100, 0, 0, 255),
        Blend::Replace,
    );
    list.end_layer().unwrap();
    list.end_layer().unwrap();

    let (reference, planned, stats) =
        render_reference_and_planned_with_layer_workspace(&list, &target, 0);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.layer_passes, 2);
    assert_eq!(stats.layer_fallback_passes, 2);
}

#[test]
fn planned_state_prefixed_layer_matches_soft_workspace() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.commands.push(Command::Clear {
        color: Color::rgba(0, 0, 0, 255),
    });
    list.fill_rect(
        Rect::new(0, 0, 32, 32),
        Color::rgba(30, 30, 40, 255),
        Blend::Replace,
    );
    list.push_state().unwrap();
    list.clip_rect(Rect::new(8, 6, 8, 8));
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
    list.fill_rect(
        Rect::new(4, 4, 8, 8),
        Color::rgba(200, 80, 20, 255),
        Blend::Replace,
    );
    list.end_layer().unwrap();
    list.pop_state().unwrap();

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );

    let mut reference = target.clone();
    let mut planned = target.clone();
    let mut reference_workspace = LayerWorkspace::new(4096);
    let mut planned_workspace = LayerWorkspace::new(4096);
    SoftBackend
        .render_with_workspace(&list, &mut reference, &mut reference_workspace)
        .unwrap();
    SoftBackend
        .render_planned_with_workspace(&list, &mut planned, &plan, 0, &mut planned_workspace)
        .unwrap();
    assert_eq!(reference.pixels, planned.pixels);
}

#[test]
fn planned_shape_fallback_is_ordered_direct() {
    let target = Surface::new(32, 32, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rounded_rect(
        Rect::new(3, 3, 12, 10),
        4,
        Color::rgba(220, 50, 30, 255),
        Blend::Replace,
    );
    list.fill_rounded_rect_radii(
        Rect::new(16, 3, 12, 10),
        CornerRadii {
            top_left: 1,
            top_right: 5,
            bottom_right: 3,
            bottom_left: 6,
        },
        Color::rgba(40, 180, 90, 255),
        Blend::Replace,
    );
    list.stroke_rounded_rect(
        Rect::new(4, 18, 10, 8),
        3,
        2,
        Color::rgba(40, 120, 240, 255),
        Blend::SrcOver,
    );
    list.fill_ellipse(
        Rect::new(18, 17, 10, 8),
        Color::rgba(240, 180, 30, 220),
        Blend::SrcOver,
    );
    list.stroke_ellipse(
        Rect::new(7, 8, 16, 14),
        2,
        Color::rgba(200, 40, 200, 255),
        Blend::Add,
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.stats.fallback_independent, 0);
    assert_eq!(plan.stats.fallback_ordered_direct, 1);
    assert_eq!(plan.fallback_surfaces.len(), 0);
    assert_eq!(plan.synthetic_composites.len(), 0);

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.ordered_direct_passes, 1);
    assert_eq!(stats.cache_hits, 0);
    assert_eq!(stats.cache_misses, 0);
    assert_eq!(stats.cache_stores, 0);
    assert_eq!(stats.scratch_downgrades, 0);
}

#[test]
fn planned_styled_shape_state_restore_is_ordered_direct() {
    let target = Surface::new(32, 24, Format::Rgba8888);
    let mut list = DisplayList::default();
    let round_style = StrokeStyle {
        thickness: 3,
        cap: StrokeCap::Round,
        join: StrokeJoin::Round,
        ..StrokeStyle::solid(3)
    };
    list.clear(Color::rgba(7, 9, 13, 255));
    list.push_state().unwrap();
    list.clip_rect(Rect::new(4, 3, 22, 16));
    list.set_opacity(176);
    list.set_transform(Transform2d {
        m00: 65_536,
        m01: 0,
        m02: 2 * 65_536,
        m10: 0,
        m11: 65_536,
        m12: 1 * 65_536,
    });
    list.stroke_rounded_rect_radii(
        Rect::new(5, 4, 12, 8),
        CornerRadii {
            top_left: 2,
            top_right: 5,
            bottom_right: 4,
            bottom_left: 1,
        },
        round_style,
        Color::rgba(80, 160, 255, 255),
        Blend::SrcOver,
    )
    .unwrap();
    list.stroke_ellipse_styled(
        Rect::new(14, 8, 10, 6),
        round_style,
        Color::rgba(255, 220, 40, 255),
        Blend::Add,
    )
    .unwrap();
    list.pop_state().unwrap();
    list.fill_rect(
        Rect::new(0, 0, 4, 4),
        Color::rgba(30, 60, 220, 255),
        Blend::Replace,
    );

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.stats.fallback_independent, 0);
    assert_eq!(plan.stats.fallback_ordered_direct, 1);
    assert_eq!(plan.fallback_surfaces.len(), 0);
    assert_eq!(plan.synthetic_composites.len(), 0);

    let (reference, planned, stats) = render_reference_and_planned(&list, &target, 4096);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.independent_fallback_passes, 0);
    assert_eq!(stats.ordered_direct_passes, 1);
    assert_eq!(stats.cache_hits, 0);
    assert_eq!(stats.cache_misses, 0);
    assert_eq!(stats.cache_stores, 0);
    assert_eq!(read_pixel(&planned, 1, 1), Color::rgba(30, 60, 220, 255));
    assert_eq!(read_pixel(&planned, 30, 22), Color::rgba(7, 9, 13, 255));
}

#[test]
fn planned_shape_layer_matches_soft_workspace_and_shortage_fails() {
    let target = Surface::new(32, 24, Format::Rgba8888);
    let mut list = DisplayList::default();
    let style = StrokeStyle {
        thickness: 3,
        cap: StrokeCap::Round,
        join: StrokeJoin::Round,
        ..StrokeStyle::solid(3)
    };
    list.clear(Color::rgba(12, 14, 20, 255));
    list.begin_layer(Rect::new(4, 3, 22, 16), 192, Blend::SrcOver)
        .unwrap();
    list.fill_rounded_rect_radii(
        Rect::new(6, 5, 10, 8),
        CornerRadii {
            top_left: 2,
            top_right: 4,
            bottom_right: 3,
            bottom_left: 5,
        },
        Color::rgba(220, 70, 80, 255),
        Blend::Replace,
    );
    list.stroke_ellipse_styled(
        Rect::new(15, 8, 10, 6),
        style,
        Color::rgba(60, 210, 240, 255),
        Blend::SrcOver,
    )
    .unwrap();
    list.end_layer().unwrap();

    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    assert_eq!(plan.stats.layer_pass_count, 1);
    assert_eq!(plan.stats.layer_fallback_count, 1);
    assert_eq!(plan.stats.fallback_independent, 0);
    assert_eq!(plan.fallback_surfaces.len(), 0);

    let (reference, planned, stats) =
        render_reference_and_planned_with_layer_workspace(&list, &target, 0);
    assert_eq!(reference.pixels, planned.pixels);
    assert_eq!(stats.layer_passes, 1);
    assert_eq!(stats.layer_fallback_passes, 1);
    assert_eq!(stats.ordered_direct_passes, 1);
    assert_eq!(stats.independent_fallback_passes, 0);

    let mut planned = target.clone();
    let mut tiny_workspace = LayerWorkspace::new(8);
    let err = SoftBackend
        .render_planned_with_workspace(&list, &mut planned, &plan, 0, &mut tiny_workspace)
        .unwrap_err();
    assert_eq!(err.status(), FgfxStatus::NoMem);
    assert_eq!(err.message(), "layer workspace too small");
    assert_eq!(err.stats.layer_passes, 1);
    assert_eq!(err.stats.layer_fallback_passes, 1);
    assert_eq!(err.stats.ordered_direct_passes, 1);
    assert_eq!(err.stats.independent_fallback_passes, 0);
}

#[test]
fn planned_layer_workspace_shortage_fails() {
    let target = Surface::new(16, 16, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.begin_layer(Rect::new(0, 0, 16, 16), 255, Blend::Replace)
        .unwrap();
    list.fill_rect(
        Rect::new(0, 0, 16, 16),
        Color::rgba(255, 0, 0, 255),
        Blend::Replace,
    );
    list.end_layer().unwrap();
    let plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    let mut planned = target.clone();
    let mut tiny_workspace = LayerWorkspace::new(8);
    let err = SoftBackend
        .render_planned_with_workspace(&list, &mut planned, &plan, 0, &mut tiny_workspace)
        .unwrap_err();
    assert_eq!(err.status(), FgfxStatus::NoMem);
    assert_eq!(err.message(), "layer workspace too small");
    assert_eq!(err.stats.layer_passes, 1);
    assert_eq!(err.stats.layer_fallback_passes, 1);
    assert_eq!(err.stats.ordered_direct_passes, 1);
}

#[test]
fn planned_unsupported_pass_fails() {
    let target = Surface::new(8, 8, Format::Rgba8888);
    let mut list = DisplayList::default();
    list.fill_rect(
        Rect::new(0, 0, 4, 4),
        Color::rgba(255, 0, 0, 255),
        Blend::Replace,
    );
    let mut plan = list.plan_for_backend(
        &target,
        &LimitedBackend,
        Default::default(),
        planned_limits(),
    );
    plan.passes[0].kind = RenderPassKind::Unsupported;
    let mut planned = target.clone();
    let err = SoftBackend
        .render_planned(&list, &mut planned, &plan, 0)
        .unwrap_err();
    assert_eq!(err.status(), FgfxStatus::Unsupported);
    assert_eq!(err.message(), "unsupported render pass");
    assert_eq!(err.stats.unsupported_passes, 1);
}
