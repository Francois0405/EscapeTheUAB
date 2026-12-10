#!/usr/bin/env python3
"""Reproducible desktop lighting benchmark (Hybrid Lighting V2, phase 1).

Runs EntornVGI.exe once per (pose, feature mask, phase) through the existing ENTORNVGI_RETRO_CAPTURE harness
(vsync off, 120 warm-up frames, 300 measured frames, PNG + metricas.csv with GPU timer queries) and writes one
summary CSV. Every run is a fresh process, so results do not leak between configurations.

  python tools/lighting_bench.py --bin build/windows-release/bin --out build/perf/lighting --label after
  python tools/lighting_bench.py --bin <frozen baseline bin> --out build/perf/lighting --label before

Feature masks (ENTORNVGI_LIGHT_MASK, see src/rendering/LightingFeatureMask.h): 0 = original shader work.
Results are for the GPU printed in the `renderer` column only; they say nothing about integrated GPUs or Quest.
"""
import argparse, csv, os, statistics, subprocess, sys, shutil
from pathlib import Path

# name -> "eye x,y,z,look dx,dy,dz" (world metres, Z up; eye height of the spawn is -2.15).
POSES = {
    "spawn": None,                                  # scene playerSpawn
    "lab_center_east": "-2,0,-2.15,1,0,0",
    "lab_center_south": "-2,0,-2.15,0,-1,0",
    "lab_west_east": "-8.5,0,-2.15,1,0,0",
    # Extra poses for leak hunting (rooms, doors, wall boundaries).
    "door_main": "5,0,-2.15,1,0,0",
    "door_main_back": "9,0,-2.15,-1,0,0",
    "botany_door": "-5,-3.9,-2.15,-1,0,0",
    "storage_door": "-5,3.9,-2.15,-1,0,0",
    "south_hall": "-2,-9,-2.15,0,1,0",
    "south_wall": "-2,-6,-2.15,0,-1,0",
    "north_room": "-2,8,-2.15,0,-1,0",
    "east_room": "10,-10,-2.15,0,1,0",
    "puzzle_room": "5.3,-1,-2.15,0,-1,0",
}
DEFAULT_POSES = ["spawn", "lab_center_east", "lab_center_south", "lab_west_east"]
MASKS = {
    "full": 0,
    "no_baked_grid": 256,
    "no_scene_lamps": 1,
    "no_bounce_probe": 2,
    "no_direct_occluders": 4,
    "single_area_sample": 8,
    "no_normal_map": 32,
    "no_specular": 64,
    "no_portal_occluders": 128,
}

def run_one(exe, out_dir, phase, pose, mask, timeout):
    env = dict(os.environ)
    env["ENTORNVGI_RETRO_CAPTURE"] = str(out_dir)
    env["ENTORNVGI_RETRO_CAPTURE_PHASE"] = phase
    env["ENTORNVGI_RETRO_DUST"] = "0"
    env["ENTORNVGI_RETRO_BLOOM"] = "0"
    env["ENTORNVGI_LIGHT_MASK"] = str(mask)
    if pose: env["ENTORNVGI_BENCH_POSE"] = pose
    else: env.pop("ENTORNVGI_BENCH_POSE", None)
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "metricas.csv").unlink(missing_ok=True)   # never accept a CSV left by an earlier run
    result = subprocess.run([str(exe)], cwd=exe.parent, env=env, timeout=timeout,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if result.returncode != 0 or not (out_dir / "metricas.csv").exists():
        sys.exit(f"run failed (exit {result.returncode}, pose={pose}, mask={mask}): no fresh metricas.csv in {out_dir}")
    with open(out_dir / "metricas.csv", newline="", encoding="utf-8") as f:
        row = next(csv.DictReader(f))
    if int(row["gpu_escena_muestras"]) == 0 or float(row["gpu_escena_mediana_ms"]) <= 0.0:
        sys.exit(f"no GPU timer samples in {out_dir}; refusing to report a zero")
    return row

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", required=True, help="directory holding EntornVGI.exe (a COPY: the game rewrites retro_settings.ini)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--label", required=True)
    ap.add_argument("--phase", default="original", help="original = 1280x720 native, no PSX post; official = PSX Classic")
    ap.add_argument("--poses", default=",".join(DEFAULT_POSES))
    ap.add_argument("--masks", default="full")
    ap.add_argument("--repeats", type=int, default=3)
    ap.add_argument("--timeout", type=int, default=180)
    a = ap.parse_args()
    exe = Path(a.bin).resolve() / "EntornVGI.exe"
    out = Path(a.out).resolve() / a.label
    rows = []
    for pose in a.poses.split(","):
        for mask_name in a.masks.split(","):
            mask = MASKS[mask_name] if mask_name in MASKS else int(mask_name, 0)
            reps = []
            for r in range(a.repeats):
                d = out / f"{a.phase}_{pose}_{mask_name}_r{r}"
                reps.append(run_one(exe, d, a.phase, POSES[pose], mask, a.timeout))
            f = lambda k: [float(x[k]) for x in reps]
            row = {"label": a.label, "phase": a.phase, "pose": pose, "mask": mask_name,
                   "gpu_scene_p50_ms": statistics.median(f("gpu_escena_mediana_ms")),
                   "gpu_scene_p95_ms": statistics.median(f("gpu_escena_p95_ms")),
                   "cpu_p50_ms": statistics.median(f("cpu_mediana_ms")),
                   "cpu_p95_ms": statistics.median(f("cpu_p95_ms")),
                   "draw_calls": statistics.median(f("draw_calls_mediana")),
                   "gl_error": max(int(x["gl_error"]) for x in reps),
                   "internal": f'{reps[0]["ancho_interno"]}x{reps[0]["alto_interno"]}',
                   "renderer": reps[0]["renderer"], "repeats": a.repeats,
                   "gpu_p50_spread_ms": max(f("gpu_escena_mediana_ms")) - min(f("gpu_escena_mediana_ms"))}
            rows.append(row)
            print(f'{pose:18s} {mask_name:20s} gpu p50 {row["gpu_scene_p50_ms"]:.3f} p95 {row["gpu_scene_p95_ms"]:.3f} '
                  f'cpu p50 {row["cpu_p50_ms"]:.3f} draws {row["draw_calls"]:.0f} glerr {row["gl_error"]} (spread {row["gpu_p50_spread_ms"]:.3f})', flush=True)
    summary = out / "summary.csv"
    with open(summary, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    print("summary:", summary)

if __name__ == "__main__":
    sys.exit(main())
