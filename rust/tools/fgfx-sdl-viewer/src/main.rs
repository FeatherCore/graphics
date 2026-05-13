//! FGFX source note / FGFX 源码说明:
//! Host-side Rust tooling/build glue; generated OUT_DIR files are not hand-edited.
//! 主机侧 Rust 工具/构建胶水；OUT_DIR 生成文件不手工编辑。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use std::env;
use std::fs::{self, File};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::time::Duration;

use fgfx_core::{BarrierPlan, Format, Surface, SurfaceState};
use sdl2::event::Event;
use sdl2::keyboard::Keycode;
use sdl2::pixels::PixelFormatEnum;
use sdl2::render::Canvas;
use sdl2::video::Window;

mod generated_scenes {
    use fgfx_backends::*;
    use fgfx_core::*;

    include!(concat!(env!("OUT_DIR"), "/fgfx_vector_scenes.rs"));
}

const DEFAULT_DUMP_DIR: &str = "build/dumps";

fn usage(program: &str) {
    eprintln!(
        "Usage: {program} [--list] [--scene NAME] [--scale N]\n\
         \n\
         Options:\n\
           --list        List generated vector scenes and exit.\n\
           --scene NAME  Select a scene by name.\n\
           --scale N     Integer window scale, default 8.\n\
           --dump FILE   Render selected scene to a PPM/P6 file without opening a window.\n\
           --dump-dir D  Render all scenes to PPM/P6 files in directory D."
    );
}

fn list_scenes() {
    for scene in generated_scenes::VECTOR_SCENES {
        println!(
            "{} {} {}x{}",
            scene.name, scene.profile, scene.width, scene.height
        );
    }
}

struct ViewerArgs {
    list: bool,
    scene: Option<String>,
    scale: u32,
    dump: Option<PathBuf>,
    dump_dir: Option<PathBuf>,
}

fn parse_args() -> Result<ViewerArgs, i32> {
    let mut args = env::args();
    let program = args.next().unwrap_or_else(|| "fgfx-sdl-viewer".to_string());
    let mut list = false;
    let mut scene = None;
    let mut scale = 8u32;
    let mut dump = None;
    let mut dump_dir = None;

    while let Some(arg) = args.next() {
        match arg.as_str() {
            "--list" => list = true,
            "--scene" => {
                let Some(name) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                scene = Some(name);
            }
            "--scale" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                scale = value.parse::<u32>().unwrap_or(8).max(1);
            }
            "--dump" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                dump = Some(PathBuf::from(value));
            }
            "--dump-dir" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                dump_dir = Some(PathBuf::from(value));
            }
            _ => {
                usage(&program);
                return Err(1);
            }
        }
    }

    Ok(ViewerArgs {
        list,
        scene,
        scale,
        dump,
        dump_dir,
    })
}

fn draw_scene(canvas: &mut Canvas<Window>, index: usize) -> Result<Surface, String> {
    let scene = &generated_scenes::VECTOR_SCENES[index];
    let mut surface = (scene.render)();

    if surface.format != Format::Rgba8888 {
        return Err("SDL viewer currently expects RGBA8888 scenes".to_string());
    }

    let mut barrier_plan = BarrierPlan::new(4);
    surface.prepare(SurfaceState::CPU_READ, &mut barrier_plan);

    upload_surface(canvas, &surface)?;
    canvas
        .window_mut()
        .set_title(&format!(
            "FGFX SDL Viewer - {}/{} {} [{}] ({}x{})",
            index + 1,
            generated_scenes::VECTOR_SCENES.len(),
            scene.name,
            scene.profile,
            scene.width,
            scene.height
        ))
        .map_err(|err| err.to_string())?;
    Ok(surface)
}

fn upload_surface(canvas: &mut Canvas<Window>, surface: &Surface) -> Result<(), String> {
    let texture_creator = canvas.texture_creator();
    let mut texture = texture_creator
        .create_texture_streaming(PixelFormatEnum::ABGR8888, surface.width, surface.height)
        .map_err(|err| err.to_string())?;

    texture
        .update(None, &surface.pixels, surface.stride as usize)
        .map_err(|err| err.to_string())?;

    canvas.clear();
    canvas.copy(&texture, None, None)?;
    canvas.present();
    Ok(())
}

fn scene_dump_name(scene_name: &str) -> PathBuf {
    let name: String = format!("fgfx-{scene_name}.ppm")
        .chars()
        .map(|ch| {
            if ch.is_ascii_alphanumeric() || ch == '-' || ch == '_' || ch == '.' {
                ch
            } else {
                '_'
            }
        })
        .collect();
    PathBuf::from(name)
}

fn scene_default_dump_path(scene_name: &str) -> PathBuf {
    Path::new(DEFAULT_DUMP_DIR).join(scene_dump_name(scene_name))
}

fn write_ppm(path: &Path, surface: &Surface) -> Result<(), String> {
    if surface.format != Format::Rgba8888 {
        return Err("PPM dump currently expects RGBA8888 scenes".to_string());
    }

    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|err| err.to_string())?;
        }
    }

    let mut file = File::create(path).map_err(|err| err.to_string())?;
    write!(file, "P6\n{} {}\n255\n", surface.width, surface.height)
        .map_err(|err| err.to_string())?;

    for y in 0..surface.height as usize {
        let row = &surface.pixels[y * surface.stride as usize..];
        for x in 0..surface.width as usize {
            let base = x * 4;
            file.write_all(&row[base..base + 3])
                .map_err(|err| err.to_string())?;
        }
    }

    Ok(())
}

