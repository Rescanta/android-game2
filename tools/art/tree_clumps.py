"""Blender (headless): pictures of dense clumps of 5 downloaded trees (Quaternius MegaKit .glb) for the far trees
deep in the fog round the map. One picture shows a whole clump (trees side by side and one behind the other,
crowns overlapping), so the fog is filled by a few repeated clump pictures instead of one picture per tree.
Every picture frames the same fixed window (WIDTH x HEIGHT metres, trees at their in-game sizes, base at the bottom
edge), so the game can draw them all at one scale (ALakeWorld::BuildForest, FLakeTerrain::ClumpCard*).
  blender -b --factory-startup -P tree_clumps.py -- OUT_DIR PX_WIDTH QUATERNIUS_DIR
Writes OUT_DIR/clump_<n>.png (PX_WIDTH x PX_WIDTH/2), NUM_CLUMPS of them.
"""
import math
import os
import random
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

# The six leaf colours, the same chance for each (World/TreeColours.h, keep in step); None = the kind's own colour.
COLOURS = {"green": (0.097, 0.207, 0.0), "pink": (0.786, 0.378, 0.535), "red": (0.30, 0.006, 0.006), "violet": (0.082, 0.006, 0.24),
	"violet-blue": (0.038, 0.018, 0.30), "blue": (0.003, 0.055, 0.33)}

WIDTH, HEIGHT = 32.0, 16.0  # metres, keep in step with FLakeTerrain::ClumpCardWidth / ClumpCardHeight
# Kinds per clump: P = pine, L = leafy, B = pink blossom (twisted). Mostly pines, like the forest edge in front.
CLUMPS = ["PPPPP", "PPPPP", "PPLPP", "LLLLL", "PLPLP", "PPPLB", "LLPLL", "PPBPP"]

args = sys.argv[sys.argv.index("--") + 1:]
out_dir, px, qdir = args[0], int(args[1]), args[2]
os.makedirs(out_dir, exist_ok=True)


def tint_leaves(objs, rgb):
	"""Multiply the leaf texture colour (materials whose image is a *Leaves* texture) by rgb."""
	done = set()
	for o in objs:
		for slot in o.material_slots:
			mat = slot.material
			if not mat or mat.name in done or not mat.use_nodes:
				continue
			nt = mat.node_tree
			if not any(n.type == "TEX_IMAGE" and n.image and "Leaves" in n.image.name for n in nt.nodes):
				continue
			done.add(mat.name)
			bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
			if not bsdf.inputs["Base Color"].links:
				continue
			link = bsdf.inputs["Base Color"].links[0]
			mix = nt.nodes.new("ShaderNodeMix")
			mix.data_type = "RGBA"
			mix.blend_type = "MULTIPLY"
			mix.inputs["Factor"].default_value = 1.0
			mix.inputs[7].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
			nt.links.new(link.from_socket, mix.inputs[6])
			nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])


def colour_leaves(objs, rgb):
	"""The leaves are one flat colour: give them another."""
	for o in objs:
		for slot in o.material_slots:
			nt = slot.material.node_tree if slot.material and slot.material.use_nodes else None
			if not nt or not any(n.type == "TEX_IMAGE" and n.image and not n.image.name.startswith("Bark_") for n in nt.nodes):  # (the pines' picture isn't called Leaves)
				continue
			base = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"]
			for link in list(base.links):
				nt.links.remove(link)
			base.default_value = (*[min(c, 1.0) for c in rgb], 1.0)


def add_tree(kind, rng, x, y, colour):
	"""Import one tree of this kind at (x, y), sized like AddNiceTree does in game; returns its objects."""
	name = {"P": "Pine_%d", "L": "Tree_%d", "B": "TwistedTree_%d"}[kind] % rng.randint(1, 5)
	before = set(bpy.data.objects)
	bpy.ops.import_scene.gltf(filepath=os.path.join(qdir, name + ".glb"))
	objs = [o for o in bpy.data.objects if o not in before]
	roots = [o for o in objs if o.parent is None]
	scale = {"P": rng.uniform(1.2, 1.55), "L": rng.uniform(1.0, 1.4), "B": rng.uniform(0.5, 0.6)}[kind]
	for r in roots:
		r.scale = (scale, scale, scale)
		r.rotation_euler = (0, 0, rng.uniform(0, 2 * math.pi))
		r.location = (x, y, 0)
	meshes = [o for o in objs if o.type == "MESH"]
	if colour != ("pink" if kind == "B" else "green"):
		# Coloured trees get a material of their own (imports share them), a little brighter for the same reason as below.
		for o in meshes:
			for slot in o.material_slots:
				slot.material = slot.material.copy() if slot.material else None
		colour_leaves(meshes, tuple(1.6 * c for c in COLOURS[colour]))
		return meshes
	# Leafy and blossom renders come out darker than those trees look in game (dense self-shadowed leaves).
	if kind == "L":
		tint_leaves(meshes, (2.6, 2.6, 2.6))
	elif kind == "B":
		grey_twisted_leaves()
		tint_leaves(meshes, tuple(1.9 * c for c in BLOSSOM_TINT))  # pink like MI_QT_Blossom, brighter (see above)
	return meshes


bag_rng, bag = random.Random(77), []


def draw_colour():
	"""Like FTreeColours::FBag."""
	if not bag:
		bag.extend(COLOURS)
		bag_rng.shuffle(bag)
	return bag.pop()


for n, kinds in enumerate(CLUMPS):
	rng = random.Random(1000 + n)
	bpy.ops.wm.read_factory_settings(use_empty=True)
	scene = bpy.context.scene
	# 5 trees across the middle ~14 m, alternately in front and behind, crowns overlapping.
	order = list(kinds)
	rng.shuffle(order)
	meshes = []
	for i, kind in enumerate(order):
		x = (i - 2) * 3.1 + rng.uniform(-0.8, 0.8)
		y = (0.0 if i % 2 == 0 else 3.0) + rng.uniform(-0.8, 0.8)
		meshes += add_tree(kind, rng, x, y, draw_colour())
	photo_bark.dress()
	bpy.context.view_layer.update()
	pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
	lo_z = min(p.z for p in pts)
	cx = 0.0  # the trees stand round x = 0
	cam_data = bpy.data.cameras.new("Cam")
	cam_data.type = "ORTHO"
	cam_data.ortho_scale = WIDTH  # the larger side
	cam = bpy.data.objects.new("Cam", cam_data)
	scene.collection.objects.link(cam)
	cam.location = (cx, -100.0, lo_z + HEIGHT / 2)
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
	scene.render.resolution_x = px
	scene.render.resolution_y = px // 2
	scene.render.image_settings.file_format = "PNG"
	scene.render.image_settings.color_mode = "RGBA"
	scene.view_settings.view_transform = "Standard"
	scene.render.filepath = os.path.join(out_dir, "clump_%d.png" % n)
	bpy.ops.render.render(write_still=True)
	top = max(p.z for p in pts) - lo_z
	print("[tree_clumps] %s -> clump_%d.png (tallest %.1f m of %.0f)" % ("".join(order), n, top, HEIGHT))
