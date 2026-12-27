"""
gen.py — CLI entry point for the building generator.

Usage:
    py gen.py specs/barracks.toml              # writes specs/barracks.vox
    py gen.py specs/barracks.toml -o out.vox   # custom output path
    py gen.py --batch specs/                   # generate all .toml in a folder
"""

import argparse
import sys
from pathlib import Path

# Allow running as a script from any directory
sys.path.insert(0, str(Path(__file__).parent))

from vox_builder import build_from_spec


def generate_one(spec_path: Path, out_path: Path | None = None) -> Path:
    out = out_path or spec_path.with_suffix(".vox")
    data = build_from_spec(spec_path)
    out.write_bytes(data)
    print(f"  {spec_path.name} -> {out}  ({len(data):,} bytes)")
    return out


def main():
    parser = argparse.ArgumentParser(
        description="Generate MagicaVoxel .vox buildings from TOML specs."
    )
    parser.add_argument(
        "spec",
        nargs="?",
        help="Path to a .toml spec file (or a folder when --batch is set)"
    )
    parser.add_argument(
        "-o", "--output",
        help="Output .vox path (single-file mode only)"
    )
    parser.add_argument(
        "--batch",
        action="store_true",
        help="Generate all .toml files in the given folder"
    )
    args = parser.parse_args()

    if not args.spec:
        parser.print_help()
        sys.exit(1)

    target = Path(args.spec)

    if args.batch:
        if not target.is_dir():
            print(f"Error: {target} is not a directory", file=sys.stderr)
            sys.exit(1)
        specs = sorted(target.glob("*.toml"))
        if not specs:
            print(f"No .toml files found in {target}")
            sys.exit(0)
        print(f"Batch generating {len(specs)} spec(s) in {target}/")
        for sp in specs:
            try:
                generate_one(sp)
            except Exception as e:
                print(f"  ERROR {sp.name}: {e}", file=sys.stderr)
    else:
        if not target.exists():
            print(f"Error: {target} not found", file=sys.stderr)
            sys.exit(1)
        out = Path(args.output) if args.output else None
        generate_one(target, out)


if __name__ == "__main__":
    main()