fn dump_scene(index: usize, path: &Path) -> Result<(), String> {
    let mut surface = (generated_scenes::VECTOR_SCENES[index].render)();
    let mut barrier_plan = BarrierPlan::new(4);
    surface.prepare(SurfaceState::CPU_READ, &mut barrier_plan);

    write_ppm(path, &surface)?;
    println!("Wrote {}", path.display());
    Ok(())
}

fn dump_all_scenes(dir: &Path) -> Result<(), String> {
    fs::create_dir_all(dir).map_err(|err| err.to_string())?;
    for (index, scene) in generated_scenes::VECTOR_SCENES.iter().enumerate() {
        dump_scene(index, &dir.join(scene_dump_name(scene.name)))?;
    }
    Ok(())
}

fn main() {
    let args = match parse_args() {
        Ok(parsed) => parsed,
        Err(code) => std::process::exit(code),
    };

    if args.list {
        list_scenes();
        return;
    }

    let mut scene_index = if let Some(name) = args.scene {
        match generated_scenes::find_scene(&name) {
            Some(index) => index,
            None => {
                eprintln!("Unknown scene: {name}");
                list_scenes();
                std::process::exit(1);
            }
        }
    } else {
        0
    };

    if generated_scenes::VECTOR_SCENES.is_empty() {
        eprintln!("No generated vector scenes");
        std::process::exit(1);
    }

    if let Some(dir) = args.dump_dir {
        if let Err(err) = dump_all_scenes(&dir) {
            eprintln!("dump failed: {err}");
            std::process::exit(1);
        }
        return;
    }

    if let Some(path) = args.dump {
        if let Err(err) = dump_scene(scene_index, &path) {
            eprintln!("dump failed: {err}");
            std::process::exit(1);
        }
        return;
    }

    let scene = &generated_scenes::VECTOR_SCENES[scene_index];
    let sdl = sdl2::init().expect("failed to initialize SDL");
    let video = sdl.video().expect("failed to initialize SDL video");
    let window = video
        .window(
            "FGFX SDL Viewer",
            scene.width * args.scale,
            scene.height * args.scale,
        )
        .position_centered()
        .resizable()
        .build()
        .expect("failed to create SDL window");
    let mut canvas = window
        .into_canvas()
        .accelerated()
        .present_vsync()
        .build()
        .or_else(|_| {
            video
                .window(
                    "FGFX SDL Viewer",
                    scene.width * args.scale,
                    scene.height * args.scale,
                )
                .position_centered()
                .resizable()
                .build()
                .map_err(|err| err.to_string())?
                .into_canvas()
                .software()
                .build()
                .map_err(|err| err.to_string())
        })
        .expect("failed to create SDL renderer");

    canvas
        .set_logical_size(scene.width, scene.height)
        .expect("failed to set logical size");
    draw_scene(&mut canvas, scene_index).expect("failed to draw initial scene");
    println!(
        "Keys: Left/Right switch scenes, D dump current scene to {DEFAULT_DUMP_DIR}, R rerender, Esc quit"
    );

    let mut event_pump = sdl.event_pump().expect("failed to get SDL event pump");
    'running: loop {
        for event in event_pump.poll_iter() {
            match event {
                Event::Quit { .. }
                | Event::KeyDown {
                    keycode: Some(Keycode::Escape),
                    ..
                } => break 'running,
                Event::KeyDown {
                    keycode: Some(Keycode::Right),
                    ..
                } => {
                    scene_index = (scene_index + 1) % generated_scenes::VECTOR_SCENES.len();
                    let scene = &generated_scenes::VECTOR_SCENES[scene_index];
                    canvas
                        .set_logical_size(scene.width, scene.height)
                        .expect("failed to set logical size");
                    draw_scene(&mut canvas, scene_index).expect("failed to draw scene");
                }
                Event::KeyDown {
                    keycode: Some(Keycode::Left),
                    ..
                } => {
                    scene_index = if scene_index == 0 {
                        generated_scenes::VECTOR_SCENES.len() - 1
                    } else {
                        scene_index - 1
                    };
                    let scene = &generated_scenes::VECTOR_SCENES[scene_index];
                    canvas
                        .set_logical_size(scene.width, scene.height)
                        .expect("failed to set logical size");
                    draw_scene(&mut canvas, scene_index).expect("failed to draw scene");
                }
                Event::KeyDown {
                    keycode: Some(Keycode::D),
                    ..
                } => {
                    let scene = &generated_scenes::VECTOR_SCENES[scene_index];
                    fs::create_dir_all(DEFAULT_DUMP_DIR)
                        .expect("failed to create default dump directory");
                    let path = scene_default_dump_path(scene.name);
                    if let Err(err) = dump_scene(scene_index, &path) {
                        eprintln!("dump failed: {err}");
                    }
                }
                Event::KeyDown {
                    keycode: Some(Keycode::R),
                    ..
                } => {
                    draw_scene(&mut canvas, scene_index).expect("failed to draw scene");
                }
                _ => {}
            }
        }

        std::thread::sleep(Duration::from_millis(16));
    }
}
