#!/usr/bin/env python3
"""The castle gardens' mossy boulders (SM_Boulder_0/1, tools/build-boulder.sh): real stones instead of the old low-poly bushes.

Two steps, both seeded:
  python3 boulder.py                          the user's mossy wall photo (SourceArt/Reference/lake_castle_wall.jpg): the bare
                                              faces of its limestone blocks and its moss, quilted into two seamless tiles
  blender -b --factory-startup -P boulder.py -- [--preview]
                                              models each boulder in fine detail (~330k triangles), dresses it in the tiles
                                              (moss on top, lichen spots, earth round the foot) and bakes all that into a
                                              colour + a normal picture for a light mesh (TRIS triangles)
Output: SourceArt/Generated/Boulder/{Textures,Meshes}. 1 unit = 1 m, base at z = 0 (a bit of the stone is under it).
"""
import os
import sys

import numpy as np

try:
	import bpy
except ImportError:
	bpy = None

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PHOTO = os.path.join(ROOT, "SourceArt", "Reference", "lake_castle_wall.jpg")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Boulder")
TRIS = 1100
SIZE = 1024
# Bare stone / pure moss in the photo (x0, y0, x1, y1).
STONE = [(510, 195, 725, 320), (585, 355, 755, 450), (490, 505, 690, 595), (760, 485, 905, 600), (205, 715, 405, 905),
	(465, 640, 610, 805), (680, 655, 840, 805), (830, 860, 1060, 975), (625, 845, 755, 955), (1080, 540, 1270, 605), (240, 540, 435, 635)]
MOSS = [(1060, 180, 1230, 265), (1290, 355, 1440, 440), (1190, 850, 1290, 985), (1330, 885, 1480, 985), (1400, 655, 1520, 740), (900, 10, 1040, 80)]


# ---------------------------------------------------------------- step 1: photo -> tiles

def _seam(err):
	"""Min-error path down err (H, W): the column of the cut in each row."""
	h, w = err.shape
	cost = err.copy()
	for y in range(1, h):
		p = np.pad(cost[y - 1], 1, constant_values=1e9)
		cost[y] += np.minimum(np.minimum(p[:-2], p[1:-1]), p[2:])
	cut = np.empty(h, int)
	cut[-1] = int(np.argmin(cost[-1]))
	for y in range(h - 2, -1, -1):
		lo = max(cut[y + 1] - 1, 0)
		cut[y] = lo + int(np.argmin(cost[y, lo:cut[y + 1] + 2]))
	return cut


