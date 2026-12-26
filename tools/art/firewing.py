"""Blender: Firewing, the castle's black fire breather, made from the regular flyer's own model (Grimwing).

Called by meshy_prep.py when its output is Firewing.fbx (tools/build-models.sh). The mouth is only painted on the Grimwing,
so its lips are cut open here, with a dark mouth and teeth behind them, and a Jaw bone opens it. The head also hangs on
the Head bone (the Grimwing's hangs on Neck), so it can look down the fire it blows.
Writes the black skin (T_Firewing.png) next to the FBX; the eyes keep their colour.
"""
import os

import bmesh
import bpy
import numpy as np
from mathutils import Vector

# Metres in the model's own frame: it faces -Y, feet at 0.
LIP_Z, LIP_CURVE, LIP_HALF = 1.525, 1.3, 0.116
JAW_AT = Vector((0.0, -0.01, 1.51))
NECK_TOP = Vector((0.0, -0.01, 1.44))
TEX = 1024


def smooth(v, a, b):
	t = min(max((v - a) / (b - a), 0.0), 1.0)
	return t * t * (3 - 2 * t)


def free_patches(mesh):
	"""Two spots of the texture no triangle uses: UV centres for the mouth's inside and the teeth."""
	n = 512
	used = np.zeros((n, n), bool)
	uv = mesh.uv_layers.active.data
	for p in mesh.polygons:
		c = np.array([uv[i].uv for i in p.loop_indices]) * n
		lo, hi = np.maximum(np.floor(c.min(0)).astype(int) - 1, 0), np.minimum(np.ceil(c.max(0)).astype(int) + 1, n)
		y, x = np.mgrid[lo[1]:hi[1], lo[0]:hi[0]] + 0.5
		inside = np.ones(x.shape, bool)
		area = (c[1][0] - c[0][0]) * (c[2][1] - c[0][1]) - (c[1][1] - c[0][1]) * (c[2][0] - c[0][0])
		for i in range(len(c)):  # within a texel of the triangle
			e = c[(i + 1) % len(c)] - c[i]
			d = (e[0] * (y - c[i][1]) - e[1] * (x - c[i][0])) * (1 if area > 0 else -1)
			inside &= d > -1.2 * max(np.hypot(*e), 1e-6)
		used[lo[1]:hi[1], lo[0]:hi[0]] |= inside
	total = np.pad(used.astype(int).cumsum(0).cumsum(1), ((1, 0), (1, 0)))
	for size in (24, 20, 16, 12, 9, 7, 5):
		spots = []
		block = total[size:, size:] - total[:-size, size:] - total[size:, :-size] + total[:-size, :-size]
		for y, x in np.argwhere(block == 0):
			if all(abs(x - q[0]) >= size or abs(y - q[1]) >= size for q in spots):
				spots.append((int(x), int(y)))
				if len(spots) == 2:
					print("[meshy_prep] Firewing: free texture spots of %d/%d" % (size, n))
					return [((q[0] + size / 2) / n, (q[1] + size / 2) / n) for q in spots], size / n
	raise SystemExit("[meshy_prep] Firewing: no free spot in the texture")


def eye_mask(body):
	"""Where on the texture (TEX x TEX) the front of the face round the eyes lies."""
	mask = np.zeros((TEX, TEX), np.float32)
	uv, verts = body.data.uv_layers.active.data, [body.matrix_world @ v.co for v in body.data.vertices]
	for p in body.data.polygons:
		c = sum((verts[i] for i in p.vertices), Vector()) / len(p.vertices)
		if c.z > 1.56 and c.z < 1.74 and c.y < -0.10 and abs(c.x) < 0.17:
			t = np.array([uv[i].uv for i in p.loop_indices]) * TEX
			lo, hi = np.maximum(np.floor(t.min(0)).astype(int), 0), np.minimum(np.ceil(t.max(0)).astype(int) + 1, TEX)
			mask[lo[1]:hi[1], lo[0]:hi[0]] = 1
	return mask


