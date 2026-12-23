"""Blender (headless): carry one Mixamo-named clip from an old Meshy rig over to a new one of the same creature.

The rigs have the same bone names, but other rest poses and sizes, so the clip can't just be put on the new
skeleton. Both files also hold one clip that is the same move (CALIBRATE, e.g. Attack): on it every bone of the new rig
is turned by a constant angle from the old one's. That angle is measured and applied to the clip; the hips'
travel is scaled by the two rigs' hip heights. Writes an FBX (with the new model's mesh) for <Name>_anims*.fbx (meshy_prep.py).
  blender -b --factory-startup -P retarget_clip.py -- NEW.fbx OLD_WITH_CALIBRATE.fbx OLD_WITH_CLIP.fbx CALIBRATE CLIP OUT.fbx OUT_NAME
Used for the giant (Titan, Dec 2026): his jump from the old model's Titan_anims.fbx + Titan_anims2.fbx (git 767a3a7);
and for the castle boss's axe chop / leaping chop (Swampling, Dec 2026): from the user's "Boggles in Blue Shorts" export
("Attack" -> AxeChop, "Basic_Jump" -> AxeLeap, calibrated on "Running", which both files have).
"""
import math
import sys

import bpy
from mathutils import Matrix

new_f, cal_f, clip_f, calibrate, clip, out, out_name = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def load(path):
	objects, actions = set(bpy.data.objects), set(bpy.data.actions)
	bpy.ops.import_scene.fbx(filepath=path)
	arm = next(o for o in bpy.data.objects if o not in objects and o.type == "ARMATURE")
	return arm, {a.name.split("|")[1]: a for a in bpy.data.actions if a not in actions}


def play(arm, action):
	arm.animation_data.action = action
	arm.animation_data.action_slot = action.slots[0]


def pose_rot(arm, bone):
	return arm.pose.bones[bone].matrix.to_quaternion()


new, new_clips = load(new_f)
cal, cal_clips = load(cal_f)
old, old_clips = load(clip_f)
names = [b.name for b in new.data.bones]  # parents first
worst_rest = max(math.degrees(cal.data.bones[n].matrix_local.to_quaternion().rotation_difference(
	old.data.bones[n].matrix_local.to_quaternion()).angle) for n in names)
if worst_rest > 0.5:
	raise SystemExit("[retarget] the two old files are different rigs (%.1f deg)" % worst_rest)
play(new, new_clips[calibrate])
play(cal, cal_clips[calibrate])
scene.frame_set(1)
turn = {n: pose_rot(cal, n).inverted() @ pose_rot(new, n) for n in names}
worst, worst_bone = 0.0, ""
for f in range(1, int(cal_clips[calibrate].frame_range[1]) + 1, 8):
	scene.frame_set(f)
	for n in names:
		e = math.degrees((pose_rot(cal, n) @ turn[n]).rotation_difference(pose_rot(new, n)).angle)
		e = min(e, 360.0 - e)  # q and -q are the same turn
		if e > worst:
			worst, worst_bone = e, n
print("[retarget] calibrated on %s: worst error %.1f deg (%s)" % (calibrate, worst, worst_bone))

root = next(b.name for b in new.data.bones if b.parent is None)
size = new.data.bones[root].head_local.length / old.data.bones[root].head_local.length
play(old, old_clips[clip])
first, last = (int(round(x)) for x in old_clips[clip].frame_range)
frames = []
for f in range(first, last + 1):
	scene.frame_set(f)
	frames.append((f, {n: pose_rot(old, n) @ turn[n] for n in names}, old.pose.bones[root].matrix.translation * size))
action = bpy.data.actions.new(out_name)
new.animation_data.action = action
last_q = {}
for f, rots, hips in frames:
	want = {}
	for n in names:
		bone, pb = new.data.bones[n], new.pose.bones[n]
		pb.rotation_mode = "QUATERNION"
		rest = bone.matrix_local if bone.parent is None else bone.parent.matrix_local.inverted() @ bone.matrix_local
		parent = Matrix.Identity(4) if bone.parent is None else want[bone.parent.name]
		at = hips if bone.parent is None else (parent @ rest).translation
		want[n] = Matrix.Translation(at) @ rots[n].to_matrix().to_4x4()
		local = (parent @ rest).inverted() @ want[n]
		q = local.to_quaternion()
		if f > first and q.dot(last_q[n]) < 0:
			q.negate()  # the short way round between keys
		last_q[n] = q
		pb.rotation_quaternion = q
		pb.keyframe_insert("rotation_quaternion", frame=f)
		if bone.parent is None:
			pb.location = local.translation
			pb.keyframe_insert("location", frame=f)
# The new model's mesh stays in the file: it carries the bind pose. Without one the importer takes the pose of some
# frame as the rest pose, and the clip comes out twisted on the real skeleton (meshy_prep.py drops the mesh again).
for o in list(bpy.data.objects):
	if o is not new and o.parent is not new:
		bpy.data.objects.remove(o, do_unlink=True)
for a in list(bpy.data.actions):
	if a is not action:
		bpy.data.actions.remove(a)
scene.render.fps = 60
scene.frame_start, scene.frame_end = first, last
bpy.ops.export_scene.fbx(filepath=out, use_selection=False, add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=True,
	bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0)
print("[retarget] %s -> %s: %d frames, hips x%.2f, wrote %s" % (clip, out_name, len(frames), size, out))
