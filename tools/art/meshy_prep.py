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
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
src, dst, extras = args[0], args[1], args[2:]
RENAME = {"Running": "Run", "Walking": "Walk", "ArcheryShot1": "Shoot", "ShotandSlowFallBackward": "Death",
	"ShotandFallBackward": "Death", "RunandShoot": "RunShoot", "JumpOverObstacle2": "Jump"}
# Clips that travel (the hips move forward through the clip): made in place (hips keep only their up / down
# motion), since the game moves the creature itself.
IN_PLACE = {"Jump"}
# Clips never used, dropped so they can't be: the user asked for no slash / thrust moves (Dec 2026); jumps unused.
SKIP = {"LeftSlash", "RightHandSwordSlash", "ThrustSlash", "BasicJump", "RegularJump", "JumpOverObstacle2inplace"}
# Per model (by file name): its own clip names, and if KEEP is given only those clips are kept (the global SKIP
# doesn't apply then). Gunner = the machine-gun ally (Mixamo clips from Meshy): the sword slash is his knife stab.
MODEL = os.path.splitext(os.path.basename(src))[0]
PER_MODEL = {
	"Gunner": {
		"rename": {"WalkForwardWhileShooting": "ShootWalk", "WalkBackwardWhileShootinginplace": "ShootBack",
			"RightHandSwordSlash": "Knife", "SpartanKick": "Kick", "RoundhouseKick": "Kick2", "HighKick": "Kick3"},
		"keep": {"Run", "Walk", "ShootWalk", "ShootBack", "Knife", "Kick", "Kick2", "Kick3"},
		"in_place": {"Run", "Walk", "ShootWalk", "ShootBack"},
	},
	# Swampling = the spear creature (+ brute, runner): two runs (the runner uses RunFast) and two death falls
	# (one picked at random). Its second walk ("walking_2") travels, so it is dropped.
	"Swampling": {
		"rename": {"ShotandFallForward": "DeathForward"},
		# AxeChop / AxeLeap: the boss brute's two axe attacks (Swampling_anims_chop / _leap.fbx, carried over from the
		# user's "Boggles" file by retarget_clip.py). The game moves the body through the leap, so the clip doesn't.
		"keep": {"Run", "RunFast", "Walk", "Death", "DeathForward", "AxeChop", "AxeLeap"},
		"grounded": {"AxeLeap": (100, 147)},
	},
	# Titan = the giant (the "Forest Sentinel" export, Dec 2026). Its "walking_2" travels and its fast run
	# is too quick for something this tall (GiantGait), so both are dropped; the jump comes
	# from the older giant model, carried over by retarget_clip.py (Titan_anims_jump.fbx).
	"Titan": {
		"keep": {"Run", "Walk", "Attack", "Jump"},
	},
	# BowGiant = the "Giant with bow" of Lake day 12: the same giant with two bow shots (one for short range, one
	# taking an arrow from the back for long range) and his own death fall; dressed by bow_giant.py.
	"BowGiant": {
		"rename": {"ArcheryShot1": "ShootNear", "DrawandShootfromBack": "ShootFar"},
		"keep": {"Run", "Walk", "ShootNear", "ShootFar", "Death"},
	},
}
CONFIG = PER_MODEL.get(MODEL, {})
RENAME = dict(RENAME, **CONFIG.get("rename", {}))
IN_PLACE = IN_PLACE | CONFIG.get("in_place", set())
KEEP = CONFIG.get("keep")
# Clips with a jump in them that the game makes itself: (first, last) frame in the air. The hips stay over the same
# spot and don't rise between those frames (the legs still tuck and stretch).
GROUNDED = CONFIG.get("grounded", {})


def dropped(name):
	return name not in KEEP if KEEP is not None else name in SKIP


