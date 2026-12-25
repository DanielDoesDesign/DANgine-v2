"""Export a cave level to DANgine: QC gate, glTF binary, then DANgine extras (docs/design/BLENDER.md).

export_level(scene, glb_path) validates, exports the objects of the AREA_ collections with Blender's glTF
exporter (+Y up, modifiers applied, custom properties as extras, textures embedded), then rewrites the
glTF JSON: each area becomes a parent node with {"dg_area": id, ...dg_* props}, portals get
{"dg_portal": [a, b]}, collision meshes {"dg_collision": true}, and '.001' names are renamed. The .blend is
left unchanged (only the selection is touched, and it is restored)."""

import datetime
import json
import os
import struct
import tempfile
import time

import bpy

from . import naming, qc

GLB_MAGIC = 0x46546C67  # 'glTF'
CHUNK_JSON = 0x4E4F534A
CHUNK_BIN = 0x004E4942


class ExportResult:
    def __init__(self, qc_result):
        self.qc = qc_result
        self.glb_path = ""
        self.report_path = ""
        self.report = {}
        self.written = False

    @property
    def ok(self):
        return self.qc.ok


def read_glb(path):
    """Returns (gltf json dict, bin chunk bytes or None)."""
    with open(path, "rb") as f:
        data = f.read()
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != GLB_MAGIC or version != 2:
        raise ValueError(f"{path} is not a glTF 2 binary")
    offset = 12
    doc, binary = None, None
    while offset < length:
        size, kind = struct.unpack_from("<II", data, offset)
        chunk = data[offset + 8: offset + 8 + size]
        if kind == CHUNK_JSON:
            doc = json.loads(chunk.decode("utf-8"))
        elif kind == CHUNK_BIN:
            binary = chunk
        offset += 8 + size
    return doc, binary


def write_glb(path, doc, binary):
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    js += b" " * (-len(js) % 4)
    chunks = struct.pack("<II", len(js), CHUNK_JSON) + js
    if binary is not None:
        binary = binary + b"\0" * (-len(binary) % 4)
        chunks += struct.pack("<II", len(binary), CHUNK_BIN) + binary
    with open(path, "wb") as f:
        f.write(struct.pack("<III", GLB_MAGIC, 2, 12 + len(chunks)))
        f.write(chunks)


def add_dangine_nodes(doc, scene, result):
    """Rewrite an exported glTF document in place: area parent nodes, portal and collision extras, renames."""
    nodes = doc.setdefault("nodes", [])
    scene_index = doc.get("scene", 0)
    gscene = doc["scenes"][scene_index]
    portal_of = {name: [a, b] for name, a, b in result.portals}
    by_area = {}
    loose = []
    for index in gscene.get("nodes", []):
        area = result.object_area.get(nodes[index].get("name"))
        if area is None:
            loose.append(index)
        else:
            by_area.setdefault(area, []).append(index)
    for node in nodes:
        name = node.get("name", "")
        if name not in result.object_area:
            continue
        if name in portal_of:
            node.setdefault("extras", {})["dg_portal"] = portal_of[name]
        elif naming.is_collision(name):
            node.setdefault("extras", {})["dg_collision"] = True
        node["name"] = result.renames.get(name, name)

    new_roots = []
    for aid in sorted(result.areas):
        info = result.areas[aid]
        extras = {"dg_area": aid}
        extras.update(qc.area_props(bpy.data.collections[info.collection]))
        node = {"name": naming.AREA_PREFIX + aid, "extras": extras}
        if by_area.get(aid):
            node["children"] = by_area[aid]
        nodes.append(node)
        new_roots.append(len(nodes) - 1)
    gscene["nodes"] = new_roots + loose


def _count(doc):
    return {
        "nodes": len(doc.get("nodes", [])),
        "meshes": len(doc.get("meshes", [])),
        "materials": len(doc.get("materials", [])),
        "images": len(doc.get("images", [])),
    }


def _write_json(path, data):
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2, sort_keys=False)
        f.write("\n")
    os.replace(tmp, path)


def export_level(scene, glb_path, check_only=False, view_layer=None):
    """Validate the scene and, unless check_only or QC failed, write <glb_path> and its .export.json.

    The report json is written whenever check_only is False, also when QC fails (so tools can show why)."""
    start = time.perf_counter()
    view_layer = view_layer or bpy.context.view_layer
    result = ExportResult(qc.validate(scene, view_layer))
    if check_only:
        return result

    glb_path = os.path.abspath(glb_path)
    os.makedirs(os.path.dirname(glb_path), exist_ok=True)
    result.glb_path = glb_path
    result.report_path = naming.report_path(glb_path)
    counts = {}

    if result.qc.ok:
        selected = [o for o in view_layer.objects if o.select_get()]
        active = view_layer.objects.active
        hidden = []
        fd, tmp_glb = tempfile.mkstemp(suffix=".glb", prefix="dg_export_")
        os.close(fd)
        try:
            for obj in selected:
                obj.select_set(False)
            for name in result.qc.object_area:
                obj = bpy.data.objects[name]
                if obj.hide_get(view_layer=view_layer):
                    obj.hide_set(False, view_layer=view_layer)
                    hidden.append(obj)
                obj.select_set(True, view_layer=view_layer)
            bpy.ops.export_scene.gltf(
                filepath=tmp_glb,
                export_format="GLB",
                use_selection=True,
                export_yup=True,
                export_apply=True,
                export_extras=True,
                export_cameras=False,
                export_lights=False,
                export_animations=False,
                export_materials="EXPORT",
                export_image_format="AUTO",
            )
            doc, binary = read_glb(tmp_glb)
        finally:
            for name in result.qc.object_area:
                obj = bpy.data.objects.get(name)
                if obj is not None:
                    obj.select_set(False, view_layer=view_layer)
            for obj in hidden:
                obj.hide_set(True, view_layer=view_layer)
            for obj in selected:
                obj.select_set(True, view_layer=view_layer)
            view_layer.objects.active = active
            if os.path.exists(tmp_glb):
                os.remove(tmp_glb)
        add_dangine_nodes(doc, scene, result.qc)
        tmp_out = glb_path + ".tmp"
        write_glb(tmp_out, doc, binary)
        os.replace(tmp_out, glb_path)
        result.written = True
        counts = _count(doc)

    r = result.qc
    result.report = {
        "level": os.path.splitext(os.path.basename(glb_path))[0],
        "ok": r.ok,
        "source": bpy.data.filepath.replace("\\", "/"),
        "glb": os.path.basename(glb_path) if result.written else None,
        "exported_at": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "seconds": round(time.perf_counter() - start, 3),
        "blender": bpy.app.version_string,
        "counts": counts,
        "triangles": sum(a.triangles for a in r.areas.values()),
        "areas": [r.areas[a].to_dict() for a in sorted(r.areas)],
        "portals": [{"object": r.renames.get(n, n), "areas": [a, b]} for n, a, b in r.portals],
        "renames": r.renames,
        "errors": [i.to_dict() for i in r.errors],
        "warnings": [i.to_dict() for i in r.warnings],
    }
    _write_json(result.report_path, result.report)
    return result