def _quilt(photo, rects, patch, overlap, cells, rng):
	"""Seamless square tile sewn from patches of the photo's rects (image quilting on a torus)."""
	step = patch - overlap
	n = step * cells
	canvas = np.zeros((n, n, 3), np.float32)
	filled = np.zeros((n, n), bool)
	mean = np.concatenate([photo[y0:y1, x0:x1].reshape(-1, 3) for x0, y0, x1, y1 in rects]).mean(0)
	ramp = np.arange(overlap)[None, :]
	for cy in range(cells):
		for cx in range(cells):
			ys = (np.arange(patch) + cy * step) % n
			xs = (np.arange(patch) + cx * step) % n
			old, has = canvas[np.ix_(ys, xs)], filled[np.ix_(ys, xs)]
			best, best_err = None, 1e30
			for _ in range(160):
				x0, y0, x1, y1 = rects[rng.integers(len(rects))]
				px, py = rng.integers(x0, x1 - patch + 1), rng.integers(y0, y1 - patch + 1)
				p = photo[py:py + patch, px:px + patch]
				if rng.random() < 0.5:
					p = p[:, ::-1]
				p = p + (mean - p.mean((0, 1))) * 0.75  # one stone's shade must not show as a square
				e = (((p - old) ** 2).sum(2) * has).sum() / max(has.sum(), 1)
				if e < best_err:
					best, best_err = p, e
			err = ((best - old) ** 2).sum(2)
			keep = np.ones((patch, patch), np.float32)  # where the new patch shows
			for turn in range(4):  # left, then the other sides, wherever something lies there already
				e, k, f = np.rot90(err, turn), np.rot90(keep, turn), np.rot90(has, turn)
				if f[patch // 2, 2]:
					k[:, :overlap] *= np.clip((ramp - _seam(e[:, :overlap])[:, None]) / 3.0 + 0.5, 0, 1)
			keep = np.where(has, keep, 1.0)[..., None]
			canvas[np.ix_(ys, xs)] = old * (1 - keep) + best * keep
			filled[np.ix_(ys, xs)] = True
	return np.clip(canvas, 0, 1)


def make_tiles():
	from PIL import Image
	photo = np.asarray(Image.open(PHOTO).convert("RGB"), np.float32) / 255
	os.makedirs(OUT, exist_ok=True)
	rng = np.random.default_rng(17)
	for name, rects, patch, overlap, cells in (("stone", STONE, 64, 22, 14), ("moss", MOSS, 64, 24, 10)):
		tile = _quilt(photo, rects, patch, overlap, cells, rng)
		Image.fromarray((tile * 255).astype(np.uint8)).save(os.path.join(OUT, "tile_%s.png" % name))
		print("[boulder] tile_%s.png %s" % (name, tile.shape))


# ---------------------------------------------------------------- step 2: Blender

def _noise(points, scale, seed, octaves=5, ridged=False):
	from mathutils import Vector, noise
	off = Vector((seed * 7.3, seed * 3.1, seed * 5.7))
	if ridged:
		return np.array([noise.ridged_multi_fractal(Vector(p) * scale + off, 1.0, 2.1, octaves, 1.0, 2.0) for p in points], np.float32)
	return np.array([noise.fractal(Vector(p) * scale + off, 1.0, 2.0, octaves) for p in points], np.float32)


def _step(x, a, b):
	t = np.clip((x - a) / (b - a), 0, 1)
	return t * t * (3 - 2 * t)


def _coords(mesh):
	a = np.empty(len(mesh.vertices) * 3, np.float32)
	mesh.vertices.foreach_get("co", a)
	return a.reshape(-1, 3)


def _normals(mesh):
	a = np.empty(len(mesh.vertices) * 3, np.float32)
	mesh.vertex_normals.foreach_get("vector", a)
	return a.reshape(-1, 3)


def _set_coords(mesh, v):
	mesh.vertices.foreach_set("co", v.astype(np.float32).ravel())
	mesh.update()


def model(index):
	"""The finely detailed stone, with what grows on it in the vertex colour (R moss, G lichen, B earth)."""
	rng = np.random.default_rng(100 + index)
	bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=8, radius=1.0)
	ob = bpy.context.object
	ob.name = "High%d" % index
	mesh = ob.data
	d = _coords(mesh)
	d /= np.linalg.norm(d, axis=1, keepdims=True)
	# A block broken along ~16 planes, its edges worn round.
	planes = rng.standard_normal((16, 3))
	planes /= np.linalg.norm(planes, axis=1, keepdims=True)
	planes = np.vstack([planes, np.eye(3), -np.eye(3)])
	dist = np.concatenate([rng.uniform(0.66, 1.0, 16), np.full(6, 0.98)])
	k = 34.0
	r = (np.clip(d @ planes.T / dist, 0, None) ** k).sum(1) ** (-1 / k)
	size = np.array([(0.62, 0.50, 0.47), (0.56, 0.56, 0.42)][index])
	v = d * r[:, None] * size
	v += d * (_noise(v, 2.2, index + 1, 3)[:, None] * 0.030)
	_set_coords(mesh, v)
	n = _normals(mesh)
	plain = v.copy()  # the light mesh is made from this: no ledges, so its picture stays in a few big pieces
	# Weathered layers, chipped steps, pits.
	layers = _noise(v * np.array([0.7, 0.7, 3.2]), 2.6, index + 11, 5, ridged=True)
	rough = _noise(v, 9.0, index + 21, 6)
	chips = _noise(v * np.array([1.0, 1.0, 1.8]), 4.2, index + 31, 3) * 3.0
	chips = np.floor(chips) + _step(chips - np.floor(chips), 0.0, 0.22)  # flat faces with sharp little ledges between them
	v = v + n * ((layers - layers.mean()) * 0.014 + rough * 0.011 + chips * 0.011)[:, None]
	_set_coords(mesh, v)
	n = _normals(mesh)
	v[:, 2] += size[2] * 0.62  # the rest is in the ground
	patch = _noise(v, 3.2, index + 41, 5)
	moss = _step(n[:, 2] * 0.9 + patch * 0.75, 0.74, 0.98)
	fluff = _noise(v, 26.0, index + 51, 3)
	v = v + n * (moss * (0.012 + 0.007 * fluff))[:, None]
	_set_coords(mesh, v)
	lichen = _step(_noise(v, 7.5, index + 61, 4), 0.42, 0.52) * (1 - moss)
	earth = 1 - _step(v[:, 2] + patch * 0.08, 0.02, 0.26)
	col = mesh.color_attributes.new("Grown", "FLOAT_COLOR", "POINT")
	col.data.foreach_set("color", np.stack([moss, lichen, earth, np.ones_like(moss)], 1).astype(np.float32).ravel())
	mesh.shade_smooth()
	plain[:, 2] += size[2] * 0.62
	return ob, plain


