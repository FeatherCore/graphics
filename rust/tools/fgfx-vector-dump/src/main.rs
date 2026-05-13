//! FGFX source note / FGFX 源码说明:
//! Host-side Rust tooling/build glue; generated OUT_DIR files are not hand-edited.
//! 主机侧 Rust 工具/构建胶水；OUT_DIR 生成文件不手工编辑。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use std::env;
use std::fs::{self, File};
use std::io::Write;
use std::path::{Path, PathBuf};

use fgfx_core::{BarrierPlan, Format, Surface, SurfaceState};

mod generated_scenes {
    use fgfx_backends::*;
    use fgfx_core::*;

    include!(concat!(env!("OUT_DIR"), "/fgfx_vector_scenes.rs"));
}

fn usage(program: &str) {
    eprintln!(
        "Usage: {program} [--list] [--scene NAME] [--dump FILE] [--dump-dir DIR] [--raw-rgba FILE] [--diag-json FILE] [--diag-dir DIR]\n\
         \n\
         Options:\n\
           --list          List generated vector scenes and exit.\n\
           --scene NAME    Select a scene by name.\n\
           --dump FILE     Render selected scene to a PPM/P6 file.\n\
           --dump-dir DIR  Render all scenes to PPM/P6 files in DIR.\n\
           --raw-rgba FILE Render selected scene to raw RGBA8888 bytes.\n\
           --diag-json FILE Write selected scene diagnostics JSON.\n\
           --diag-dir DIR  Write all scene diagnostics JSON files in DIR."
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

struct DumpArgs {
    list: bool,
    scene: Option<String>,
    dump: Option<PathBuf>,
    dump_dir: Option<PathBuf>,
    raw_rgba: Option<PathBuf>,
    diag_json: Option<PathBuf>,
    diag_dir: Option<PathBuf>,
}

fn parse_args() -> Result<DumpArgs, i32> {
    let mut args = env::args();
    let program = args
        .next()
        .unwrap_or_else(|| "fgfx-vector-dump".to_string());
    let mut list = false;
    let mut scene = None;
    let mut dump = None;
    let mut dump_dir = None;
    let mut raw_rgba = None;
    let mut diag_json = None;
    let mut diag_dir = None;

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
            "--raw-rgba" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                raw_rgba = Some(PathBuf::from(value));
            }
            "--diag-json" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                diag_json = Some(PathBuf::from(value));
            }
            "--diag-dir" => {
                let Some(value) = args.next() else {
                    usage(&program);
                    return Err(1);
                };
                diag_dir = Some(PathBuf::from(value));
            }
            _ => {
                usage(&program);
                return Err(1);
            }
        }
    }

    Ok(DumpArgs {
        list,
        scene,
        dump,
        dump_dir,
        raw_rgba,
        diag_json,
        diag_dir,
    })
}

fn scene_dump_name(scene_name: &str) -> PathBuf {
    let name: String = format!("{scene_name}.ppm")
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

fn scene_diag_name(scene_name: &str) -> PathBuf {
    let name: String = format!("{scene_name}.diag.json")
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

fn ensure_parent(path: &Path) -> Result<(), String> {
    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(|err| err.to_string())?;
        }
    }

    Ok(())
}

fn write_ppm(path: &Path, surface: &Surface) -> Result<(), String> {
    if surface.format != Format::Rgba8888 {
        return Err("PPM dump currently expects RGBA8888 scenes".to_string());
    }

    ensure_parent(path)?;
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

fn write_raw_rgba(path: &Path, surface: &Surface) -> Result<(), String> {
    if surface.format != Format::Rgba8888 {
        return Err("raw RGBA dump currently expects RGBA8888 scenes".to_string());
    }

    ensure_parent(path)?;
    fs::write(path, &surface.pixels).map_err(|err| err.to_string())
}

fn dump_scene(
    index: usize,
    ppm_path: Option<&Path>,
    raw_path: Option<&Path>,
) -> Result<(), String> {
    let mut surface = (generated_scenes::VECTOR_SCENES[index].render)();
    let mut barrier_plan = BarrierPlan::new(4);
    surface.prepare(SurfaceState::CPU_READ, &mut barrier_plan);

    if let Some(path) = ppm_path {
        write_ppm(path, &surface)?;
        println!("Wrote {}", path.display());
    }

    if let Some(path) = raw_path {
        write_raw_rgba(path, &surface)?;
        println!("Wrote {}", path.display());
    }

    Ok(())
}

fn dump_all_scenes(dir: &Path) -> Result<(), String> {
    fs::create_dir_all(dir).map_err(|err| err.to_string())?;
    for (index, scene) in generated_scenes::VECTOR_SCENES.iter().enumerate() {
        dump_scene(index, Some(&dir.join(scene_dump_name(scene.name))), None)?;
    }
    Ok(())
}

fn write_diag_scene(index: usize, path: &Path) -> Result<(), String> {
    let json = (generated_scenes::VECTOR_SCENES[index].diagnostics)("rust")?;
    ensure_parent(path)?;
    fs::write(path, json).map_err(|err| err.to_string())?;
    println!("Wrote {}", path.display());
    Ok(())
}

fn dump_all_diagnostics(dir: &Path) -> Result<(), String> {
    fs::create_dir_all(dir).map_err(|err| err.to_string())?;
    for (index, scene) in generated_scenes::VECTOR_SCENES.iter().enumerate() {
        write_diag_scene(index, &dir.join(scene_diag_name(scene.name)))?;
    }
    Ok(())
}

fn main() {
    let args = match parse_args() {
        Ok(args) => args,
        Err(code) => std::process::exit(code),
    };

    if args.list {
        list_scenes();
        return;
    }

    let scene_index = if let Some(name) = args.scene {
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

    if let Some(dir) = args.dump_dir {
        if args.dump.is_some()
            || args.raw_rgba.is_some()
            || args.diag_json.is_some()
            || args.diag_dir.is_some()
        {
            eprintln!("--dump-dir cannot be combined with selected-scene dumps or --diag-dir");
            std::process::exit(1);
        }

        if let Err(err) = dump_all_scenes(&dir) {
            eprintln!("dump failed: {err}");
            std::process::exit(1);
        }
        return;
    }

    if let Some(dir) = args.diag_dir {
        if args.dump.is_some() || args.raw_rgba.is_some() || args.diag_json.is_some() {
            eprintln!("--diag-dir cannot be combined with selected-scene dumps");
            std::process::exit(1);
        }

        if let Err(err) = dump_all_diagnostics(&dir) {
            eprintln!("diagnostics dump failed: {err}");
            std::process::exit(1);
        }
        return;
    }

    if args.dump.is_none() && args.raw_rgba.is_none() && args.diag_json.is_none() {
        usage("fgfx-vector-dump");
        std::process::exit(1);
    }

    if args.dump.is_some() || args.raw_rgba.is_some() {
        if let Err(err) = dump_scene(scene_index, args.dump.as_deref(), args.raw_rgba.as_deref()) {
            eprintln!("dump failed: {err}");
            std::process::exit(1);
        }
    }

    if let Some(path) = args.diag_json.as_deref() {
        if let Err(err) = write_diag_scene(scene_index, path) {
            eprintln!("diagnostics dump failed: {err}");
            std::process::exit(1);
        }
    }
}
