"""Blender (headless): the far-away pictures of the trees (UTreeImpostorComponent), made so that nobody sees a tree switch
from its 3D model to its picture: 8 views all round each tree, each the bare colour of bark and leaves WITHOUT any light,
plus which way every spot faces (the game's own sun lights the picture like the model, M_TreeView).
  blender -b --factory-startup -P tree_views.py -- OUT_DIR CELL_PX TREE.glb...
Writes OUT_DIR/view_<tree>_<view>_{c,n}.png and sizes.json: per tree [half width, bottom, height] in metres round its foot.
Normal pictures: the directions of the game's mesh axes (x, y mirrored, z) * 0.5 + 0.5, alpha = how much of it is leaves.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import photo_bark

VIEWS = 8
photo_bark.RAW = True
# The Tints of the leaves' materials (build_content.py: MI_QT_Pine, MI_QT_Leaves, MI_QT_Blossom): keep in step.
TINTS = {"Pine": (0.9, 1.0, 0.9), "Tree": (1.0, 1.05, 0.9), "Twisted": (1.0, 0.48, 0.68), "SM_Old": (1.0, 1.0, 1.0)}

args = sys.argv[sys.argv.index("--") + 1:]
out_dir, size, trees = args[0], int(args[1]), args[2:]
os.makedirs(out_dir, exist_ok=True)


def grey_leaves():
	"""The twisted trees' red leaves are grey in the game (thirdparty_trees.py, same formula)."""
	import numpy as np
	for img in bpy.data.images:
		if "Twisted" not in img.name or "Leaves" not in img.name or not img.size[0]:
			continue
		img.colorspace_settings.name = "Non-Color"
		a = np.array(img.pixels[:], dtype=np.float32).reshape(-1, 4)
		lum = a[:, :3].max(axis=1)
		lum = lum / max(float(np.percentile(lum[a[:, 3] > 0.5], 90)), 1e-3) * 0.9
		a[:, :3] = np.clip(lum, 0, 1)[:, None]
		img.pixels[:] = a.ravel().tolist()


def flat_material(mat, tint):
	"""Emission of (colour) or (direction), cut out by the picture's alpha. Returns a function that switches."""
	nt = mat.node_tree
	tex = next(n for n in nt.nodes if n.type == "TEX_IMAGE" and n.image and ("Leaves" in n.image.name or "Leaf" in n.image.name
		or "Bark" in n.image.name))
	leaves = "Bark" not in tex.image.name
	# The picture's own numbers, untouched by Blender's colour management (its profile may fail to load: then nothing is decoded).
	if tex.image.colorspace_settings.name != "Non-Color":
		tex.image.colorspace_settings.name = "Non-Color"  # (would undo changed pixels: those pictures have it already)
	out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
	N = nt.nodes.new
	mul = N("ShaderNodeVectorMath")
	mul.operation = "MULTIPLY"
	nt.links.new(tex.outputs["Color"], mul.inputs[0])
	mul.inputs[1].default_value = [t ** (1 / 2.2) for t in tint] if leaves else (1, 1, 1)
	geo = N("ShaderNodeNewGeometry")
	enc = N("ShaderNodeVectorMath")
	enc.operation = "MULTIPLY_ADD"
	nt.links.new(geo.outputs["Normal"], enc.inputs[0])
	enc.inputs[1].default_value = (0.5, -0.5, 0.5)
	enc.inputs[2].default_value = (0.5, 0.5, 0.5)
	mask = N("ShaderNodeCombineXYZ")
	mask.inputs[0].default_value = 1.0 if leaves else 0.0
	emit = N("ShaderNodeEmission")
	mix = N("ShaderNodeMixShader")
	clear = N("ShaderNodeBsdfTransparent")
	if leaves:
		cut = N("ShaderNodeMath")
		cut.operation = "GREATER_THAN"
		cut.inputs[1].default_value = 0.45  # M_Foliage's clip value
		nt.links.new(tex.outputs["Alpha"], cut.inputs[0])
		nt.links.new(cut.outputs[0], mix.inputs[0])
	else:
		mix.inputs[0].default_value = 1.0
	nt.links.new(clear.outputs[0], mix.inputs[1])
	nt.links.new(emit.outputs[0], mix.inputs[2])
	nt.links.new(mix.outputs[0], out.inputs["Surface"])
	src = {"c": mul.outputs[0], "n": enc.outputs[0], "m": mask.outputs[0]}
	return lambda what: nt.links.new(src[what], emit.inputs["Color"])


sizes = []
for n, path in enumerate(trees):
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.ops.import_scene.gltf(filepath=path)
	name = os.path.basename(path)
	photo_bark.dress_old_tree() if "OldTree" in name else photo_bark.dress()
	if name.startswith("Twisted"):
		grey_leaves()
	tint = next(t for k, t in TINTS.items() if name.startswith(k))
	meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
	used = {s.material for o in meshes for s in o.material_slots}
	switch = [flat_material(m, tint) for m in used]
	pts = [o.matrix_world @ v.co for o in meshes for v in o.data.vertices]
	half = max(math.hypot(p.x, p.y) for p in pts) * 1.02
	low, high = min(p.z for p in pts), max(p.z for p in pts)
	height = (high - low) * 1.01
	sizes.append([half, low, height])
	scene = bpy.context.scene
	cam_data = bpy.data.cameras.new("Cam")
	cam_data.type = "ORTHO"
	cam_data.clip_end = 400.0
	cam = bpy.data.objects.new("Cam", cam_data)
	scene.collection.objects.link(cam)
	scene.camera = cam
	r = scene.render
	r.engine = "CYCLES"
	scene.cycles.device = "CPU"
	scene.cycles.samples = 32
	scene.cycles.use_denoising = False
	scene.cycles.transparent_max_bounces = 64
	r.film_transparent = True
	r.resolution_x = r.resolution_y = size
	# The cell is square, the tree's box usually isn't: stretched to fill it (the picture's mesh has the true size).
	w, h = 2 * half, height
	cam_data.ortho_scale = max(w, h)
	if w > h:
		r.pixel_aspect_x, r.pixel_aspect_y = w / h, 1.0
	else:
		r.pixel_aspect_x, r.pixel_aspect_y = 1.0, h / w
	r.image_settings.file_format = "PNG"
	r.image_settings.color_mode = "RGBA"
	scene.view_settings.view_transform = "Standard"  # writes sRGB-encoded numbers: tree_views_pack.py undoes that
	for k in range(VIEWS):
		a = 2 * math.pi * k / VIEWS  # seen from this side, in the game's axes (y mirrored)
		d = Vector((math.cos(a), -math.sin(a), 0))
		cam.location = d * 100 + Vector((0, 0, low + height / 2))
		cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
		for what in "cnm":
			for s in switch:
				s(what)
			r.filepath = os.path.join(out_dir, "view_%d_%d_%s.png" % (n, k, what))
			bpy.ops.render.render(write_still=True)
	print("[tree_views] %s: %.1f m tall, %.1f m wide" % (name, height, 2 * half))
json.dump(sizes, open(os.path.join(out_dir, "sizes.json"), "w"))
