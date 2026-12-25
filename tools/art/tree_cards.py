"""Blender (headless): render the downloaded trees (Quaternius MegaKit .glb) as flat pictures for the far trees in
the fog round the map ("tree cards"). Each tree is rendered from the front with an orthographic camera, lit from
the lake side, on a transparent background, its height filling the square picture (base at the bottom edge).
  blender -b --factory-startup -P tree_cards.py -- OUT_DIR SIZE TREE.glb...
Writes OUT_DIR/card_<n>.png in the order given.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import photo_bark


def grey_twisted_leaves():
	"""The twisted trees' leaves are RED in the download; in game they are turned light grey (thirdparty_trees.py,
	same formula) and tinted pink by MI_QT_Blossom. Do the same here, or the pictures come out red."""
	import numpy as np
	for img in bpy.data.images:
		if "Twisted" not in img.name or "Leaves" not in img.name or img.get("greyed") or not img.size[0]:
			continue
		a = np.array(img.pixels[:], dtype=np.float32).reshape(-1, 4)
		lum = a[:, :3].max(axis=1)
		solid = lum[a[:, 3] > 0.5]
		lum = lum / max(float(np.percentile(solid, 90)) if solid.size else 1.0, 1e-3) * 0.9
		a[:, :3] = np.clip(lum, 0, 1)[:, None]
		img.pixels[:] = a.ravel().tolist()
		img["greyed"] = True


# MI_QT_Blossom's Tint (build_content.py): keep in step.
BLOSSOM_TINT = (1.0, 0.48, 0.68)

args = sys.argv[sys.argv.index("--") + 1:]
out_dir, size, trees = args[0], int(args[1]), args[2:]
os.makedirs(out_dir, exist_ok=True)

for n, path in enumerate(trees):
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.ops.import_scene.gltf(filepath=path)
	if "OldTree" in os.path.basename(path):
		photo_bark.dress_old_tree()
	else:
		photo_bark.dress()
	meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
	if "Twisted" in os.path.basename(path):
		# In game the twisted trees' grey leaves are tinted pink (MI_QT_Blossom): same here.
		grey_twisted_leaves()
		for mat in bpy.data.materials:
			if not mat.use_nodes or not any(n.type == "TEX_IMAGE" and n.image and "Leaves" in n.image.name for n in mat.node_tree.nodes):
				continue
			nt = mat.node_tree
			bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
			link = bsdf.inputs["Base Color"].links[0]
			mix = nt.nodes.new("ShaderNodeMix")
			mix.data_type = "RGBA"
			mix.blend_type = "MULTIPLY"
			mix.inputs["Factor"].default_value = 1.0
			mix.inputs[7].default_value = (*BLOSSOM_TINT, 1.0)
			nt.links.new(link.from_socket, mix.inputs[6])
			nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
	pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
	lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
	hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
	height = hi.z - lo.z
	width = max(hi.x - lo.x, hi.y - lo.y)
	extent = max(height, width) * 1.02
	cx, cy = (lo.x + hi.x) / 2, (lo.y + hi.y) / 2
	scene = bpy.context.scene
	cam_data = bpy.data.cameras.new("Cam")
	cam_data.type = "ORTHO"
	cam_data.ortho_scale = extent
	cam = bpy.data.objects.new("Cam", cam_data)
	scene.collection.objects.link(cam)
	# Looking along +Y (front view), picture bottom = tree base.
	cam.location = (cx, cy - 100.0, lo.z + extent / 2)
	cam.rotation_euler = (math.radians(90), 0, 0)
	cam_data.clip_end = 400.0
	scene.camera = cam
	sun_data = bpy.data.lights.new("Sun", "SUN")
	sun_data.energy = 4.0
	sun = bpy.data.objects.new("Sun", sun_data)
	sun.rotation_euler = (math.radians(50), 0, math.radians(-30))
	scene.collection.objects.link(sun)
	world = bpy.data.worlds.new("W")
	world.use_nodes = True
	world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
	world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
	scene.world = world
	scene.render.engine = "CYCLES"
	scene.cycles.device = "CPU"
	scene.cycles.samples = 24
	scene.cycles.use_denoising = False
	scene.render.film_transparent = True
	scene.render.resolution_x = scene.render.resolution_y = size
	scene.render.image_settings.file_format = "PNG"
	scene.render.image_settings.color_mode = "RGBA"
	scene.view_settings.view_transform = "Standard"
	scene.render.filepath = os.path.join(out_dir, "card_%d.png" % n)
	bpy.ops.render.render(write_still=True)
	print("[tree_cards] %s -> card_%d.png (%.1f m tall, %.1f m wide)" % (os.path.basename(path), n, height, width))
