"""Builds MobRig.blend: the player's two armatures as one rig, for mobs drawn as one piece.

    blender -b Rig.blend --python scripts/make_mob_rig.py

Rig.blend is not changed. In MobRig.blend:
- the torso is turned to face as the legs (the player draws them as two layers facing apart) and lowered by
  TORSO_DROP so the chest sits on the groin;
- one armature, MobRig (the leg armature, so every leg action still binds), with ChestBone under COG: the
  torso rides the run;
- the hands no longer follow the gun (Weapon_Reference_Object): they are IK controllers under ChestBone, the
  arm chains two bones long, for attack animations;
- a HeadBone on the neck, carrying the head meshes.
The two-armature split (a torso that pivots at the hip) stays in Rig.blend, for bosses.
"""
import math
import os
import bpy
from mathutils import Matrix, Vector

TORSO_DROP = 0.6        # metres the torso comes down so the chest meets the groin
HEAD_BONE_LENGTH = 0.6

FOLDER = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(FOLDER, "MobRig.blend")

legs = bpy.data.objects["2.LegArmature"]
torso = bpy.data.objects["1.TorsoArmature"]
vl = bpy.context.view_layer

# 1. the torso faces as the legs (+90 degrees about Z) and comes down onto the groin
torso.matrix_world = (Matrix.Translation((0, 0, -TORSO_DROP)) @ Matrix.Rotation(math.radians(90), 4, 'Z')
                      @ torso.matrix_world)
vl.update()

# the hands stop following the gun (before the join, so their pose stays the rest pose)
for name in ("HandBone.L", "HandBone.R"):
    pb = torso.pose.bones[name]
    for c in list(pb.constraints):
        if c.type == 'CHILD_OF':
            pb.constraints.remove(c)
vl.update()

# 2. one armature: the torso joins the legs; its meshes keep their bones
kids = [(c, c.parent_bone, c.matrix_world.copy()) for c in torso.children]
for o in bpy.context.selected_objects:
    o.select_set(False)
legs.select_set(True)
torso.select_set(True)
vl.objects.active = legs
with bpy.context.temp_override(active_object=legs, object=legs,
                               selected_objects=[legs, torso], selected_editable_objects=[legs, torso]):
    bpy.ops.object.join()
rig = legs
rig.name = "MobRig"
rig.data.name = "MobRig"
for c, bone, mw in kids:
    c.parent = rig
    c.parent_type = 'BONE'
    c.parent_bone = bone
    c.matrix_world = mw

# 3. the bone tree: the torso rides COG, the hands are controllers under the chest, a head bone
vl.objects.active = rig
bpy.ops.object.mode_set(mode='EDIT')
eb = rig.data.edit_bones
eb["ChestBone"].parent = eb["COG"]
eb["ChestBone"].use_connect = False
for name in ("HandBone.L", "HandBone.R"):
    eb[name].parent = eb["ChestBone"]
    eb[name].use_connect = False
head = eb.new("HeadBone")
head.head = eb["ChestBone"].tail
head.tail = head.head + Vector((0, 0, HEAD_BONE_LENGTH))
head.roll = 0.0
head.parent = eb["ChestBone"]
head.use_deform = True
bpy.ops.object.mode_set(mode='OBJECT')

# the arm IK chains stop at the shoulder (two bones), so a reach never bends the spine
for name in ("ForeArmBone.L", "ForeArmBone.R"):
    for c in rig.pose.bones[name].constraints:
        if c.type == 'IK':
            c.target = rig
            c.subtarget = name.replace("ForeArmBone", "HandBone")
            c.chain_count = 2

# 4. the head meshes ride the head bone (lowered with the torso); the player's head now renders with the body
vl.update()
for name in ("Cube.002", "Helmut", "Spikes"):
    ob = bpy.data.objects.get(name)
    if ob is None:
        continue
    mw = Matrix.Translation((0, 0, -TORSO_DROP)) @ ob.matrix_world
    ob.parent = rig
    ob.parent_type = 'BONE'
    ob.parent_bone = "HeadBone"
    ob.matrix_world = mw
    ob.hide_render = False

# one piece: the body's three collections render and show together (the player's file renders them as passes)
for name in ("Body", "Legs", "Head"):
    coll = bpy.data.collections.get(name)
    if coll:
        coll.hide_render = False
        coll.hide_viewport = False
def _show(lc):
    if lc.collection.name in ("Body", "Legs", "Head"):
        lc.hide_viewport = False
        lc.exclude = False
    for ch in lc.children:
        _show(ch)
_show(vl.layer_collection)

# the palette sits next to the file
img = bpy.data.images.get("resurrect-64-1024.png")
if img:
    img.filepath = "//resurrect-64-1024.png"

# the default action: the run
walk = bpy.data.actions.get("Walk_Forward")
if walk and rig.animation_data:
    rig.animation_data.action = walk
    if walk.slots:
        rig.animation_data.action_slot = walk.slots[0]

vl.update()
bpy.ops.wm.save_as_mainfile(filepath=OUT)
print("RIG>>", OUT, len(rig.data.bones), "bones")
