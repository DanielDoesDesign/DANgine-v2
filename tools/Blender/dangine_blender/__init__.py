"""DANgine Blender extension: 3D View sidebar tab "DANgine" with New cave, Validate and Export to DANgine.

The work is done by plain modules (cave, qc, export) that the headless scripts in tools/Blender call too."""

import bpy

from . import cave, export, naming, qc

# Last QC run, shown in the panel (not saved in the .blend).
_last = {"summary": "", "issues": [], "path": ""}


def _store(result, path=""):
    _last["summary"] = result.summary()
    _last["issues"] = [(i.severity, i.text()) for i in result.errors + result.warnings]
    _last["path"] = path


def _object_mode(context):
    if context.mode != "OBJECT" and context.active_object is not None:
        bpy.ops.object.mode_set(mode="OBJECT")


def export_path(context):
    """The panel's export path, or the default derived from the .blend name ('' if unsaved)."""
    custom = context.scene.dangine.export_path
    if custom:
        return bpy.path.abspath(custom)
    return naming.default_export_path(bpy.data.filepath)


class DangineSceneProps(bpy.types.PropertyGroup):
    export_path: bpy.props.StringProperty(
        name="Export to",
        description="Where the .glb goes. Empty: game/sandbox/assets/levels/<blend name>.glb "
                    "(for a .blend in assets_src/levels), else next to the .blend",
        subtype="FILE_PATH",
        default="",
    )


class DANGINE_OT_new_cave(bpy.types.Operator):
    bl_idname = "dangine.new_cave"
    bl_label = "New cave"
    bl_description = "Metric units, AREA_start and AREA_hall with placeholder rock, a portal, a _col example and the naming rules text"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        _object_mode(context)
        try:
            cave.build_starter_cave(context.scene)
        except ValueError as e:
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        self.report({"INFO"}, "Starter cave added (see the 'DANgine rules' text)")
        return {"FINISHED"}


def _report(op, result):
    for issue in result.errors:
        op.report({"ERROR"}, issue.text())
    for issue in result.warnings:
        op.report({"WARNING"}, issue.text())


class DANGINE_OT_validate(bpy.types.Operator):
    bl_idname = "dangine.validate"
    bl_label = "Validate"
    bl_description = "Run the DANgine quality gate (errors block export)"

    def execute(self, context):
        _object_mode(context)
        result = qc.validate(context.scene, context.view_layer)
        _store(result)
        _report(self, result)
        self.report({"INFO"} if result.ok else {"ERROR"}, result.summary())
        return {"FINISHED"}


class DANGINE_OT_export(bpy.types.Operator):
    bl_idname = "dangine.export"
    bl_label = "Export to DANgine"
    bl_description = "Validate, then write the level .glb and its .export.json report"

    def execute(self, context):
        _object_mode(context)
        path = export_path(context)
        if not path:
            self.report({"ERROR"}, "Save the .blend first, or set an export path")
            return {"CANCELLED"}
        result = export.export_level(context.scene, path, view_layer=context.view_layer)
        _store(result.qc, path if result.written else "")
        _report(self, result.qc)
        if not result.written:
            self.report({"ERROR"}, "Export blocked: " + result.qc.summary())
            return {"CANCELLED"}
        self.report({"INFO"}, f"Exported {path}")
        return {"FINISHED"}


class VIEW3D_PT_dangine(bpy.types.Panel):
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "DANgine"
    bl_label = "DANgine level"

    def draw(self, context):
        layout = self.layout
        layout.operator(DANGINE_OT_new_cave.bl_idname, icon="ADD")
        layout.separator()
        layout.prop(context.scene.dangine, "export_path")
        path = export_path(context)
        layout.label(text=path or "(save the .blend first)", icon="FILE")
        row = layout.row(align=True)
        row.operator(DANGINE_OT_validate.bl_idname, icon="CHECKMARK")
        row.operator(DANGINE_OT_export.bl_idname, icon="EXPORT")
        if _last["summary"]:
            box = layout.box()
            box.label(text=_last["summary"])
            if _last["path"]:
                box.label(text="Wrote " + _last["path"], icon="CHECKMARK")
            for severity, text in _last["issues"][:40]:
                box.label(text=text, icon="ERROR" if severity == "error" else "INFO")
            if len(_last["issues"]) > 40:
                box.label(text=f"... {len(_last['issues']) - 40} more (see the Info editor)")


classes = (DangineSceneProps, DANGINE_OT_new_cave, DANGINE_OT_validate, DANGINE_OT_export, VIEW3D_PT_dangine)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.Scene.dangine = bpy.props.PointerProperty(type=DangineSceneProps)


def unregister():
    del bpy.types.Scene.dangine
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
