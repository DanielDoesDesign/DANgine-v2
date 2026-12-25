"""Headless DANgine level export (docs/design/BLENDER.md, "Commands").

    blender -b <level>.blend --python-exit-code 1 --python tools/Blender/export_level.py -- [--out <glb>] [--check-only]

--out defaults to game/sandbox/assets/levels/<blend name>.glb for a .blend in assets_src/levels (else next
to the .blend); the .export.json report goes next to the .glb. --check-only validates and writes nothing.
Exit code 1 on any QC error. Uses the extension's modules straight from tools/Blender (no install needed)."""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bpy  # noqa: E402

from dangine_blender import export, naming  # noqa: E402


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(prog="export_level.py")
    parser.add_argument("--out", help="output .glb path")
    parser.add_argument("--check-only", action="store_true", help="validate only; write nothing")
    args = parser.parse_args(argv)

    out = args.out or naming.default_export_path(bpy.data.filepath)
    if not out and not args.check_only:
        print("export_level: no --out given and the scene is not a saved .blend")
        sys.exit(2)
    result = export.export_level(bpy.context.scene, out, check_only=args.check_only)
    print(f"Level: {bpy.data.filepath or '(unsaved scene)'}")
    print(result.qc.report_text())
    if result.written:
        print(f"Wrote {result.glb_path}")
        print(f"Wrote {result.report_path}")
    if not result.ok:
        print("QC FAILED: export blocked" if not args.check_only else "QC FAILED")
        sys.exit(1)
    print("QC OK")


main()
