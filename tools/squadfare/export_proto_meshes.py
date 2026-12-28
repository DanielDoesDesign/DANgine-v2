"""Bakes the Squadfare source's placeholder mob meshes (proto_meshs) into OBJ models for the port.

    python tools/squadfare/export_proto_meshes.py [--godot <Godot console exe>] [--source <reference copy>]

The mob archetypes name these scenes as their AgentVisualConfig.proto_mesh_scene:
    zombie_scout -> proto_ghost.tscn  -> assets/models/mobs/ghost/ghost.obj
    zombie_brute -> Brute_tester.tscn -> assets/models/mobs/brute/brute.obj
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
SCENES = [  # (the source scene, the model's name)
    ("proto_ghost.tscn", "ghost"),
    ("Brute_tester.tscn", "brute"),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--godot", default=os.environ.get("GODOT", ""))
    ap.add_argument("--source", default=r"C:\softdev\reference\squadfare")
    ap.add_argument("--out", default=str(REPO / "game/squadfare/assets/models/mobs"))
    a = ap.parse_args()
    if not a.godot or not Path(a.godot).exists():
        sys.exit("no Godot executable: pass --godot or set GODOT")
    out = Path(a.out)
    with tempfile.TemporaryDirectory(prefix="proto_meshes_") as tmp:
        project = Path(tmp)
        (project / "project.godot").write_text('config_version=5\n\n[application]\nconfig/name="proto_meshes"\n', encoding="utf-8")
        shutil.copy(HERE / "proto_meshes" / "export_proto_meshes.gd", project / "export_proto_meshes.gd")
        args = []
        for scene, name in SCENES:
            src = Path(a.source) / PROTO / scene
            if not src.exists():
                sys.exit(f"missing {src}")
            shutil.copy(src, project / scene)
            (out / name).mkdir(parents=True, exist_ok=True)
            args += [f"res://{scene}", str((out / name / f"{name}.obj").resolve())]
        cmd = [a.godot, "--headless", "--path", str(project), "--script", "res://export_proto_meshes.gd", "--", *args]
        r = subprocess.run(cmd, capture_output=True, text=True)
        print(r.stdout.strip())
        if r.returncode != 0:
            print(r.stderr.strip(), file=sys.stderr)
            sys.exit(r.returncode)


if __name__ == "__main__":
    main()
