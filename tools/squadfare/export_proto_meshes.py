"""Bakes Squadfare source scenes made of Godot meshes and CSG into OBJ models for the port.

    python tools/squadfare/export_proto_meshes.py [--godot <Godot console exe>] [--source <reference copy>]

The mob archetypes name these scenes as their AgentVisualConfig.proto_mesh_scene:
    zombie_scout -> proto_ghost.tscn  -> assets/models/mobs/ghost/ghost.obj
    zombie_brute -> Brute_tester.tscn -> assets/models/mobs/brute/brute.obj
and the props the maps place (assets/data/props.csv):
    tower        -> building_prefabs/tower.tscn -> assets/models/props/tower/tower.obj (Flatland)
Godot bakes them (CSG included: the brute's shoulders are prisms subtracted from its body) in a
scratch project holding copies of the scenes, so the read-only reference copy is never touched.
The Godot executable: --godot, else the GODOT environment variable.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PROTO = "gameplay/agents/subsystems/visual/proto_meshs"
SCENES = [  # (the source scene, the folder under assets/models, the model's name)
    (f"{PROTO}/proto_ghost.tscn", "mobs", "ghost"),
    (f"{PROTO}/Brute_tester.tscn", "mobs", "brute"),
    ("Gameplay/building_prefabs/tower.tscn", "props", "tower"),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--godot", default=os.environ.get("GODOT", ""))
    ap.add_argument("--source", default=r"C:\softdev\reference\squadfare")
    ap.add_argument("--out", default=str(REPO / "game/squadfare/assets/models"))
    a = ap.parse_args()
    if not a.godot or not Path(a.godot).exists():
        sys.exit("no Godot executable: pass --godot or set GODOT")
    out = Path(a.out)
    with tempfile.TemporaryDirectory(prefix="proto_meshes_") as tmp:
        project = Path(tmp)
        (project / "project.godot").write_text('config_version=5\n\n[application]\nconfig/name="proto_meshes"\n', encoding="utf-8")
        shutil.copy(HERE / "proto_meshes" / "export_proto_meshes.gd", project / "export_proto_meshes.gd")
        args = []
        for scene, folder, name in SCENES:
            src = Path(a.source) / scene
            if not src.exists():
                sys.exit(f"missing {src}")
            shutil.copy(src, project / src.name)
            dest = out / folder / name
            dest.mkdir(parents=True, exist_ok=True)
            args += [f"res://{src.name}", str((dest / f"{name}.obj").resolve())]
        cmd = [a.godot, "--headless", "--path", str(project), "--script", "res://export_proto_meshes.gd", "--", *args]
        r = subprocess.run(cmd, capture_output=True, text=True)
        print(r.stdout.strip())
        if r.returncode != 0:
            print(r.stderr.strip(), file=sys.stderr)
            sys.exit(r.returncode)


if __name__ == "__main__":
    main()
