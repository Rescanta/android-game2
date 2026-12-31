"""The bare, dead trees of the Lake's fog (user's wish: simpler than the old ones, no leaves, scary): crooked trunks on claw-like roots,
branches like claws. Modelled from code, seeded; /Game/DeadTree (tools/build-dead-trees.sh).
  blender -b --factory-startup -P dead_trees.py -- OUT_DIR     -> OUT_DIR/SM_DeadTree_<n>.glb, _LOD1.glb and _LOD2.glb (further away: fewer, thicker branches,
                                                                  or they would be thinner than a pixel and flicker)
"""
import math
import os
import random
import sys

NUM = 5
TINT = (0.30, 0.26, 0.24)  # the photo bark, darker than on the living trees (import_dead_trees.py)
UP = (0.0, 0.0, 1.0)


def _add(a, b, k=1.0):
	return tuple(x + k * y for x, y in zip(a, b))


def _norm(a):
	n = math.sqrt(sum(x * x for x in a)) or 1.0
	return tuple(x / n for x in a)


def _cross(a, b):
	return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _tube(mesh, points, radii, sides):
	"""A tube along the points, the last one a sharp tip."""
	verts, faces, uvs = mesh
	base, along = len(verts), 0.0
	ref = None
	for i, (p, r) in enumerate(zip(points, radii)):
		d = _norm(_add(points[min(i + 1, len(points) - 1)], points[max(i - 1, 0)], -1.0))
		if ref is None:
			ref = (1.0, 0.0, 0.0) if abs(d[0]) < 0.8 else (0.0, 1.0, 0.0)
		side = _norm(_cross(d, ref))
		ref = _norm(_cross(side, d))
		along += math.dist(p, points[i - 1]) if i else 0.0
		if i == len(points) - 1:
			verts.append(p)
			break
		for s in range(sides):
			a = 2 * math.pi * s / sides
			verts.append(_add(_add(p, ref, r * math.cos(a)), side, r * math.sin(a)))
		mesh_v = along / 2.2
		uvs.append(mesh_v)
	rings = len(points) - 1
	tip_v = along / 2.2
	for i in range(rings):
		for s in range(sides):
			t = (s + 1) % sides
			u0, u1 = s / sides, (s + 1) / sides
			a, b = base + i * sides + s, base + i * sides + t
			va = uvs[len(uvs) - rings + i]
			if i == rings - 1:
				faces.append(((a, b, base + rings * sides), ((u0, va), (u1, va), ((u0 + u1) / 2, tip_v))))
			else:
				vb = uvs[len(uvs) - rings + i + 1]
				faces.append(((a, b, b + sides, a + sides), ((u0, va), (u1, va), (u1, vb), (u0, vb))))


