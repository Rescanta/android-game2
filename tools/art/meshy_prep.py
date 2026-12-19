"""Blender (headless): clean a Meshy FBX for Unreal's importer.

Meshy's clips are 60 fps but their length isn't a whole number of frames and their keys are thinned out, so
Unreal guesses a 12 fps rate and rejects them. This re-exports the model with every animation baked on every
frame (60 fps, whole-frame range), no key reduction, same mesh and skeleton.

Extra animation files (e.g. the same model re-rigged in Meshy with more clips) only lend their motion: their
clips are put on the first file's skeleton (same bone names) and their meshes/armatures are dropped, so the
model itself never changes. A clip name already taken (e.g. a second "Running") keeps the first file's clip.
Clips are named by their Meshy name: Running -> Run, Walking -> Walk, Attack -> Attack, ArcheryShot1 -> Shoot,
Shot_and_Slow_Fall_Backward -> Death.
  blender -b --factory-startup -P meshy_prep.py -- IN.fbx OUT.fbx [EXTRA_ANIMS.fbx ...]
"""
import math
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
src, dst, extras = args[0], args[1], args[2:]
RENAME = {"Running": "Run", "Walking": "Walk", "ArcheryShot1": "Shoot", "ShotandSlowFallBackward": "Death"}


def clip_name(action):
	# Meshy: "SmartRigArmature|Attack|BaseLayer" -> "Attack".
	parts = action.name.split("|")
	name = parts[1] if len(parts) >= 2 else parts[0]
	name = "".join(ch for ch in name if ch.isalnum()) or "Clip"
	return RENAME.get(name, name)


def armature_of(objects):
	return next((o for o in objects if o.type == "ARMATURE"), None)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
scene = bpy.context.scene
arm = armature_of(scene.objects)
actions = {}
for action in list(bpy.data.actions):
	action.name = clip_name(action)
	action.use_fake_user = True
	actions[action.name] = action
for extra in extras:
	before_objects, before_actions = set(scene.objects), set(bpy.data.actions)
	bpy.ops.import_scene.fbx(filepath=extra)
	new_objects = [o for o in scene.objects if o not in before_objects]
	extra_arm = armature_of(new_objects)
	missing = set(b.name for b in extra_arm.data.bones) - set(b.name for b in arm.data.bones) if extra_arm else set()
	if missing:
		raise SystemExit("[meshy_prep] %s: bones not in %s: %s" % (extra, src, sorted(missing)[:8]))
	for action in [a for a in bpy.data.actions if a not in before_actions]:
		name = clip_name(action)
		if name in actions:
			print("[meshy_prep] %s: skip %s (already have %s)" % (extra, action.name, name))
			bpy.data.actions.remove(action)
			continue
		action.name = name
		action.use_fake_user = True
		actions[name] = action
		print("[meshy_prep] %s: took clip %s" % (extra, name))
	for o in new_objects:
		bpy.data.objects.remove(o, do_unlink=True)
# The exporter bakes each action on the armature; give the armature one of them so it has animation data.
if arm is not None and actions:
	arm.animation_data_create()
	first = actions.get("Run") or next(iter(actions.values()))
	arm.animation_data.action = first
	if hasattr(arm.animation_data, "action_suitable_slots") and arm.animation_data.action_suitable_slots:
		arm.animation_data.action_slot = arm.animation_data.action_suitable_slots[0]
scene.render.fps = 60
scene.render.fps_base = 1.0
start, end = 10 ** 9, -10 ** 9
for action in bpy.data.actions:
	a, b = action.frame_range
	start, end = min(start, math.floor(a)), max(end, math.ceil(b))
if start > end:
	start, end = 1, 1
scene.frame_start, scene.frame_end = int(start), int(end)
print("[meshy_prep] %s: %d actions (%s), frames %d..%d" % (src, len(bpy.data.actions), ", ".join(sorted(actions)), start, end))
bpy.ops.export_scene.fbx(filepath=dst, use_selection=False, add_leaf_bones=False, bake_anim=True,
	bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
	bake_anim_step=1.0, bake_anim_simplify_factor=0.0, path_mode="STRIP", embed_textures=False)
print("[meshy_prep] wrote " + dst)
