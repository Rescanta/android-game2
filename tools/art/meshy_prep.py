"""Blender (headless): clean a Meshy FBX for Unreal's importer.

Meshy's clips are 60 fps but their length isn't a whole number of frames and their keys are thinned out, so
Unreal guesses a 12 fps rate and rejects them. This re-exports the model with every animation baked on every
frame (60 fps, whole-frame range), no key reduction, same mesh and skeleton.
  blender -b --factory-startup -P meshy_prep.py -- IN.fbx OUT.fbx
"""
import math
import sys

import bpy

src, dst = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
scene = bpy.context.scene
scene.render.fps = 60
scene.render.fps_base = 1.0
start, end = 10 ** 9, -10 ** 9
for action in bpy.data.actions:
	a, b = action.frame_range
	start, end = min(start, math.floor(a)), max(end, math.ceil(b))
if start > end:
	start, end = 1, 1
scene.frame_start, scene.frame_end = int(start), int(end)
print("[meshy_prep] %s: %d actions, frames %d..%d" % (src, len(bpy.data.actions), start, end))
bpy.ops.export_scene.fbx(filepath=dst, use_selection=False, add_leaf_bones=False, bake_anim=True,
	bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
	bake_anim_step=1.0, bake_anim_simplify_factor=0.0, path_mode="STRIP", embed_textures=False)
print("[meshy_prep] wrote " + dst)
