"""The quality gate for DANgine cave levels (docs/design/BLENDER.md, "Quality gate").

validate(scene) checks a scene and returns a QCResult. Errors block the export, warnings are reported.
The operators and the headless scripts both call this."""

import os

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from . import naming

GEOMETRY_TYPES = {"MESH", "CURVE", "SURFACE", "FONT", "META"}
DEFAULT_TRI_BUDGET = 20000
DEFAULT_PORTAL_TOLERANCE = 0.1  # metres: how close a portal's rim must come to an area's geometry
PLANAR_TOLERANCE = 0.01  # metres
TRANSFORM_TOLERANCE = 1e-4


class Issue:
    def __init__(self, severity, code, obj, message):
        self.severity = severity  # "error" or "warning"
        self.code = code
        self.obj = obj  # object or collection name, or "" for the scene
        self.message = message

    def text(self):
        where = f"{self.obj}: " if self.obj else ""
        return f"{self.severity.upper():7} [{self.code}] {where}{self.message}"

    def to_dict(self):
        return {"code": self.code, "object": self.obj, "message": self.message}


class AreaInfo:
    def __init__(self, area_id, collection):
        self.id = area_id
        self.collection = collection
        self.objects = []  # names of exported objects (geometry, portals, empties)
        self.triangles = 0
        self.has_col = False
        self.budget = DEFAULT_TRI_BUDGET

    def to_dict(self):
        return {
            "id": self.id,
            "collection": self.collection,
            "objects": len(self.objects),
            "triangles": self.triangles,
            "budget": self.budget,
            "collision": "col" if self.has_col else "render",
        }


class QCResult:
    def __init__(self):
        self.issues = []
        self.areas = {}  # id -> AreaInfo
        self.portals = []  # (object name, a, b)
        self.object_area = {}  # object name -> area id, for every exported object
        self.renames = {}  # object name -> export name

    @property
    def errors(self):
        return [i for i in self.issues if i.severity == "error"]

    @property
    def warnings(self):
        return [i for i in self.issues if i.severity == "warning"]

    @property
    def ok(self):
        return not self.errors

    def error(self, code, obj, message):
        self.issues.append(Issue("error", code, obj, message))

    def warn(self, code, obj, message):
        self.issues.append(Issue("warning", code, obj, message))

    def summary(self):
        tris = sum(a.triangles for a in self.areas.values())
        return (f"QC: {len(self.errors)} error(s), {len(self.warnings)} warning(s); "
                f"{len(self.areas)} area(s), {len(self.portals)} portal(s), {tris} triangles")

    def report_text(self):
        lines = [i.text() for i in self.errors] + [i.text() for i in self.warnings]
        lines.append(self.summary())
        return "\n".join(lines)


def _included_collections(view_layer):
    """Collections not excluded from the view layer (unchecked in the outliner = ignored)."""
    out = set()

    def walk(lc):
        if lc.exclude:
            return
        out.add(lc.collection.name)
        for child in lc.children:
            walk(child)

    walk(view_layer.layer_collection)
    return out


def _world_mesh(obj, depsgraph):
    """Evaluated (modifiers applied) world-space vertices and polygons of a geometry object."""
    ob_eval = obj.evaluated_get(depsgraph)
    me = ob_eval.to_mesh()
    try:
        mw = obj.matrix_world
        verts = [mw @ v.co for v in me.vertices]
        polys = [tuple(p.vertices) for p in me.polygons]
    finally:
        ob_eval.to_mesh_clear()
    return verts, polys


def _with_bmesh(obj, depsgraph, fn):
    ob_eval = obj.evaluated_get(depsgraph)
    me = ob_eval.to_mesh()
    bm = bmesh.new()
    try:
        bm.from_mesh(me)
        bm.transform(obj.matrix_world)
        return fn(bm, me)
    finally:
        bm.free()
        ob_eval.to_mesh_clear()


def _newell_normal(pts):
    n = Vector((0.0, 0.0, 0.0))
    for i, p in enumerate(pts):
        q = pts[(i + 1) % len(pts)]
        n.x += (p.y - q.y) * (p.z + q.z)
        n.y += (p.z - q.z) * (p.x + q.x)
        n.z += (p.x - q.x) * (p.y + q.y)
    return n


def _is_convex(pts, normal):
    sign = 0
    count = len(pts)
    for i in range(count):
        a, b, c = pts[i], pts[(i + 1) % count], pts[(i + 2) % count]
        cross = (b - a).cross(c - b).dot(normal)
        if abs(cross) < 1e-9:
            continue  # collinear corner
        s = 1 if cross > 0 else -1
        if sign == 0:
            sign = s
        elif s != sign:
            return False
    return True


