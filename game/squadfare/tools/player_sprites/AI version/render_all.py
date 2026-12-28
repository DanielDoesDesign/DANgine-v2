"""Renders every action of a rig with render_actions.py, one Blender session per action, and starts a
session again (with --resume) when Blender crashes. On this machine one session falls over after a few
hundred renders, inside OpenGLOn12.dll (the GL on D3D12 layer), never at the same frame.

    python render_all.py <file.blend> <out dir> [--frames all|trial] [--actions A,B] [--pad N]
                         [--blender <blender.exe>]

Then: check_frames.py <out dir>, trim_sequences.py, pack_sheet.py.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BLENDER = r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
TRIES = 5

LIST_ACTIONS = """
import bpy
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
names = [a.name for a in bpy.data.actions]
print("ACTIONS=" + ",".join(names))
"""


def blender(args, exe):
    return subprocess.run([exe, "--background", *args], capture_output=True, text=True, errors="replace")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("blend")
    ap.add_argument("out")
    ap.add_argument("--frames", default="all")
    ap.add_argument("--actions")
    ap.add_argument("--pad", default="0")
    ap.add_argument("--blender", default=BLENDER)
    args = ap.parse_args()

    actions = args.actions.split(",") if args.actions else None
    if actions is None:  # every action in the file; render_actions.py skips those that move nothing
        run = blender([args.blend, "--python-expr", LIST_ACTIONS], args.blender)
        line = next((l for l in run.stdout.splitlines() if l.startswith("ACTIONS=")), None)
        if line is None:
            sys.exit(f"could not list the actions:\n{run.stdout[-2000:]}")
        actions = [a for a in line[len("ACTIONS="):].split(",") if a]
    print(f"{os.path.basename(args.blend)}: {actions}")

    failed = []
    for action in actions:
        for attempt in range(1, TRIES + 1):
            run = blender([args.blend, "--python", os.path.join(HERE, "render_actions.py"), "--", args.out,
                           "--actions", action, "--frames", args.frames, "--pad", args.pad, "--resume"],
                          args.blender)
            done = [l for l in run.stdout.splitlines() if l.startswith(("RENDERED", "RENDER_BAD", "RETRY"))]
            for l in done:
                print("  " + l)
            if run.returncode == 0 and any(l.startswith("RENDERED") for l in done):
                break
            print(f"  {action}: Blender stopped (exit {run.returncode}), try {attempt} of {TRIES}, resuming")
        else:
            failed.append(action)
    print(f"RENDER_ALL {'FAILED ' + ','.join(failed) if failed else 'OK'}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
