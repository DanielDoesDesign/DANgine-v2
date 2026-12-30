"""Keys a mob's reactions on MobRig: Hit_Soft, Hit_Hard and Death (one-shots), and drops the rig's Fly_*
actions (mobs walk). Trial keys, made to be replaced by hand-made ones.

    blender -b mobs/<Name>.blend --python scripts/key_reactions.py -- <Name>

Saves the mob file. Poses are written as offsets in the world (back: away from the facing, FORWARD), turned
into each bone's own rest space; the hands start from the file's saved pose (the arms up). The legs are keyed
at rest on the first frame and stay on IK, so the knees fold when the body drops.
"""
import sys
import math
import bpy
from mathutils import Quaternion, Vector

FORWARD = Vector((1.0, -1.0, 0.0)).normalized()
UP = Vector((0.0, 0.0, 1.0))
LEAN_AXIS = UP.cross(FORWARD)  # + leans forward, - leans back
HANDS = ("HandBone.L", "HandBone.R")


def main():
    name = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "Grunt"
    rig = bpy.data.objects["MobRig"]
    world_inv = rig.matrix_world.to_3x3().inverted()
    for a in [a for a in bpy.data.actions if a.name.startswith("Fly_")]:
        bpy.data.actions.remove(a)
    for a in [a for a in bpy.data.actions if a.name in (f"{name}_Hit_Soft", f"{name}_Hit_Hard", f"{name}_Death")]:
        bpy.data.actions.remove(a)

    base_hands = {h: rig.pose.bones[h].location.copy() for h in HANDS}
    saved_pose = {pb.name: (pb.location.copy(), pb.rotation_quaternion.copy(), pb.rotation_euler.copy(), pb.scale.copy()) for pb in rig.pose.bones}
    saved_action = rig.animation_data.action if rig.animation_data else None
    legs = [b.name for b in rig.data.bones if b.name not in ("COG", "ChestBone", "HeadBone") + HANDS and not b.name.startswith(("UpperArm", "ForeArm"))]

    def local(bone, v):  # a world offset in the bone's rest space
        return rig.data.bones[bone].matrix_local.to_3x3().inverted() @ (world_inv @ v)

    def lean(bone, degrees):  # about the axis across the facing
        return Quaternion(local(bone, LEAN_AXIS).normalized(), math.radians(degrees))

    def key(frame, cog_back=0.0, cog_down=0.0, cog_lean=0.0, chest=0.0, head=0.0, hands_back=0.0, hands_up=0.0, hands_out=0.0, slide=0.0):
        pb = rig.pose.bones
        pb["Root"].location = local("Root", FORWARD * slide)  # the whole body, feet too
        pb["Root"].keyframe_insert("location", frame=frame)
        pb["COG"].location = local("COG", -FORWARD * cog_back - UP * cog_down)
        pb["COG"].rotation_quaternion = lean("COG", cog_lean)
        pb["ChestBone"].rotation_quaternion = lean("ChestBone", chest)
        pb["HeadBone"].rotation_quaternion = lean("HeadBone", head)
        for h in HANDS:
            side = Vector((1.0 if h.endswith(".L") else -1.0, 0.0, 0.0))
            side = (side - side.project(FORWARD)).normalized()
            pb[h].location = base_hands[h] + local(h, -FORWARD * hands_back + UP * hands_up + side * hands_out)
        for b in ("COG", "ChestBone", "HeadBone") + HANDS:
            pb[b].keyframe_insert("location", frame=frame)
            pb[b].keyframe_insert("rotation_quaternion", frame=frame)

    def action(suffix, keys):
        ac = bpy.data.actions.new(f"{name}_{suffix}")
        ac.use_fake_user = True
        rig.animation_data_create()
        rig.animation_data.action = ac
        pb = rig.pose.bones
        for b in legs:  # the legs at rest on IK
            pb[b].location = (0, 0, 0)
            pb[b].rotation_quaternion = (1, 0, 0, 0)
            if pb[b].rotation_mode != "QUATERNION":
                pb[b].rotation_euler = (0, 0, 0)
            pb[b].keyframe_insert("location", frame=0)
            pb[b].keyframe_insert("rotation_quaternion" if pb[b].rotation_mode == "QUATERNION" else "rotation_euler", frame=0)
        pb["Root"]["IK_FK"] = 0.0
        pb["Root"].keyframe_insert('["IK_FK"]', frame=0)
        for frame, k in keys:
            key(frame, **k)
        return ac

    # A soft hit: a flinch back and straight again.
    action("Hit_Soft", [
        (0, {}),
        (1, dict(cog_back=0.12, chest=-12, head=-18, hands_back=0.15, hands_up=0.1)),
        (3, dict(cog_back=0.06, chest=-6, head=-8, hands_back=0.05)),
        (6, {}),
    ])
    # A hard hit: knocked back, the knees giving, the arms flung, then up again.
    action("Hit_Hard", [
        (0, {}),
        (1, dict(cog_back=0.35, cog_down=0.15, chest=-28, head=-35, hands_back=0.45, hands_up=0.35, hands_out=0.25)),
        (3, dict(cog_back=0.45, cog_down=0.3, chest=-32, head=-25, hands_back=0.35, hands_up=0.2, hands_out=0.3)),
        (6, dict(cog_back=0.25, cog_down=0.12, chest=-12, head=-6, hands_back=0.1)),
        (10, {}),
    ])
    # Death: the hard hit, the knees buckle, it falls back and lies still; slid forward as it falls, so the
    # body lies across the pivot and stays in its cell.
    action("Death", [
        (0, {}),
        (2, dict(cog_back=0.35, cog_down=0.15, chest=-28, head=-35, hands_back=0.45, hands_up=0.35, hands_out=0.25)),
        (5, dict(cog_back=0.3, cog_down=0.85, chest=-10, head=20, hands_up=-0.6, hands_out=0.3)),
        (9, dict(slide=0.6, cog_back=0.6, cog_down=0.95, cog_lean=-50, chest=-20, head=-30, hands_up=-0.9, hands_out=0.5)),
        (12, dict(slide=1.4, cog_back=0.9, cog_down=1.0, cog_lean=-85, chest=-10, head=-20, hands_up=-1.1, hands_out=0.7)),
        (14, dict(slide=1.4, cog_back=0.9, cog_down=1.0, cog_lean=-82, chest=-8, head=-10, hands_up=-1.1, hands_out=0.75)),
    ])

    rig.animation_data.action = saved_action
    if saved_action and saved_action.slots:
        rig.animation_data.action_slot = saved_action.slots[0]
    for pb in rig.pose.bones:  # the saved pose back: the sheet's base for bones an action leaves alone
        pb.location, pb.rotation_quaternion, pb.rotation_euler, pb.scale = saved_pose[pb.name]
    print("REACTIONS>>", sorted(a.name for a in bpy.data.actions))
    bpy.ops.wm.save_mainfile()


main()