def _image_problem(img):
    if img is None:
        return "an image texture node has no image"
    if img.packed_file is not None or img.source in {"GENERATED", "VIEWER"}:
        return None
    path = bpy.path.abspath(img.filepath, library=img.library)
    if not img.filepath or not os.path.isfile(path):
        return f"image '{img.name}' not found at '{img.filepath}'"
    return None


def _id_props(id_block):
    """dg_* custom properties of an ID as plain JSON values."""
    out = {}
    for key in id_block.keys():
        if not key.startswith("dg_"):
            continue
        value = id_block[key]
        if hasattr(value, "to_dict"):
            value = value.to_dict()
        elif hasattr(value, "to_list"):
            value = value.to_list()
        out[key] = value
    return out


def area_props(collection):
    return _id_props(collection)


def validate(scene, view_layer=None, depsgraph=None):
    """Run the quality gate on a scene. Returns a QCResult."""
    view_layer = view_layer or bpy.context.view_layer
    depsgraph = depsgraph or bpy.context.evaluated_depsgraph_get()
    r = QCResult()
    included = _included_collections(view_layer)
    scene_budget = int(scene.get("dg_tri_budget", DEFAULT_TRI_BUDGET))
    tolerance = float(scene.get("dg_portal_tolerance", DEFAULT_PORTAL_TOLERANCE))

    # Areas: top-level AREA_ collections.
    top = list(scene.collection.children)
    area_colls = {}
    for coll in top:
        aid = naming.area_id(coll.name)
        if aid is None:
            continue
        if coll.name not in included:
            r.warn("area_excluded", coll.name, "excluded from the view layer, not exported")
            continue
        if not naming.valid_id(aid):
            r.error("area_id", coll.name, f"area id '{aid}' must use only a-z, 0-9 and _")
            continue
        if aid in r.areas:
            r.error("dup_area", coll.name, f"duplicate area id '{aid}' (also {r.areas[aid].collection})")
            continue
        info = AreaInfo(aid, coll.name)
        info.budget = int(coll.get("dg_tri_budget", scene_budget))
        r.areas[aid] = info
        area_colls[aid] = coll
    for coll in scene.collection.children_recursive:
        if naming.area_id(coll.name) is not None and coll not in top:
            r.error("area_nested", coll.name, "AREA_ collections must be top-level in the scene")
    if not r.areas:
        r.error("no_areas", "", "the scene has no AREA_<id> collections")

    # Which area each object belongs to.
    obj_areas = {}
    for aid, coll in area_colls.items():
        for obj in coll.all_objects:
            obj_areas.setdefault(obj.name, []).append(aid)

    for obj in scene.objects:
        areas = obj_areas.get(obj.name, [])
        if len(areas) > 1:
            r.error("multi_area", obj.name, f"in more than one area ({', '.join(sorted(areas))})")
            continue
        if not areas:
            if obj.type in GEOMETRY_TYPES and any(c.name in included for c in obj.users_collection):
                r.error("orphan", obj.name, "is in no AREA_ collection")
            continue
        r.object_area[obj.name] = areas[0]
        r.areas[areas[0]].objects.append(obj.name)

    # Names: '.001' duplicates are renamed in the export.
    r.renames = naming.dedup_names(list(r.object_area))
    for old, new in sorted(r.renames.items()):
        if old != new:
            r.warn("dup_name", old, f"duplicate-style name, exported as '{new}'")

    exported = [bpy.data.objects[n] for n in r.object_area]
    geometry = [o for o in exported if o.type in GEOMETRY_TYPES]
    portals = [o for o in geometry if naming.is_portal(o.name)]
    solids = [o for o in geometry if not naming.is_portal(o.name)]

    # Transforms.
    for obj in geometry:
        _, rot, scale = obj.matrix_world.decompose()
        if any(abs(s - 1.0) > TRANSFORM_TOLERANCE for s in scale):
            r.error("unapplied_scale", obj.name,
                    "unapplied scale ({:.3g}, {:.3g}, {:.3g}), apply it (Ctrl+A > Scale)".format(*scale))
        if rot.angle > TRANSFORM_TOLERANCE and rot.angle < 6.2831 - TRANSFORM_TOLERANCE:
            r.error("unapplied_rotation", obj.name, "unapplied rotation, apply it (Ctrl+A > Rotation)")

    # Per-area geometry, for portal contact tests.
    area_verts = {aid: [] for aid in r.areas}
    area_polys = {aid: [] for aid in r.areas}
    portal_polys = []  # (obj, world points)
    for obj in portals:
        verts, polys = _world_mesh(obj, depsgraph)
        portal_polys.append((obj, verts, polys))
    portal_bvh = None
    pv, pp = [], []
    for _, verts, polys in portal_polys:
        base = len(pv)
        pv.extend(verts)
        pp.extend(tuple(base + i for i in p) for p in polys)
    if pp:
        portal_bvh = BVHTree.FromPolygons(pv, pp)

    materials = set()
    for obj in solids:
        aid = r.object_area[obj.name]
        info = r.areas[aid]
        is_col = naming.is_collision(obj.name)
        if is_col:
            info.has_col = True
        for slot in obj.material_slots:
            if slot.material is not None:
                materials.add(slot.material)

        def check(bm, me, obj=obj, aid=aid, info=info, is_col=is_col):
            me.calc_loop_triangles()
            if not is_col:
                info.triangles += len(me.loop_triangles)
            base = len(area_verts[aid])
            area_verts[aid].extend(v.co.copy() for v in bm.verts)
            bm.verts.index_update()
            area_polys[aid].extend(tuple(base + v.index for v in f.verts) for f in bm.faces)
            ngons = sum(1 for f in bm.faces if len(f.verts) > 4)
            if ngons:
                r.warn("ngon", obj.name, f"{ngons} n-gon(s), triangulated on export")
            bad = []
            for e in bm.edges:
                faces = len(e.link_faces)
                if faces == 2:
                    continue
                if faces == 1 and not is_col and portal_bvh is not None:
                    mid = (e.verts[0].co + e.verts[1].co) * 0.5
                    hit = portal_bvh.find_nearest(mid, tolerance)
                    if hit[0] is not None:
                        continue  # an open edge along a portal: the cave continues in the next area
                bad.append(e)
            if bad:
                if is_col:
                    r.error("col_manifold", obj.name, f"collision mesh is not manifold ({len(bad)} open or shared edge(s))")
                elif "dg_nocollide" not in obj.keys():
                    r.warn("manifold", obj.name, f"non-manifold render mesh ({len(bad)} open or shared edge(s))")
            flipped = sum(1 for e in bm.edges if e.is_manifold and not e.is_contiguous)
            if flipped:
                r.warn("normals", obj.name, f"inconsistent normals ({flipped} edge(s) between faces wound opposite ways)")

        _with_bmesh(obj, depsgraph, check)

    # Portals.
    area_bvh = {aid: BVHTree.FromPolygons(area_verts[aid], area_polys[aid])
                for aid in r.areas if area_polys[aid]}
    for obj, verts, polys in portal_polys:
        pair = naming.portal_areas(obj.name)
        if pair is None:
            r.error("portal_name", obj.name, "portal names are PORTAL_<a>__<b> (two underscores)")
            continue
        a, b = pair
        if a == b:
            r.error("portal_areas", obj.name, "a portal joins two different areas")
            continue
        for x in (a, b):
            if x not in r.areas:
                r.error("portal_areas", obj.name, f"area '{x}' does not exist")
        if len(polys) != 1 or len(polys[0]) < 3:
            r.error("portal_shape", obj.name, f"a portal holds exactly one polygon (it has {len(polys)} face(s))")
            continue
        pts = [verts[i] for i in polys[0]]
        normal = _newell_normal(pts)
        if normal.length < 1e-9:
            r.error("portal_shape", obj.name, "portal polygon has no area")
            continue
        normal.normalize()
        centre = sum(pts, Vector()) / len(pts)
        off = max(abs((p - centre).dot(normal)) for p in pts)
        if off > PLANAR_TOLERANCE:
            r.error("portal_planar", obj.name, f"portal is not planar (a corner is {off:.3f} m off its plane)")
            continue
        if not _is_convex(pts, normal):
            r.error("portal_convex", obj.name, "portal polygon is not convex")
            continue
        samples = pts + [(pts[i] + pts[(i + 1) % len(pts)]) * 0.5 for i in range(len(pts))]
        touching = set()
        for aid, bvh in area_bvh.items():
            if any(bvh.find_nearest(s, tolerance)[0] is not None for s in samples):
                touching.add(aid)
        for x in (a, b):
            if x in r.areas and x not in touching:
                r.error("portal_touch", obj.name, f"portal does not touch area '{x}' (within {tolerance} m)")
        extra = touching - {a, b}
        if extra:
            r.error("portal_touch", obj.name,
                    f"portal touches more than two areas (also {', '.join(sorted(extra))})")
        r.portals.append((obj.name, a, b))

    # Materials.
    for mat in sorted(materials, key=lambda m: m.name):
        if mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.bl_idname == "ShaderNodeTexImage":
                problem = _image_problem(node.image)
                if problem:
                    r.error("texture", mat.name, problem)

    # Budgets.
    for info in r.areas.values():
        if info.triangles > info.budget:
            r.warn("budget", info.collection,
                   f"{info.triangles} triangles, over the area budget of {info.budget} (dg_tri_budget)")
    return r