def build(n, far=0):
	"""Tree n (0 .. NUM - 1), 8-10.5 m tall, foot at the origin: (vertices, [(corner indices, corner uvs)])."""
	rng = random.Random(4100 + n)
	mesh = ([], [], [])
	height = rng.uniform(8.0, 10.5)
	knots = 6
	lean = rng.uniform(0, 2 * math.pi)
	trunk, radii = [(0.0, 0.0, -0.5), (0.0, 0.0, 0.35)], [0.62, 0.33]
	for i in range(1, knots + 1):
		k = i / knots
		wobble = rng.uniform(0, 2 * math.pi)
		bend = 1.8 * k * k
		trunk.append((bend * math.cos(lean) + 0.6 * math.cos(wobble) * min(1, 2 * k), bend * math.sin(lean) + 0.6 * math.sin(wobble) * min(1, 2 * k), height * k))
		radii.append(0.29 * (1 - k) ** 0.9 + 0.04)
	if far == 2:
		_tube(mesh, [trunk[0], trunk[4], trunk[7]], [0.42, 0.26, 0.0], 3)
	elif far:
		keep = [0, 1, 3, 5, 7]
		_tube(mesh, [trunk[i] for i in keep], [radii[i] * 1.1 for i in keep], 4)
	else:
		_tube(mesh, trunk, radii, 6)
		for i in range(4):  # roots like claws
			a = lean + i * math.pi / 2 + rng.uniform(-0.4, 0.4)
			out = (math.cos(a), math.sin(a), 0.0)
			reach = rng.uniform(0.9, 1.4)
			_tube(mesh, [(0.0, 0.0, 0.55), _add((0, 0, 0.22), out, 0.5 * reach), _add((0, 0, -0.25), out, reach)], [0.24, 0.15, 0.0], 3)
	limbs = rng.randint(7, 8)
	spin = rng.uniform(0, 2 * math.pi)
	for i in range(limbs):
		k = 0.34 + 0.58 * i / (limbs - 1) + rng.uniform(-0.03, 0.03)
		at = 1 + min(k, 0.98) * knots
		j = int(at)
		start = _add(trunk[j], _add(trunk[min(j + 1, knots + 1)], trunk[j], -1.0), at - j)
		a = spin + i * 2.4 + rng.uniform(-0.35, 0.35)
		out = (math.cos(a), math.sin(a), 0.0)
		side = (-out[1], out[0], 0.0)
		length = (1 - 0.6 * k) * rng.uniform(4.0, 5.6)
		sway = rng.uniform(-0.25, 0.25)
		# Up and out, a sharp elbow, then the end hangs down (low ones) or reaches up (high ones): an arm with a claw.
		elbow = _add(_add(_add(start, out, 0.42 * length), UP, 0.3 * length), side, sway * length)
		wrist = _add(_add(_add(elbow, out, 0.36 * length), UP, rng.uniform(-0.1, 0.12) * length), side, -sway * length)
		tip = _add(_add(wrist, out, 0.2 * length), UP, (rng.uniform(-0.32, -0.15) if k < 0.7 else rng.uniform(0.1, 0.3)) * length)
		r = 0.15 * (1 - 0.55 * k)
		if far == 2:
			if i % 2 == 0:
				_tube(mesh, [start, _add(wrist, UP, 0.05 * length)], [r * 2.2, 0.0], 3)
			continue
		if far:
			if i % 4 != 3:
				_tube(mesh, [start, elbow, tip], [r * 1.5, r * 1.2, 0.0], 3)
			continue
		_tube(mesh, [start, elbow, wrist, tip], [r, r * 0.72, r * 0.45, 0.0], 3)
		for root, w in ((elbow, 0.40), (wrist, 0.30), (wrist, 0.26)):  # fingers
			b = rng.choice((-1, 1)) * rng.uniform(0.5, 1.1)
			d = _add(_add(_add((0, 0, 0), out, math.cos(b)), side, math.sin(b)), UP, rng.uniform(-0.5, 0.9))
			_tube(mesh, [root, _add(root, _norm(d), w * length)], [r * 0.45, 0.0], 3)
	return mesh[0], mesh[1]


def add_to_scene(n, name, far=0):
	"""The tree as a Blender object with an empty "Bark" material slot."""
	import bpy
	verts, faces = build(n, far)
	me = bpy.data.meshes.new(name)
	me.from_pydata(verts, [], [f[0] for f in faces])
	layer = me.uv_layers.new(name="UVMap")
	for poly, (_, uv) in zip(me.polygons, faces):
		poly.use_smooth = True
		for corner, c in zip(poly.loop_indices, uv):
			layer.data[corner].uv = c
	me.materials.append(bpy.data.materials.get("DeadBark") or bpy.data.materials.new("DeadBark"))
	ob = bpy.data.objects.new(name, me)
	bpy.context.scene.collection.objects.link(ob)
	return ob


def main(out_dir):
	import bpy
	os.makedirs(out_dir, exist_ok=True)
	for n in range(NUM):
		tris = []
		for far in range(3):
			bpy.ops.wm.read_factory_settings(use_empty=True)
			name = "SM_DeadTree_%d%s" % (n, "_LOD%d" % far if far else "")
			ob = add_to_scene(n, name, far)
			ob.select_set(True)
			tris.append(sum(len(p.vertices) - 2 for p in ob.data.polygons))
			bpy.ops.export_scene.gltf(filepath=os.path.join(out_dir, name + ".glb"), export_format="GLB", use_selection=True)
		print("[dead_trees] %d: %d triangles, further away %d, far away %d, %.1f m" % (n, *tris, ob.dimensions.z))


if __name__ == "__main__":
	main(sys.argv[sys.argv.index("--") + 1])