def skin(image, body, patches, size, path):
	a = np.array(image.pixels[:], np.float32).reshape(image.size[1], image.size[0], 4)
	f = image.size[0] // TEX
	a = a[: TEX * f, : TEX * f].reshape(TEX, f, TEX, f, 4).mean((1, 3))
	rgb = a[..., :3]
	lum = rgb @ np.array([0.3, 0.59, 0.11], np.float32)
	# Coal black, with the skin's own wrinkles and scales still to be seen.
	black = np.clip((lum[..., None] - 0.06) * 0.42, 0.012, 1) * np.array([1.0, 0.96, 0.95], np.float32)
	# Eyes: the only light skin-less pixels of the texture (whites) and the brown irises between them.
	white = np.clip((lum - 0.5) / 0.08, 0, 1) * eye_mask(body)
	near = white.copy()
	for _ in range(26):  # grow over the irises
		near = np.maximum.reduce([near, np.roll(near, 1, 0), np.roll(near, -1, 0), np.roll(near, 1, 1), np.roll(near, -1, 1)])
	for _ in range(26):  # and back again
		near = np.minimum.reduce([near, np.roll(near, 1, 0), np.roll(near, -1, 0), np.roll(near, 1, 1), np.roll(near, -1, 1)])
	eye = rgb * np.array([1.05, 0.8, 0.42], np.float32)  # yellowed by the fire
	out = black * (1 - near[..., None]) + eye * near[..., None]
	for (u, v), colour in zip(patches, ((0.10, 0.012, 0.008), (0.80, 0.72, 0.52))):
		h = size * 0.5
		out[int((v - h) * TEX):int((v + h) * TEX), int((u - h) * TEX):int((u + h) * TEX)] = colour
	im = bpy.data.images.new("T_Firewing", TEX, TEX)
	im.pixels = np.dstack([np.clip(out, 0, 1), np.ones((TEX, TEX), np.float32)]).ravel()
	im.filepath_raw, im.file_format = path, "PNG"
	im.save()
	print("[meshy_prep] Firewing: wrote " + path)


