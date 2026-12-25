"""DANgine level naming rules (docs/design/BLENDER.md). Plain Python, no bpy."""

import os
import re

AREA_PREFIX = "AREA_"
PORTAL_PREFIX = "PORTAL_"
COL_SUFFIX = "_col"

_DUP_SUFFIX = re.compile(r"\.\d{3,}$")
_ID = re.compile(r"^[a-z0-9_]+$")


def strip_dup(name):
    """'rock.001' -> 'rock'. Names without a Blender duplicate suffix are returned unchanged."""
    return _DUP_SUFFIX.sub("", name)


def has_dup_suffix(name):
    return _DUP_SUFFIX.search(name) is not None


def valid_id(text):
    return bool(_ID.match(text))


def area_id(collection_name):
    """'AREA_hall' -> 'hall', 'AREA_hall.001' -> 'hall'; None when the name is not an area."""
    if not collection_name.startswith(AREA_PREFIX):
        return None
    return strip_dup(collection_name[len(AREA_PREFIX):])


def is_portal(name):
    return strip_dup(name).startswith(PORTAL_PREFIX)


def portal_areas(name):
    """'PORTAL_start__hall' -> ('start', 'hall'); None when the name does not hold two ids."""
    base = strip_dup(name)
    if not base.startswith(PORTAL_PREFIX):
        return None
    parts = base[len(PORTAL_PREFIX):].split("__")
    if len(parts) != 2 or not parts[0] or not parts[1]:
        return None
    return parts[0], parts[1]


def is_collision(name):
    return strip_dup(name).endswith(COL_SUFFIX)


def dedup_names(names):
    """Deterministic export names for Blender '.001'-style duplicates.

    Returns {old: new} for every name that changes. Names are processed in sorted order, so the result
    does not depend on creation order. 'rock.001' -> 'rock_2' and 'wall_col.001' -> 'wall_2_col' (the
    '_col' suffix is kept so the role stays readable)."""
    taken = {n for n in names if not has_dup_suffix(n)}
    renames = {}
    for old in sorted(n for n in names if has_dup_suffix(n)):
        base = strip_dup(old)
        stem, suffix = (base[: -len(COL_SUFFIX)], COL_SUFFIX) if base.endswith(COL_SUFFIX) else (base, "")
        if base not in taken:
            new = base
        else:
            n = 2
            while f"{stem}_{n}{suffix}" in taken:
                n += 1
            new = f"{stem}_{n}{suffix}"
        taken.add(new)
        renames[old] = new
    return renames


def default_export_path(blend_path):
    """Where a .blend exports by default.

    game/sandbox/assets_src/levels/<name>.blend -> game/sandbox/assets/levels/<name>.glb. A .blend
    elsewhere exports next to itself. Returns '' for an unsaved file."""
    if not blend_path:
        return ""
    folder, file = os.path.split(os.path.abspath(blend_path))
    name = os.path.splitext(file)[0] + ".glb"
    parts = folder.replace("\\", "/").split("/")
    if "assets_src" in parts:
        i = len(parts) - 1 - parts[::-1].index("assets_src")
        parts[i] = "assets"
        folder = "/".join(parts)
    return os.path.normpath(os.path.join(folder, name))


def report_path(glb_path):
    """<name>.glb -> <name>.export.json next to it."""
    return os.path.splitext(glb_path)[0] + ".export.json"