def dress(ob):
	mat = bpy.data.materials.new("Fine")
	mat.use_nodes = True
	nt = mat.node_tree
	bsdf = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED")
	link = nt.links.new
	where = nt.nodes.new("ShaderNodeNewGeometry")
	grown = nt.nodes.new("ShaderNodeVertexColor")
	grown.layer_name = "Grown"
	split = nt.nodes.new("ShaderNodeSeparateColor")
	link(grown.outputs["Color"], split.inputs["Color"])

	def tile(name, per_metre):
		scale = nt.nodes.new("ShaderNodeVectorMath")
		scale.operation = "SCALE"
		scale.inputs["Scale"].default_value = per_metre
		link(where.outputs["Position"], scale.inputs[0])
		img = nt.nodes.new("ShaderNodeTexImage")
		img.image = bpy.data.images.load(os.path.join(OUT, "tile_%s.png" % name))
		img.image.colorspace_settings.name = "Non-Color"  # sRGB numbers all the way: this Blender's colour tables may not load
		img.projection = "BOX"
		img.projection_blend = 0.35
		link(scale.outputs[0], img.inputs["Vector"])
		return img.outputs["Color"]

	def mix(kind, fac, a, b):
		m = nt.nodes.new("ShaderNodeMix")
		m.data_type = "RGBA"
		m.blend_type = kind
		for value, socket in ((fac, m.inputs[0]), (a, m.inputs[6]), (b, m.inputs[7])):
			if isinstance(value, (tuple, float)):
				socket.default_value = value
			else:
				link(value, socket)
		return m.outputs[2]

	stone, moss = tile("stone", 1.35), tile("moss", 2.1)
	grey = mix("MULTIPLY", 0.85, mix("MULTIPLY", 1.0, stone, (0.90, 0.90, 0.92, 1)), stone)  # darker, more contrast
	moss = mix("MULTIPLY", 1.0, moss, (0.62, 0.70, 0.60, 1))
	c = mix("MIX", split.outputs["Green"], grey, mix("MIX", 0.55, grey, (0.42, 0.40, 0.24, 1)))
	c = mix("MULTIPLY", split.outputs["Blue"], c, (0.50, 0.43, 0.33, 1))
	c = mix("MIX", split.outputs["Red"], c, moss)
	link(c, bsdf.inputs["Base Color"])
	bw = nt.nodes.new("ShaderNodeRGBToBW")
	link(c, bw.inputs[0])
	bump = nt.nodes.new("ShaderNodeBump")
	bump.inputs["Strength"].default_value = 0.55
	bump.inputs["Distance"].default_value = 0.012
	link(bw.outputs[0], bump.inputs["Height"])
	link(bump.outputs[0], bsdf.inputs["Normal"])
	ob.data.materials.append(mat)


