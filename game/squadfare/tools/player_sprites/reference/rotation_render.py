import bpy
import math
import os

class EXPORT_OT_sprites_modal(bpy.types.Operator):
    bl_idname = "export.sprite_animations_modal"
    bl_label = "Export Sprite Animations (Modal)"
    bl_options = {'REGISTER', 'UNDO'}

    object_choice: bpy.props.EnumProperty(
        name="Export Object",
        items=[("LEGS","Legs","Export Legs Armature"),
               ("TORSO","Torso","Export Torso Armature")],
        default="LEGS"
    )
    first_frame_only: bpy.props.BoolProperty(name="First Frame Only", default=True)

    dir_s:  bpy.props.BoolProperty(name="South", default=True)
    dir_se: bpy.props.BoolProperty(name="South East", default=True)
    dir_e:  bpy.props.BoolProperty(name="East", default=True)
    dir_ne: bpy.props.BoolProperty(name="North East", default=True)
    dir_n:  bpy.props.BoolProperty(name="North", default=True)
    dir_nw: bpy.props.BoolProperty(name="North West", default=True)
    dir_w:  bpy.props.BoolProperty(name="West", default=True)
    dir_sw: bpy.props.BoolProperty(name="South West", default=True)

    # Internal
    queue = []
    current_obj = None
    cam = None
    original_rotation = None
    orig_shift_x = 0.0
    orig_shift_y = 0.0
    base_dir = ""
    actions = []

    def invoke(self, context, event):
        return context.window_manager.invoke_props_dialog(self)

    def execute(self, context):
        # Assign object & camera shift
        if self.object_choice == "LEGS":
            self.obj_name = "2.LegArmature"
            self.camera_shift_x = 0.0
            self.camera_shift_y = 0.0
        else:
            self.obj_name = "1.TorsoArmature"
            self.camera_shift_x = 0.0
            self.camera_shift_y = 0.5

        self.current_obj = bpy.data.objects.get(self.obj_name)
        if not self.current_obj:
            self.report({'ERROR'}, f"Object {self.obj_name} not found")
            return {'CANCELLED'}
        self.current_obj.animation_data_create()

        # Detect actions that actually animate this armature
        self.actions.clear()
        for action in bpy.data.actions:
            for fcurve in action.fcurves:
                if fcurve.data_path.startswith("pose.bones"):
                    # Check if the fcurve targets a bone in this armature
                    try:
                        bone_name = fcurve.data_path.split('"')[1]  # "BoneName"
                        if bone_name in self.current_obj.pose.bones:
                            self.actions.append(action)
                            break
                    except IndexError:
                        continue

        if not self.actions:
            self.report({'ERROR'}, f"No actions found animating {self.obj_name}")
            return {'CANCELLED'}

        # Prepare export queue
        scene = context.scene
        self.base_dir = bpy.path.abspath(scene.render.filepath)
        if not os.path.exists(self.base_dir):
            os.makedirs(self.base_dir)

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

        self.queue.clear()
        for action in self.actions:
            start, end = map(int, action.frame_range)
            frames = [start] if self.first_frame_only else range(start, end+1)
            for i, (dir_label, enabled) in enumerate(directions):
                if not enabled:
                    continue
                for frame in frames:
                    self.queue.append((action, dir_label, frame, i, start))

        # Save rotation & camera
        self.original_rotation = self.current_obj.rotation_euler.copy()
        self.cam = scene.camera
        self.orig_shift_x = self.cam.data.shift_x
        self.orig_shift_y = self.cam.data.shift_y

        # Apply camera shift
        self.cam.data.shift_x += self.camera_shift_x
        self.cam.data.shift_y += self.camera_shift_y

        # Start modal export
        context.window_manager.modal_handler_add(self)
        print(f"==== EXPORT START ({self.obj_name}) ====")
        return {'RUNNING_MODAL'}

    def modal(self, context, event):
        if event.type in {'ESC'}:
            print("Export cancelled by user")
            self.finish(context)
            return {'CANCELLED'}

        if not self.queue:
            self.finish(context)
            return {'FINISHED'}

        # Export next frame
        action, dir_label, frame, dir_index, frame_start = self.queue.pop(0)
        scene = context.scene
        self.current_obj.animation_data.action = action

        # Apply rotation
        angle = (360 / 8) * dir_index
        self.current_obj.rotation_euler[2] = math.radians(angle)

        # Set frame
        scene.frame_set(frame)
        frame_index = frame - frame_start

        # Folder structure: object/action
        object_folder = os.path.join(self.base_dir, self.obj_name)
        anim_folder = os.path.join(object_folder, action.name)
        os.makedirs(anim_folder, exist_ok=True)

        filename = f"{action.name}_{dir_label}_{frame_index:03d}.png"
        filepath = os.path.join(anim_folder, filename)
        scene.render.filepath = filepath

        print(" Rendering", filename)
        bpy.ops.render.render(write_still=True)

        return {'RUNNING_MODAL'}

    def finish(self, context):
        self.current_obj.rotation_euler = self.original_rotation
        self.cam.data.shift_x = self.orig_shift_x
        self.cam.data.shift_y = self.orig_shift_y
        print("==== EXPORT COMPLETE ====")

# Register and call
bpy.utils.register_class(EXPORT_OT_sprites_modal)
bpy.ops.export.sprite_animations_modal('INVOKE_DEFAULT')