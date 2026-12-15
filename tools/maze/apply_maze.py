#!/usr/bin/env python3
"""Apply a generated maze layout (generate_maze.py) to the scene JSON, reusing the existing maze wall objects.

usage: apply_maze.py <seed> [scene.json]   (rewrites the scene in place, CRLF, same key order/indent as the editor)
"""
import json, sys
sys.path.insert(0, "tools/maze")
import generate_maze as G

seed = int(sys.argv[1])
path = sys.argv[2] if len(sys.argv) > 2 else "assets/scenes/aula_informatica_calibrada.json"
raw = open(path, encoding="utf-8", newline="").read()
scene = json.loads(raw)
layout = G.build_layout(seed)
segs = G.wall_segments(layout)

walls = []   # (list, index, obj)
for lst in ("architecture", "objects"):
    for i, o in enumerate(scene[lst]):
        if "laberinto_sala3_pared" in o["id"] and (lst == "architecture" or "pared.obj" in o.get("model", "")):
            walls.append((lst, i, o))
walls.sort(key=lambda w: (w[2]["id"] != "laberinto_sala3_pared_03", w[0] != "architecture", w[2]["id"]))
assert len(segs) <= len(walls), (len(segs), len(walls))
for (lst, i, o), s in zip(walls, segs):
    o["position"][0] = round(s["c"][0], 4)
    o["position"][1] = round(s["c"][1], 4)
    o["rotation"] = [0.0, 0.0, 90.0 if s["ax"] == "y" else 0.0]
    o["scale"] = [round(s["h"], 4), 0.15000000596046448, o["scale"][2]]
drop = {id(o) for (_, _, o) in walls[len(segs):]}
for lst in ("architecture", "objects"):
    scene[lst] = [o for o in scene[lst] if id(o) not in drop]
out = json.dumps(scene, indent=2, sort_keys=True).replace("\n", "\r\n")
if raw.endswith("\r\n"):
    out += "\r\n"
open(path, "w", encoding="utf-8", newline="").write(out)
print(f"seed {seed}: {len(segs)} walls placed, {len(drop)} unused wall objects removed")