def light_copy(high, plain, index):
	low = high.copy()
	low.data = high.data.copy()
	_set_coords(low.data, plain)
	low.name = low.data.name = "SM_Boulder_%d" % index
	bpy.context.collection.objects.link(low)
	low.data.materials.clear()
	low.data.color_attributes.remove(low.data.color_attributes["Grown"])
	bpy.ops.object.select_all(action="DESELECT")
	bpy.context.view_layer.objects.active = low
	low.select_set(True)
	dec = low.modifiers.new("Light", "DECIMATE")
	dec.ratio = TRIS * 1.25 / len(low.data.polygons)
	bpy.ops.object.modifier_apply(modifier=dec.name)
	bpy.ops.object.mode_set(mode="EDIT")
	bpy.ops.mesh.select_all(action="SELECT")
	bpy.ops.mesh.bisect(plane_co=(0, 0, -0.08), plane_no=(0, 0, 1), clear_inner=True)  # nobody sees what is in the ground
	bpy.ops.mesh.select_all(action="SELECT")
	bpy.ops.mesh.quads_convert_to_tris()
	bpy.ops.uv.smart_project(angle_limit=1.25, island_margin=0.012)
	bpy.ops.object.mode_set(mode="OBJECT")
	low.data.shade_smooth()
	return low


def _spread(a, hit, pixels=16):
	"""The picture carried on past the edges of its pieces, so that no black creeps in from between them."""
	a, hit = a * hit[..., None], hit.copy()
	for _ in range(pixels):
		total, count = np.zeros_like(a), np.zeros(hit.shape, np.float32)
		for axis, by in ((0, 1), (0, -1), (1, 1), (1, -1)):
			h = np.roll(hit, by, axis)
			total += np.roll(a, by, axis) * h[..., None]
			count += h
		new = ~hit & (count > 0)
		a[new] = total[new] / count[new][:, None]
		hit |= new
	a[~hit] = a[hit].mean(0)
	return a


