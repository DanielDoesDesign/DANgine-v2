import bpy
import math
import os

class EXPORT_OT_sprites_modal(bpy.types.Operator):
    bl_idname = "export.sprite_animations_modal"
    bl_label = "Export Sprite Animations (Modal)"
    bl_options = {'REGISTER'}

    pivot_object: bpy.props.StringProperty(name="Pivot Object", default="ExportPivot")
    first_frame_only: bpy.props.BoolProperty(name="First Frame Only", default=True)
    overwrite: bpy.props.BoolProperty(name="Overwrite Existing", default=False)

    dir_s:  bpy.props.BoolProperty(name="South", default=True)
    dir_se: bpy.props.BoolProperty(name="South East", default=True)
    dir_e:  bpy.props.BoolProperty(name="East", default=True)
    dir_ne: bpy.props.BoolProperty(name="North East", default=True)
    dir_n:  bpy.props.BoolProperty(name="North", default=True)
    dir_nw: bpy.props.BoolProperty(name="North West", default=True)
    dir_w:  bpy.props.BoolProperty(name="West", default=True)
    dir_sw: bpy.props.BoolProperty(name="South West", default=True)

    # Internal state
    _queue = []
    _current_obj = None
    _pivot_obj = None
    _timer = None
    _original_rotation = None
    _orig_render_path = ""
    _base_dir = ""

    def invoke(self, context, event):
        return context.window_manager.invoke_props_dialog(self)

    def execute(self, context):
        # Find the first armature in the file
        self._current_obj = next(
            (obj for obj in bpy.data.objects if obj.type == 'ARMATURE'), None
        )
        if not self._current_obj:
            self.report({'ERROR'}, "No armature found in this file")
            return {'CANCELLED'}

        # Resolve pivot object (falls back to armature if not found)
        self._pivot_obj = bpy.data.objects.get(self.pivot_object)
        if not self._pivot_obj:
            self.report({'WARNING'}, f"Pivot object '{self.pivot_object}' not found — rotating armature directly")
            self._pivot_obj = self._current_obj

        # Collect all actions
        actions = list(bpy.data.actions)
        if not actions:
            self.report({'ERROR'}, "No actions found in this file")
            return {'CANCELLED'}

        # Prepare output directory
        scene = context.scene
        self._base_dir = bpy.path.abspath(scene.render.filepath)
        os.makedirs(self._base_dir, exist_ok=True)
        self._orig_render_path = scene.render.filepath

        directions = [
            ("1_s",  self.dir_s),
            ("2_se", self.dir_se),
            ("3_e",  self.dir_e),
            ("4_ne", self.dir_ne),
            ("5_n",  self.dir_n),
            ("6_nw", self.dir_nw),
            ("7_w",  self.dir_w),
            ("8_sw", self.dir_sw),
        ]

        self._queue = []
        for action in actions:
            start, end = 0, 7
            frames = [start] if self.first_frame_only else range(start, end)
            for i, (dir_label, enabled) in enumerate(directions):
                if not enabled:
                    continue
                for frame in frames:
                    self._queue.append((action, dir_label, frame, i, start))

        self._original_rotation = self._pivot_obj.rotation_euler.copy()
        self._current_obj.animation_data_create()

        self._timer = context.window_manager.event_timer_add(0.1, window=context.window)
        context.window_manager.modal_handler_add(self)
        print(f"==== EXPORT START ({self._current_obj.name}) | {len(actions)} actions ====")
        return {'RUNNING_MODAL'}

    def modal(self, context, event):
        if event.type not in {'TIMER', 'ESC'}:
            return {'PASS_THROUGH'}

        if event.type == 'ESC':
            print("Export cancelled by user")
            self.finish(context)
            return {'CANCELLED'}

        if not self._queue:
            self.finish(context)
            return {'FINISHED'}

        action, dir_label, frame, dir_index, frame_start = self._queue.pop(0)
        scene = context.scene

        self._current_obj.animation_data.action = action
        self._pivot_obj.rotation_euler[2] = math.radians((360 / 8) * dir_index)
        scene.frame_set(frame)

        anim_folder = os.path.normpath(os.path.join(self._base_dir, action.name))
        os.makedirs(anim_folder, exist_ok=True)

        filename = f"{action.name}_{dir_label}_{frame - frame_start:03d}.png"
        filepath = os.path.join(anim_folder, filename)

        if os.path.exists(filepath) and not self.overwrite:
            print(" Skipping (exists)", filename)
            return {'RUNNING_MODAL'}

        scene.render.filepath = filepath
        print(" Rendering", filename)
        bpy.ops.render.render(write_still=True)

        # Free render result buffer to prevent memory accumulation over long runs
        for image in bpy.data.images:
            if image.type == 'RENDER_RESULT':
                image.buffers_free()

        return {'RUNNING_MODAL'}

    def finish(self, context):
        context.window_manager.event_timer_remove(self._timer)
        self._pivot_obj.rotation_euler = self._original_rotation
        context.scene.render.filepath = self._orig_render_path
        print("==== EXPORT COMPLETE ====")


bpy.utils.register_class(EXPORT_OT_sprites_modal)
bpy.ops.export.sprite_animations_modal('INVOKE_DEFAULT')