def clip_name(action):
	# Meshy: "SmartRigArmature|Attack|BaseLayer" -> "Attack"; Blender's own exports (retarget_clip.py): "Rig|Rig|Jump".
	parts = [p for p in action.name.split("|") if not p.startswith("BaseLayer")]
	name = parts[-1]
	name = "".join(ch for ch in name if ch.isalnum()) or "Clip"
	return RENAME.get(name, name)


def armature_of(objects):
	return next((o for o in objects if o.type == "ARMATURE"), None)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
scene = bpy.context.scene
arm = armature_of(scene.objects)
if arm is None:
	# A static Meshy model (no skeleton, no clips): rigged from code (meshy_rig.py), posed by the game.
	sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
	import meshy_rig
	arm = meshy_rig.rig(MODEL, scene)
if os.path.basename(dst) == "Firewing.fbx":
	# The black fire breather: the regular flyer (this Grimwing) with a mouth that opens.
	sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
	import firewing
	firewing.make(arm, next(o for o in scene.objects if o.type == "MESH"), os.path.join(os.path.dirname(dst), "T_Firewing.png"))
if MODEL == "BowGiant":
	sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
	import bow_giant
	bow_giant.make_boots(next(o for o in scene.objects if o.type == "MESH"))
actions = {}
for action in list(bpy.data.actions):
	if dropped(clip_name(action)):
		print("[meshy_prep] %s: dropped clip %s" % (src, clip_name(action)))
		bpy.data.actions.remove(action)
		continue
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
		if dropped(name):
			print("[meshy_prep] %s: dropped clip %s" % (extra, name))
			bpy.data.actions.remove(action)
			continue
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
def assign(action):
	arm.animation_data.action = action
	if hasattr(arm.animation_data, "action_suitable_slots") and arm.animation_data.action_suitable_slots:
		arm.animation_data.action_slot = arm.animation_data.action_suitable_slots[0]


def make_in_place(action, air=None):
	"""Cancel the root bone's horizontal travel (world X/Y) on every frame; its height is kept.
	With AIR (first, last frame of a jump) only that jump is cancelled, both its travel and its height: the feet stay
	where they are planted before and after it."""
	assign(action)
	root = next(b for b in arm.pose.bones if b.parent is None)
	first, last = (int(round(x)) for x in action.frame_range)
	frames = list(range(first, last + 1))
	orig, world = [], []
	for f in frames:
		scene.frame_set(f)
		orig.append(root.location.copy())
		world.append((arm.matrix_world @ root.matrix).translation.copy())
	# A pose location lives in the bone's rest frame: world delta -> local via (armature world x rest) inverse.
	to_local = (arm.matrix_world @ root.bone.matrix_local).to_3x3().inverted()
	start = world[0]
	for f, loc, w in zip(frames, orig, world):
		if air:
			flight = world[frames.index(air[0]):frames.index(air[1]) + 1]
			jump = flight[-1] - flight[0]
			part = min(max((f - air[0]) / (air[1] - air[0]), 0.0), 1.0)
			# Height: the throw's own curve, up to where the hips are at standing height at the top.
			rise = max(max(p.z for p in flight) - start.z, 0.0)
			delta = Vector((-jump.x * part, -jump.y * part, -rise * 4.0 * part * (1.0 - part)))
		else:
			delta = Vector((start.x - w.x, start.y - w.y, 0.0))
		root.location = loc + to_local @ delta
		root.keyframe_insert("location", frame=f)
	print("[meshy_prep] %s: in place (root travelled %.2f m)" % (action.name, (world[-1] - world[0]).length))


if arm is not None:
	arm.animation_data_create()
	for name in IN_PLACE:
		if name in actions:
			make_in_place(actions[name])
	for name, air in GROUNDED.items():
		if name in actions:
			make_in_place(actions[name], air)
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
bpy.ops.export_scene.fbx(filepath=dst, use_selection=False, add_leaf_bones=False, bake_anim=bool(actions),
	bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
	bake_anim_step=1.0, bake_anim_simplify_factor=0.0, path_mode="STRIP", embed_textures=False)
print("[meshy_prep] wrote " + dst)