def bake(high, low, index):
	mat = bpy.data.materials.new("Boulder%d" % index)
	mat.use_nodes = True
	low.data.materials.append(mat)
	nt = mat.node_tree
	node = nt.nodes.new("ShaderNodeTexImage")
	nt.nodes.active = node
	high.select_set(True)
	bpy.context.view_layer.objects.active = low
	scene = bpy.context.scene
	out = {}
	for kind, samples in (("DIFFUSE", 8), ("AO", 96), ("NORMAL", 8)):
		img = bpy.data.images.new("%s%d" % (kind, index), SIZE, SIZE, float_buffer=True)
		img.colorspace_settings.name = "Non-Color"
		node.image = img
		scene.cycles.samples = samples
		args = dict(type=kind, use_selected_to_active=True, cage_extrusion=0.09, max_ray_distance=0.25, margin=0)
		if kind == "DIFFUSE":
			args["pass_filter"] = {"COLOR"}
		bpy.ops.object.bake(**args)
		out[kind] = np.array(img.pixels[:], np.float32).reshape(SIZE, SIZE, 4)
	hit = out["DIFFUSE"][..., :3].sum(2) > 0.01
	out = {k: _spread(a[..., :3], hit) for k, a in out.items()}
	colour = out["DIFFUSE"] * (0.2 + 0.8 * np.clip(out["AO"], 0, 1)) ** (1 / 2.2)
	normal = out["NORMAL"].copy()
	normal[..., 1] = 1 - normal[..., 1]  # Unreal's green points down
	os.makedirs(os.path.join(OUT, "Textures"), exist_ok=True)
	paths = []
	for name, a in (("T_Boulder_%d" % index, colour), ("T_Boulder_%d_N" % index, normal)):
		img = bpy.data.images.new(name, SIZE, SIZE)
		img.colorspace_settings.name = "Non-Color"
		img.pixels[:] = np.dstack([np.clip(a, 0, 1), np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
		img.filepath_raw = os.path.join(OUT, "Textures", name + ".png")
		img.file_format = "PNG"
		img.save()
		paths.append(img.filepath_raw)
	# For the preview: the light mesh wears what was baked.
	bsdf = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED")
	bsdf.inputs["Roughness"].default_value = 0.9
	node.image = bpy.data.images.new("PreviewC%d" % index, SIZE, SIZE, float_buffer=True)
	node.image.colorspace_settings.name = "Non-Color"
	node.image.pixels[:] = np.dstack([np.clip(colour, 0, 1) ** 2.2, np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
	nt.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
	fine = nt.nodes.new("ShaderNodeTexImage")
	fine.image = bpy.data.images.new("Preview%d" % index, SIZE, SIZE, float_buffer=True)
	fine.image.colorspace_settings.name = "Non-Color"
	fine.image.pixels[:] = np.dstack([out["NORMAL"], np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
	nmap = nt.nodes.new("ShaderNodeNormalMap")
	nt.links.new(fine.outputs["Color"], nmap.inputs["Color"])
	nt.links.new(nmap.outputs[0], bsdf.inputs["Normal"])
	return low


def export(low):
	os.makedirs(os.path.join(OUT, "Meshes"), exist_ok=True)
	bpy.ops.object.select_all(action="DESELECT")
	low.select_set(True)
	bpy.context.view_layer.objects.active = low
	bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "Meshes", low.name + ".glb"), export_format="GLB", use_selection=True,
		export_materials="PLACEHOLDER", export_yup=True)
	print("[boulder] %s: %d triangles, size %s" % (low.name, len(low.data.polygons), tuple(round(x, 2) for x in low.dimensions)))


def preview(lows):
	from mathutils import Vector
	scene = bpy.context.scene
	for ob in scene.objects:
		ob.hide_render = ob not in lows
	for i, ob in enumerate(lows):
		ob.location.x = i * 1.5 - 0.75
	bpy.ops.mesh.primitive_plane_add(size=20)
	bpy.ops.object.light_add(type="SUN", rotation=(0.8, 0.2, 0.6))
	bpy.context.object.data.energy = 2.2
	scene.world = bpy.data.worlds.new("Sky")
	scene.world.use_nodes = True
	next(n for n in scene.world.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (0.2, 0.27, 0.4, 1)
	bpy.ops.object.camera_add(location=(0.3, -3.2, 1.7))
	cam = bpy.context.object
	cam.rotation_euler = (Vector((0, 0, 0.3)) - cam.location).to_track_quat("-Z", "Y").to_euler()
	scene.camera = cam
	scene.render.resolution_x, scene.render.resolution_y = 1400, 700
	scene.cycles.samples = 48
	scene.view_settings.view_transform = "Standard"
	scene.render.image_settings.file_format = "OPEN_EXR"
	scene.render.filepath = os.path.join(OUT, "preview.exr")
	bpy.ops.render.render(write_still=True)
	img = bpy.data.images.load(scene.render.filepath)
	a = np.array(img.pixels[:], np.float32).reshape(-1, 4)
	a[:, :3] = np.clip(a[:, :3], 0, 1) ** (1 / 2.2)
	png = bpy.data.images.new("preview", *img.size)
	png.colorspace_settings.name = "Non-Color"
	png.pixels[:] = a.ravel()
	png.filepath_raw, png.file_format = os.path.join(OUT, "preview.png"), "PNG"
	png.save()


def main():
	bpy.ops.wm.read_factory_settings(use_empty=True)
	scene = bpy.context.scene
	scene.render.engine = "CYCLES"
	lows = []
	for i in range(2):
		high, plain = model(i)
		dress(high)
		low = bake(high, light_copy(high, plain, i), i)
		high.hide_render = True
		high.hide_set(True)
		export(low)
		low.hide_render = True  # or it would throw its shade on the next one
		lows.append(low)
	if "--preview" in sys.argv:
		preview(lows)
	print("[boulder] DONE")


if __name__ == "__main__":
	make_tiles() if bpy is None else main()
