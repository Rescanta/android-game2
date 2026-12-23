"""The GIANT WITH BOW (Lake day 12): the giant's own Meshy model, dressed in blue trousers and brown boots.

make_boots(mesh, armature)  called by meshy_prep.py for SourceArt/Meshy/BowGiant: the bare feet become boots
                            (every foot vertex moved onto the smooth hull round the toes, the shins thickened to a cuff).
As a script (Blender) it paints the clothes into copies of the giant's textures, by the bone and height each texel
belongs to, keeping the creases of the original:
  blender -b --factory-startup -P tools/art/bow_giant.py
      SourceArt/Meshy/BowGiant/BowGiant.fbx + ../Titan/T_Titan[_N].png -> T_BowGiant[_N].png
"""
import os

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

BOOT_TOP = 0.56      # metres up the 3 m model: mid calf
FOOT_TOP = 0.24      # below this the bare foot is replaced by the hull
SOLE_TOP = 0.045
BELT_BOTTOM = 1.665  # above it: the rope belt and skin stay as they were


def bone_of(mesh):
	names = {g.index: g.name.split(":")[-1] for g in mesh.vertex_groups}
	return [names[max(v.groups, key=lambda g: g.weight).group] if v.groups else "" for v in mesh.data.vertices]


def make_boots(mesh):
	me = mesh.data
	to_world, to_local = mesh.matrix_world, mesh.matrix_world.inverted()
	turn = to_world.to_3x3()
	bones = bone_of(mesh)
	pos = [to_world @ v.co for v in me.vertices]
	nrm = [(turn @ v.normal).normalized() for v in me.vertices]
	pos0 = [p.copy() for p in pos]
	moved = set()
	for side in ("Left", "Right"):
		boot = [i for i, b in enumerate(bones) if b in (side + "Foot", side + "ToeBase", side + "Leg") and pos[i].z < BOOT_TOP]
		foot = [i for i in boot if pos[i].z < FOOT_TOP]
		foot_set = set(foot)
		bm = bmesh.new()
		for i in foot:
			bm.verts.new(pos[i])
		bmesh.ops.convex_hull(bm, input=bm.verts)
		bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
		# Rounder than the hull itself: subdivided and smoothed, then blown up a little.
		bmesh.ops.triangulate(bm, faces=bm.faces)
		bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=2, use_grid_fill=True)
		for _ in range(2):
			bmesh.ops.smooth_vert(bm, verts=bm.verts, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
		bm.normal_update()
		for v in bm.verts:
			v.co += v.normal * 0.03
			v.co.z = max(v.co.z, 0.0)
		tree = BVHTree.FromBMesh(bm)
		bm.free()
		for i in boot:
			p = pos[i]
			out = p + nrm[i] * 0.022
			if p.z > BOOT_TOP - 0.07:
				out = p + nrm[i] * 0.045  # the turned-down cuff
			on_hull = tree.find_nearest(p)[0]
			blend = min(max((FOOT_TOP - p.z) / 0.07, 0.0), 1.0)
			pos[i] = out.lerp(on_hull, blend)
			moved.add(i)
		# The gaps between the toes: evened out over neighbours (seam copies as one), then back onto the hull.
		key = lambda i: tuple(round(c, 4) for c in pos0[i])
		near = {}
		for poly in me.polygons:
			vs = [v for v in poly.vertices if v in foot_set]
			for v in vs:
				near.setdefault(key(v), set()).update(key(u) for u in vs if u != v)
		at = {key(i): pos[i] for i in foot_set}
		for _ in range(40):
			at = {k: p.lerp(sum((at[n] for n in near[k]), Vector()) / len(near[k]), 0.5) if near.get(k) and k[2] < FOOT_TOP - 0.07 else p
				for k, p in at.items()}
			at = {k: p.lerp(tree.find_nearest(p)[0], min(max((FOOT_TOP - k[2]) / 0.07, 0.0), 1.0)) for k, p in at.items()}
		for i in foot_set:
			pos[i] = at[key(i)]
	# Shading normals: averaged over every vertex at the same place (the UV seams split them), the rest untouched.
	corner = [tuple(n.vector) for n in me.corner_normals]
	for i in moved:
		me.vertices[i].co = to_local @ pos[i]
	key = lambda i: tuple(round(c, 4) for c in pos[i])
	total = {}
	for poly in me.polygons:
		if any(v in moved for v in poly.vertices):
			a, b, c = (pos[v] for v in poly.vertices[:3])
			n = (b - a).cross(c - a)
			for v in poly.vertices:
				total[key(v)] = total.get(key(v), Vector((0, 0, 0))) + n
	back = turn.inverted()
	for poly in me.polygons:
		for li, v in zip(poly.loop_indices, poly.vertices):
			if v in moved and total[key(v)].length > 1e-12:
				corner[li] = tuple((back @ total[key(v)]).normalized())
	me.normals_split_custom_set(corner)
	print("[meshy_prep] BowGiant: boots (%d vertices)" % len(moved))


def blur(a, w, radius):
	"""Mean of a over a box, counting only texels with weight w."""
	def box(x):
		for axis in (0, 1):
			c = np.cumsum(np.insert(np.pad(x, [(radius + 1, radius) if k == axis else (0, 0) for k in (0, 1)], mode="edge"), 0, 0, axis), axis)
			n = x.shape[axis]
			hi = np.take(c, np.arange(2 * radius + 2, 2 * radius + 2 + n), axis)
			lo = np.take(c, np.arange(1, 1 + n), axis)
			x = hi - lo
		return x
	return box(a * w) / np.maximum(box(w), 1e-6)


def paint():
	root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
	art = os.path.join(root, "SourceArt", "Meshy")
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.ops.import_scene.fbx(filepath=os.path.join(art, "BowGiant", "BowGiant.fbx"))
	mesh = next(o for o in bpy.context.scene.objects if o.type == "MESH")

	def load(name):
		img = bpy.data.images.load(os.path.join(art, "Titan", name))
		img.colorspace_settings.name = "Non-Color"  # the file's own numbers in and out
		w, h = img.size
		return np.array(img.pixels[:], np.float32).reshape(h, w, 4)

	colour, normal = load("T_Titan.png"), load("T_Titan_N.png")
	size = colour.shape[0]
	me, bones = mesh.data, bone_of(mesh)
	uv = np.array([d.uv[:] for d in me.uv_layers[0].data], np.float32) * size
	pos = [mesh.matrix_world @ v.co for v in me.vertices]
	height = np.full((size, size), -1.0, np.float32)  # of the texels that are worn (hips, legs, feet)
	for poly in me.polygons:
		vs = list(poly.vertices)
		if not any(bones[v].endswith(("Hips", "UpLeg", "Leg", "Foot", "ToeBase")) for v in vs):
			continue
		loops = list(poly.loop_indices)
		for k in range(1, len(vs) - 1):
			tri = [0, k, k + 1]
			p = uv[[loops[t] for t in tri]]
			z = np.array([pos[vs[t]].z for t in tri], np.float32)
			lo = np.maximum(np.floor(p.min(0)).astype(int) - 2, 0)
			hi = np.minimum(np.ceil(p.max(0)).astype(int) + 3, size)
			if (hi <= lo).any():
				continue
			gx, gy = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
			d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
			if abs(d) < 1e-6:
				continue
			a = ((p[1, 1] - p[2, 1]) * (gx - p[2, 0]) + (p[2, 0] - p[1, 0]) * (gy - p[2, 1])) / d
			b = ((p[2, 1] - p[0, 1]) * (gx - p[2, 0]) + (p[0, 0] - p[2, 0]) * (gy - p[2, 1])) / d
			c = 1 - a - b
			# (a texel and a half past the triangle: no old skin bleeding in at the seams)
			edge = 1.5 * max(np.abs(p[1] - p[0]).max(), np.abs(p[2] - p[0]).max(), 1.0) / max(abs(d), 1e-3)
			inside = (a >= -edge) & (b >= -edge) & (c >= -edge)
			strict = (a >= 0) & (b >= 0) & (c >= 0)
			part = height[lo[1]:hi[1], lo[0]:hi[0]]
			new = np.clip(a * z[0] + b * z[1] + c * z[2], z.min(), z.max())
			take = strict | (inside & (part < 0))
			part[take] = new[take]

	lum = colour[..., :3] @ np.array([0.3, 0.59, 0.11], np.float32)
	cloth = (colour[..., 0] - colour[..., 2] > 0.055) & (lum > 0.25)
	worn = (height >= 0) & (height < BELT_BOTTOM)
	boots = worn & (height < BOOT_TOP)
	trousers = worn & ~boots
	detail = np.ones_like(lum)
	for part, power in ((worn & cloth, 1.0), (worn & ~cloth, 0.45)):
		mean = blur(lum, part.astype(np.float32), 24)
		detail[part] = np.clip(lum[part] / np.maximum(mean[part], 0.02), 0.45, 1.7) ** power
	blue, brown, sole, cuff = (np.array(c, np.float32) / 255 for c in ((48, 84, 146), (72, 39, 18), (32, 20, 13), (100, 60, 30)))
	out = colour.copy()
	out[trousers, :3] = blue * detail[trousers, None]
	shade = np.where((height < SOLE_TOP)[..., None], sole, np.where((height > BOOT_TOP - 0.07)[..., None], cuff, brown))
	out[boots, :3] = shade[boots] * (1 + (detail[boots, None] - 1) * np.where(height[boots] < FOOT_TOP, 0.12, 0.6)[:, None])
	flat = np.array([0.5, 0.5, 1.0], np.float32)
	keep = np.where(boots, np.where(height < FOOT_TOP, 0.0, 0.25), np.where(trousers & ~cloth, 0.45, 1.0))[..., None].astype(np.float32)
	nout = normal.copy()
	nout[..., :3] = flat + (normal[..., :3] - flat) * keep
	for name, px in (("T_BowGiant.png", np.clip(out, 0, 1)), ("T_BowGiant_N.png", nout)):
		img = bpy.data.images.new(name, size, size, alpha=False)
		img.colorspace_settings.name = "Non-Color"
		img.pixels = px.ravel()
		img.filepath_raw = os.path.join(art, "BowGiant", name)
		img.file_format = "PNG"
		img.save()
	print("[bow_giant] trousers %.1f%%, boots %.1f%% of the texture" % (100 * trousers.mean(), 100 * boots.mean()))


if __name__ == "__main__":
	paint()