def make(arm, body, tex_path):
	colour = next(i for i in bpy.data.images if "baseColor" in i.name)
	patches, size = free_patches(body.data)
	skin(colour, body, patches, size, tex_path)

	# ----- bones
	bpy.context.view_layer.objects.active = arm
	bpy.ops.object.mode_set(mode="EDIT")
	bones, inv = arm.data.edit_bones, arm.matrix_world.inverted()
	head = next(b for b in bones if b.name.endswith("Head"))
	neck = next(b for b in bones if b.name.endswith("Neck"))
	length = head.length
	prefix = head.name[:-4]
	head.head = inv @ NECK_TOP
	head.tail = head.head + (inv.to_3x3() @ Vector((0, 0, 1))).normalized() * length
	jaw = bones.new(prefix + "Jaw")
	jaw.parent = head
	jaw.head = inv @ JAW_AT
	jaw.tail = inv @ (JAW_AT + Vector((0, -0.18, -0.03)))
	names = {"head": head.name, "neck": neck.name, "jaw": jaw.name}
	bpy.ops.object.mode_set(mode="OBJECT")
	jaw_group = body.vertex_groups.new(name=names["jaw"]).index
	head_group, neck_group = body.vertex_groups[names["head"]].index, body.vertex_groups[names["neck"]].index
	extra_group = body.vertex_groups["Bone_083"].index

	# ----- the mouth
	bm = bmesh.new()
	bm.from_mesh(body.data)
	bm.transform(body.matrix_world)
	deform, uv = bm.verts.layers.deform.active, bm.loops.layers.uv.active
	lip = lambda x: LIP_Z - LIP_CURVE * x * x
	for v in bm.verts:
		v.co.z -= lip(v.co.x)
	face = [f for f in bm.faces if all(abs(v.co.x) < 0.16 and v.co.y < -0.10 and abs(v.co.z) < 0.09 for v in f.verts)]
	geom = list({e for f in face for e in f.edges} | {v for f in face for v in f.verts}) + face
	cut = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(0, 0, 0), plane_no=(0, 0, 1), dist=1e-5)["geom_cut"]
	slit = [e for e in cut if isinstance(e, bmesh.types.BMEdge) and all(abs(v.co.x) <= LIP_HALF for v in e.verts) and max(v.co.y for v in e.verts) < -0.12]
	bmesh.ops.split_edges(bm, edges=slit)
	rim = {v for e in bm.edges if e.is_boundary for v in e.verts if abs(v.co.z) < 1e-4 and abs(v.co.x) <= LIP_HALF + 1e-4 and v.co.y < -0.12}
	middle = lambda v: sum(f.calc_center_median().z for f in v.link_faces) / len(v.link_faces)
	corners = sorted((v for v in rim if len([e for e in v.link_edges if e.is_boundary]) >= 2 and not any(
		(w.co - v.co).length < 1e-6 and w is not v for w in rim)), key=lambda v: v.co.x)
	upper = sorted((v for v in rim if v not in corners and middle(v) > 0), key=lambda v: v.co.x)
	lower = sorted((v for v in rim if v not in corners and middle(v) <= 0), key=lambda v: v.co.x)
	print("[meshy_prep] Firewing: mouth of %d + %d lip points, %d corners, %.3f..%.3f wide" % (len(upper), len(lower), len(corners),
		min(v.co.x for v in rim), max(v.co.x for v in rim)))
	lower_set = set(lower)

	# ----- weights: head and jaw
	def open_part(v):
		p = v.co
		if v in lower_set:
			return smooth(LIP_HALF + 0.004 - abs(p.x), 0.0, 0.035)
		if p.z > -1e-4 or p.z + lip(p.x) < 1.38:
			return 0.0
		beside = smooth(-p.z, 0.0, 0.05) if abs(p.x) > LIP_HALF - 0.02 else 1.0
		return beside * smooth(-p.y, 0.02, 0.13) * smooth(p.z + lip(p.x), 1.385, 1.43)
	for v in bm.verts:
		w = v[deform]
		total = sum(w.get(g, 0.0) for g in (head_group, neck_group, extra_group))
		if total <= 0:
			continue
		z = v.co.z + lip(v.co.x)
		h = max(smooth(z, 1.40, 1.48), smooth(-v.co.y, 0.05, 0.12) * smooth(z, 1.36, 1.40), smooth(abs(v.co.x), 0.09, 0.13) * smooth(z, 1.37, 1.41))
		j = h * open_part(v)
		for g in (head_group, neck_group, extra_group):
			if g in w:
				del w[g]
		for g, x in ((neck_group, 1 - h), (head_group, h - j), (jaw_group, j)):
			if x > 0.001:
				w[g] = total * x
	for v in bm.verts:
		v.co.z += lip(v.co.x)

	# ----- inside: a dark bag behind the lips, and teeth
	added = []
	def quad(verts, spot, towards):
		verts = [v for i, v in enumerate(verts) if v not in verts[:i]]
		f = bm.faces.new(verts)
		f.normal_update()
		if f.normal.dot(towards - f.calc_center_median()) < 0:
			f.normal_flip()
		for l in f.loops:
			l[uv].uv = spot
		f.smooth = False
		added.append(f)
	def vert(p, weights):
		v = bm.verts.new(p)
		for g, x in weights.items():
			v[deform][g] = x
		return v
	hollow = Vector((0, -0.17, LIP_Z))
	left, right = corners[0], corners[-1]
	def chain(points, up):
		outer = [left] + points + [right]
		inner = [vert((v.co.x * 0.8, -0.075, lip(v.co.x) + (0.03 if up else -0.035) * (1 - (v.co.x / LIP_HALF) ** 2)),
			{head_group: 1.0} if up else {jaw_group: 0.85, head_group: 0.15}) for v in outer]
		for a, b, c, d in zip(outer, outer[1:], inner[1:], inner):
			quad([a, b, c, d], patches[0], hollow)
		return inner
	top, bottom = chain(upper, True), chain(lower, False)
	for i in range(max(len(top), len(bottom)) - 1):  # the throat: a fan between the two rows
		a, b = top[min(i, len(top) - 1)], top[min(i + 1, len(top) - 1)]
		c, d = bottom[min(i + 1, len(bottom) - 1)], bottom[min(i, len(bottom) - 1)]
		quad([a, b, c, d], patches[0], hollow)
	def lip_y(points, x):
		p = [left] + points + [right]
		return float(np.interp(x, [v.co.x for v in p], [v.co.y for v in p]))
	for points, up, count in ((upper, True, 8), (lower, False, 7)):
		for i in range(count):
			x = (i - (count - 1) / 2) * 0.176 / (count - 1)
			fang = i in ((1, count - 2) if up else (0, count - 1))
			tall, wide = (0.036 if fang else 0.02), (0.010 if fang else 0.008)
			s = 1 if up else -1
			y, z = lip_y(points, x) + 0.014, lip(x) + s * 0.006
			w = {head_group: 1.0} if up else {jaw_group: 1.0}
			tip = vert((x, y + 0.002, z - s * tall), w)
			base = [vert((x + a * wide, y + b * wide, z), w) for a, b in ((-1, -0.7), (1, -0.7), (1, 0.9), (-1, 0.9))]
			centre = Vector((x, y, z - s * tall * 0.3))
			for a, b in zip(base, base[1:] + base[:1]):
				quad([a, b, tip], patches[1], centre)
				added[-1].normal_flip()
	bm.normal_update()
	bm.transform(body.matrix_world.inverted())
	bm.to_mesh(body.data)
	bm.free()
	body.data.update()
	return names["jaw"]
