#!/usr/bin/env python3
"""Update and verify FGFX committed golden images."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
VECTOR_DIR = ROOT / "tests" / "vectors"
GOLDEN_DIR = ROOT / "tests" / "golden"
MANIFEST = GOLDEN_DIR / "manifest.json"
DEFAULT_CHECK_DIR = ROOT / "build" / "golden-check"


def scene_file_name(name: str) -> str:
    keep = []
    for ch in f"{name}.ppm":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def scene_diag_name(name: str) -> str:
    keep = []
    for ch in f"{name}.diag.json":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_scenes() -> list[dict]:
    scenes: list[dict] = []
    for path in sorted(VECTOR_DIR.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            vector = json.load(f)
        target = vector["target"]
        scenes.append(
            {
                "name": vector.get("name", path.stem),
                "profile": vector.get("profile", "unknown"),
                "width": int(target["width"]),
                "height": int(target["height"]),
                "ppm": scene_file_name(vector.get("name", path.stem)),
            }
        )
    return scenes


def load_manifest() -> dict:
    if not MANIFEST.exists():
        raise SystemExit(f"missing golden manifest: {MANIFEST}")
    with MANIFEST.open("r", encoding="utf-8") as f:
        return json.load(f)


def run_dump(dump_tool: Path, scene: str, ppm_path: Path, raw_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--dump",
        str(ppm_path),
        "--raw-rgba",
        str(raw_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def run_diag(dump_tool: Path, scene: str, diag_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--diag-json",
        str(diag_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def compare_bytes(label: str, a: Path, b: Path) -> None:
    if a.read_bytes() != b.read_bytes():
        raise SystemExit(f"{label} mismatch: {a} != {b}")


def update_golden(c_dump: Path, rust_dump: Path) -> None:
    scenes = load_scenes()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    manifest_scenes = []

    with tempfile.TemporaryDirectory(prefix="fgfx-golden-") as temp:
        tempdir = Path(temp)
        for scene in scenes:
            name = scene["name"]
            c_ppm = tempdir / "clang" / scene["ppm"]
            c_raw = tempdir / "clang" / f"{name}.rgba"
            r_ppm = tempdir / "rust" / scene["ppm"]
            r_raw = tempdir / "rust" / f"{name}.rgba"

            run_dump(c_dump, name, c_ppm, c_raw)
            run_dump(rust_dump, name, r_ppm, r_raw)
            compare_bytes(f"{name} PPM", c_ppm, r_ppm)
            compare_bytes(f"{name} RGBA8888", c_raw, r_raw)

            golden_ppm = GOLDEN_DIR / scene["ppm"]
            shutil.copyfile(c_ppm, golden_ppm)
            manifest_scenes.append(
                {
                    "name": name,
                    "profile": scene["profile"],
                    "width": scene["width"],
                    "height": scene["height"],
                    "ppm": scene["ppm"],
                    "ppm_sha256": sha256_file(golden_ppm),
                    "rgba8888_sha256": sha256_file(c_raw),
                }
            )

    manifest = {
        "version": 1,
        "format": "FGFX golden PPM/P6 plus raw RGBA8888 SHA256",
        "strict": True,
        "scenes": manifest_scenes,
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Updated {MANIFEST}")


def check_golden(dump_tool: Path, out_dir: Path) -> dict:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    vector_names = [scene["name"] for scene in load_scenes()]
    manifest_names = [scene["name"] for scene in scenes]

    if vector_names != manifest_names:
        raise SystemExit(
            "golden manifest scene list does not match tests/vectors; "
            "run tools/fgfx_golden.py update after intentional vector changes"
        )

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    actual_scenes = []
    for scene in scenes:
        name = scene["name"]
        ppm = out_dir / scene["ppm"]
        raw = out_dir / f"{name}.rgba"
        golden_ppm = GOLDEN_DIR / scene["ppm"]

        if not golden_ppm.exists():
            raise SystemExit(f"missing golden PPM: {golden_ppm}")

        run_dump(dump_tool, name, ppm, raw)
        if sha256_file(golden_ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"committed golden PPM hash mismatch: {golden_ppm}")
        if sha256_file(ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"{name} PPM does not match committed golden")
        if sha256_file(raw) != scene["rgba8888_sha256"]:
            raise SystemExit(f"{name} RGBA8888 does not match committed golden")

        actual_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "width": scene["width"],
                "height": scene["height"],
                "ppm": scene["ppm"],
                "ppm_sha256": sha256_file(ppm),
                "rgba8888_sha256": sha256_file(raw),
            }
        )

    actual_manifest = {
        "version": manifest.get("version", 1),
        "format": manifest.get("format"),
        "strict": True,
        "scenes": actual_scenes,
    }
    (out_dir / "manifest.actual.json").write_text(
        json.dumps(actual_manifest, indent=2) + "\n", encoding="utf-8"
    )

    if actual_manifest.get("scenes") != scenes:
        raise SystemExit("actual generated manifest does not match committed golden manifest")

    print(f"Golden check passed for {len(scenes)} scenes")
    print(f"Rendered check artifacts: {out_dir}")
    print(f"Actual manifest: {out_dir / 'manifest.actual.json'}")
    return actual_manifest


def write_compare_manifest(out_dir: Path, clang_actual: dict,
                           rust_actual: dict) -> None:
    manifest = load_manifest()
    committed_scenes = manifest.get("scenes", [])
    clang_scenes = clang_actual.get("scenes", [])
    rust_scenes = rust_actual.get("scenes", [])

    if clang_scenes != rust_scenes:
        raise SystemExit("Clang/C and Rust actual manifests do not match")

    if clang_scenes != committed_scenes:
        raise SystemExit("actual manifests do not match committed golden manifest")

    compare_scenes = []
    for committed, clang_scene, rust_scene in zip(
            committed_scenes, clang_scenes, rust_scenes):
        ppm_match = (
            committed["ppm_sha256"] ==
            clang_scene["ppm_sha256"] ==
            rust_scene["ppm_sha256"]
        )
        rgba_match = (
            committed["rgba8888_sha256"] ==
            clang_scene["rgba8888_sha256"] ==
            rust_scene["rgba8888_sha256"]
        )
        compare_scenes.append(
            {
                "name": committed["name"],
                "profile": committed["profile"],
                "width": committed["width"],
                "height": committed["height"],
                "ppm": committed["ppm"],
                "committed_ppm_sha256": committed["ppm_sha256"],
                "clang_ppm_sha256": clang_scene["ppm_sha256"],
                "rust_ppm_sha256": rust_scene["ppm_sha256"],
                "committed_rgba8888_sha256": committed["rgba8888_sha256"],
                "clang_rgba8888_sha256": clang_scene["rgba8888_sha256"],
                "rust_rgba8888_sha256": rust_scene["rgba8888_sha256"],
                "ppm_match": ppm_match,
                "rgba8888_match": rgba_match,
            }
        )

    compare = {
        "version": manifest.get("version", 1),
        "format": "FGFX golden C/Rust artifact comparison",
        "strict": True,
        "committed_manifest_sha256": sha256_file(MANIFEST),
        "scene_count": len(compare_scenes),
        "clang_matches_rust": clang_scenes == rust_scenes,
        "actual_matches_committed": clang_scenes == committed_scenes,
        "scenes": compare_scenes,
    }

    out_dir.mkdir(parents=True, exist_ok=True)
    compare_path = out_dir / "manifest.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Golden check-all passed for {len(compare_scenes)} scenes")
    print(f"Compare manifest: {compare_path}")


def normalize_diagnostics(diag: dict) -> dict:
    normalized = json.loads(json.dumps(diag, sort_keys=True))
    normalized.pop("implementation", None)
    return normalized


def check_diagnostics(c_dump: Path, rust_dump: Path, out_dir: Path) -> None:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    clang_dir = out_dir / "clang"
    rust_dir = out_dir / "rust"
    compare_scenes = []

    clang_dir.mkdir(parents=True, exist_ok=True)
    rust_dir.mkdir(parents=True, exist_ok=True)

    for scene in scenes:
        name = scene["name"]
        diag_name = scene_diag_name(name)
        c_diag = clang_dir / diag_name
        r_diag = rust_dir / diag_name

        run_diag(c_dump, name, c_diag)
        run_diag(rust_dump, name, r_diag)

        with c_diag.open("r", encoding="utf-8") as f:
            clang_json = json.load(f)
        with r_diag.open("r", encoding="utf-8") as f:
            rust_json = json.load(f)

        clang_normalized = normalize_diagnostics(clang_json)
        rust_normalized = normalize_diagnostics(rust_json)
        diagnostics_match = clang_normalized == rust_normalized
        if not diagnostics_match:
            raise SystemExit(f"{name} diagnostics do not match")

        compare_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "diag_json": diag_name,
                "clang_diag_sha256": sha256_file(c_diag),
                "rust_diag_sha256": sha256_file(r_diag),
                "normalized_sha256": hashlib.sha256(
                    json.dumps(clang_normalized, sort_keys=True).encode("utf-8")
                ).hexdigest(),
                "diagnostics_match": diagnostics_match,
            }
        )

    compare = {
        "version": 1,
        "format": "FGFX generated diagnostics C/Rust normalized comparison",
        "strict": True,
        "scene_count": len(compare_scenes),
        "diagnostics_match": all(
            scene["diagnostics_match"] for scene in compare_scenes
        ),
        "scenes": compare_scenes,
    }
    compare_path = out_dir / "diagnostics.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Diagnostics check passed for {len(compare_scenes)} scenes")
    print(f"Diagnostics compare manifest: {compare_path}")


def check_all(c_dump: Path, rust_dump: Path, out_dir: Path,
              diag: bool = False) -> None:
    if out_dir.exists():
        compare_path = out_dir / "manifest.compare.json"
        if compare_path.exists():
            compare_path.unlink()

    clang_actual = check_golden(c_dump, out_dir / "clang")
    rust_actual = check_golden(rust_dump, out_dir / "rust")
    write_compare_manifest(out_dir, clang_actual, rust_actual)
    if diag:
        check_diagnostics(c_dump, rust_dump, out_dir)


def existing_tool(path: str) -> Path:
    tool = (ROOT / path).resolve() if not Path(path).is_absolute() else Path(path)
    if not tool.exists():
        raise argparse.ArgumentTypeError(f"tool does not exist: {tool}")
    return tool


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)

    update = sub.add_parser("update")
    update.add_argument("--c-dump", type=existing_tool, required=True)
    update.add_argument("--rust-dump", type=existing_tool, required=True)

    check_c = sub.add_parser("check-c")
    check_c.add_argument("--dump", type=existing_tool, required=True)
    check_c.add_argument("--out-dir", type=Path,
                         default=DEFAULT_CHECK_DIR / "clang")

    check_rust = sub.add_parser("check-rust")
    check_rust.add_argument("--dump", type=existing_tool, required=True)
    check_rust.add_argument("--out-dir", type=Path,
                            default=DEFAULT_CHECK_DIR / "rust")

    check_all_cmd = sub.add_parser("check-all")
    check_all_cmd.add_argument("--c-dump", type=existing_tool, required=True)
    check_all_cmd.add_argument("--rust-dump", type=existing_tool,
                               required=True)
    check_all_cmd.add_argument("--out-dir", type=Path,
                               default=DEFAULT_CHECK_DIR)
    check_all_cmd.add_argument("--diag", action="store_true")

    args = parser.parse_args()
    if args.cmd == "update":
        update_golden(args.c_dump, args.rust_dump)
    elif args.cmd in {"check-c", "check-rust"}:
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_golden(args.dump, out_dir)
    elif args.cmd == "check-all":
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_all(args.c_dump, args.rust_dump, out_dir, args.diag)


if __name__ == "__main__":
    main()
