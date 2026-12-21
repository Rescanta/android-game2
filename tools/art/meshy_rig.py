"""Blender (headless, called by meshy_prep.py): give a static Meshy model (no skeleton, no clips) a simple
skeleton made from code, so the game can pose it (tools/build-models.sh imports it like the rigged models).

The models come from Meshy front = -Y, up = +Z, centred on the origin. Every rig gets:
  Root  - at the feet / belly, the parent of everything (weights where nothing else moves)
  Front - a bone with no weights a little in front of Root: the game turns the model so Root -> Front is the
          actor's forward (AMeshyEnemy / MeshyRig::Yaw).
Per model (by file name):
  Slime    - Top: the upper half (weights rising with height) so the blob can lean and wobble.
  Mosquito - Head, Abdomen, WingL / WingR (the two wings found by fitting a plane through the high, thin wing
             points of each side), so the wings can beat.
  Anaconda - the coiled snake is STRAIGHTENED along its centre line (found from the distance along the surface
             from the head tip) and given a chain of bones head -> tail (B00 = head ... B23), so the game can lay
             it along the path the head took.
  Sentinel - the walking tree: Hips, LegL / LegR (the two crossed trunks below the fork), Trunk, Crown,
             BranchL / BranchR (the big side branches) for a stiff stride and a smash with the crown.
"""
import heapq
import math

import bpy
import numpy as np
from mathutils import Vector

SNAKE_BONES = 24


def log(msg):
	print("[meshy_rig] " + msg)


def _mesh_object(scene):
	meshes = [o for o in scene.objects if o.type == "MESH"]
	if len(meshes) != 1:
		raise SystemExit("[meshy_rig] expected one mesh, got %d" % len(meshes))
	return meshes[0]


def _apply_transform(obj):
	obj.data.transform(obj.matrix_world)
	obj.matrix_world.identity()


def _coords(obj):
	co = np.empty(len(obj.data.vertices) * 3)
	obj.data.vertices.foreach_get("co", co)
	return co.reshape(-1, 3)


def _set_coords(obj, co):
	obj.data.vertices.foreach_set("co", co.reshape(-1))
	obj.data.update()


def _smooth(a, b, x):
	t = np.clip((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3.0 - 2.0 * t)


def _build(scene, mesh_obj, bones, weights):
	"""bones: list of (name, head, tail, parent). weights: {name: array per vertex} (normalised here)."""
	arm_data = bpy.data.armatures.new("Armature")
	arm = bpy.data.objects.new("Armature", arm_data)
	scene.collection.objects.link(arm)
	bpy.context.view_layer.objects.active = arm
	bpy.ops.object.mode_set(mode="EDIT")
	made = {}
	for name, head, tail, parent in bones:
		b = arm_data.edit_bones.new(name)
		b.head = Vector(head)
		b.tail = Vector(tail)
		if parent:
			b.parent = made[parent]
		made[name] = b
	bpy.ops.object.mode_set(mode="OBJECT")
	n = len(mesh_obj.data.vertices)
	total = np.zeros(n)
	for w in weights.values():
		total += w
	missing = total < 1e-6
	total[missing] = 1.0
	if "Root" not in weights:
		weights = dict(weights, Root=np.zeros(n))
	for name, w in weights.items():
		w = w / total
		if name == "Root":
			w = np.where(missing & (w <= 0), 1.0, w)
		vg = mesh_obj.vertex_groups.new(name=name)
		for i in np.nonzero(w > 1e-3)[0]:
			vg.add([int(i)], float(w[i]), "REPLACE")
	mesh_obj.parent = arm
	mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
	mod.object = arm
	return arm


# ------------------------------------------------------------------ slime

def rig_slime(scene, obj):
	co = _coords(obj)
	co[:, 2] -= co[:, 2].min()  # sits on the ground
	_set_coords(obj, co)
	h = co[:, 2].max()
	top = _smooth(0.2 * h, 0.75 * h, co[:, 2])
	bones = [
		("Root", (0, 0, 0), (0, 0, 0.35 * h), None),
		("Top", (0, 0, 0.35 * h), (0, 0, h), "Root"),
		("Front", (0, -0.5, 0.1), (0, -0.6, 0.1), "Root"),
	]
	return _build(scene, obj, bones, {"Root": 1.0 - top, "Top": top})


# ------------------------------------------------------------------ mosquito

def _wing_weights(obj, co, side):
	"""Weight (0..1) of each vertex on the wing of one side (+1 = +X): a thin blade sweeping up and back from the top
	of the thorax. Grown over the mesh's edges from the points high up on that side (only the wing reaches there),
	never into the thorax or the middle of the body (|x| < 4.5 cm) or below the top of the thorax, so the legs and abdomen stay put."""
	x, y, z = co[:, 0] * side, co[:, 1], co[:, 2]
	# The thorax (an ellipsoid round the body's middle) is never wing.
	thorax = np.sqrt((x / 0.1) ** 2 + ((y - 0.02) / 0.2) ** 2 + ((z - 0.15) / 0.17) ** 2)
	allowed = (x > 0.045) & (z > 0.13) & (y > -0.02) & (thorax > 1.0)
	adj = [[] for _ in range(len(co))]
	for e in obj.data.edges:
		a, b = e.vertices
		adj[a].append(b)
		adj[b].append(a)
	seed = list(np.nonzero((z > 0.42) & (x > 0.04))[0])
	wing = np.zeros(len(co), bool)
	wing[seed] = True
	while seed:
		i = seed.pop()
		for j in adj[i]:
			if not wing[j] and allowed[j]:
				wing[j] = True
				seed.append(j)
	pts = co[wing]
	# Root: the wing point nearest the body's middle; tip: the one furthest from the root.
	root = pts[int(np.argmin(np.abs(pts[:, 0])))]
	tip = pts[int(np.argmax(np.linalg.norm(pts - root, axis=1)))]
	# Soft at the root so the blade bends off the thorax instead of tearing.
	w = np.where(wing, _smooth(1.0, 1.35, thorax), 0.0)
	log("mosquito wing %+d: root %s tip %s, %d vertices" % (side, np.round(root, 3), np.round(tip, 3), int(wing.sum())))
	return w, root, tip


def rig_mosquito(scene, obj):
	co = _coords(obj)
	wl, root_l, tip_l = _wing_weights(obj, co, -1)
	wr, root_r, tip_r = _wing_weights(obj, co, 1)
	x, y, z = co[:, 0], co[:, 1], co[:, 2]
	body = 1.0 - np.clip(wl + wr, 0, 1)
	# Head (and proboscis) in front of the thorax; abdomen behind it, hanging down at the back.
	head = body * _smooth(-0.12, -0.2, y) * (np.abs(x) < 0.12)
	abdomen = body * _smooth(0.12, 0.22, y) * (np.abs(x) < 0.13) * (z < 0.2)
	root = body - head - abdomen
	thorax = Vector((0, 0.02, 0.1))
	bones = [
		("Root", (0, 0.02, -0.1), tuple(thorax), None),
		("Head", (0, -0.15, 0.1), (0, -0.35, 0.05), "Root"),
		("Abdomen", (0, 0.15, 0.05), (0, 0.8, -0.3), "Root"),
		("WingL", tuple(root_l), tuple(tip_l), "Root"),
		("WingR", tuple(root_r), tuple(tip_r), "Root"),
		("Front", (0, -0.5, -0.1), (0, -0.6, -0.1), "Root"),
	]
	return _build(scene, obj, bones, {"Root": root, "Head": head, "Abdomen": abdomen, "WingL": wl, "WingR": wr})


# ------------------------------------------------------------------ anaconda

def _geodesic(obj, start):
	n = len(obj.data.vertices)
	co = _coords(obj)
	adj = [[] for _ in range(n)]
	for e in obj.data.edges:
		a, b = e.vertices
		d = float(np.linalg.norm(co[a] - co[b]))
		adj[a].append((b, d))
		adj[b].append((a, d))
	dist = np.full(n, np.inf)
	dist[start] = 0.0
	heap = [(0.0, start)]
	while heap:
		d, i = heapq.heappop(heap)
		if d > dist[i]:
			continue
		for j, w in adj[i]:
			nd = d + w
			if nd < dist[j]:
				dist[j] = nd
				heapq.heappush(heap, (nd, j))
	return dist


def _resample(points, count):
	seg = np.linalg.norm(np.diff(points, axis=0), axis=1)
	s = np.concatenate([[0], np.cumsum(seg)])
	t = np.linspace(0, s[-1], count)
	return np.stack([np.interp(t, s, points[:, k]) for k in range(3)], axis=1), s[-1]


def rig_anaconda(scene, obj):
	co = _coords(obj)
	# Head tip: the vertex furthest towards -Y (the head lies at the bottom of the picture); tail tip: the vertex
	# furthest from it along the surface.
	head_tip = int(np.argmin(co[:, 1]))
	g = _geodesic(obj, head_tip)
	tail_tip = int(np.argmax(np.where(np.isfinite(g), g, -1)))
	g = np.where(np.isfinite(g), g, 0.0)
	# Centre line: the mean of the vertices at the same distance along the surface, smoothed, then trimmed of the
	# few metres of noise at the ends and resampled evenly.
	bins = 160
	edges = np.linspace(0, g.max() + 1e-6, bins + 1)
	idx = np.clip(np.digitize(g, edges) - 1, 0, bins - 1)
	centre = np.array([co[idx == b].mean(axis=0) if np.any(idx == b) else [np.nan] * 3 for b in range(bins)])
	ok = ~np.isnan(centre[:, 0])
	centre = centre[ok]
	kernel = np.ones(7) / 7
	pad = np.pad(centre, ((3, 3), (0, 0)), mode="edge")
	centre = np.stack([np.convolve(pad[:, k], kernel, mode="valid") for k in range(3)], axis=1)
	centre = np.vstack([co[head_tip], centre, co[tail_tip]])
	line, length = _resample(centre, 400)
	s_line = np.linspace(0, length, len(line))
	tang = np.gradient(line, axis=0)
	tang[:, 2] = 0
	tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
	side = np.stack([-tang[:, 1], tang[:, 0], np.zeros(len(tang))], axis=1)
	# Each vertex: the nearest centre-line point among those about as far along the body as it is (so loops of the
	# coil lying next to each other don't swap vertices).
	g_line = np.interp(s_line, np.linspace(0, length, len(line)), np.linspace(0, g.max(), len(line)))
	out = np.empty_like(co)
	along = np.empty(len(co))
	for i, p in enumerate(co):
		near = np.nonzero(np.abs(g_line - g[i]) < 0.25)[0]
		if len(near) == 0:
			near = np.arange(len(line))
		d = np.linalg.norm(line[near] - p, axis=1)
		k = near[int(np.argmin(d))]
		off = p - line[k]
		a = s_line[k] + off @ tang[k]
		out[i] = (off @ side[k], a, off[2])
		along[i] = a
	# Straight along +Y from the head (y = 0) to the tail; belly on z = 0; head forward = -Y.
	out[:, 2] -= out[:, 2].min()
	out[:, 1] -= out[:, 1].min()
	_set_coords(obj, out)
	length = float(out[:, 1].max())
	mid_z = float(np.median(out[:, 2]))
	n = SNAKE_BONES
	ys = np.linspace(0, length, n)
	bones, weights = [], {}
	y = out[:, 1]
	for k in range(n):
		name = "B%02d" % k
		tail = ys[k + 1] if k + 1 < n else ys[k] + (ys[1] - ys[0])
		bones.append((name, (0, ys[k], mid_z), (0, tail, mid_z), "B%02d" % (k - 1) if k else None))
		# Linear between neighbouring bones.
		step = ys[1] - ys[0]
		w = np.clip(1.0 - np.abs(y - ys[k]) / step, 0.0, 1.0)
		if k == 0:
			w = np.where(y < ys[0], 1.0, w)
		if k == n - 1:
			w = np.where(y > ys[-1], 1.0, w)
		weights[name] = w
	bones[0] = ("Root", bones[0][1], bones[0][2], None)
	weights["Root"] = weights.pop("B00")
	bones[1] = (bones[1][0], bones[1][1], bones[1][2], "Root")
	bones.append(("Front", (0, -0.3, mid_z), (0, -0.4, mid_z), "Root"))
	log("anaconda: straightened, %.2f m long (coiled in %.2f m), head tip %d tail tip %d" % (length, float(np.ptp(co[:, 1])), head_tip, tail_tip))
	return _build(scene, obj, bones, weights)


# ------------------------------------------------------------------ walking tree

def rig_sentinel(scene, obj):
	co = _coords(obj)
	co[:, 2] -= co[:, 2].min()
	_set_coords(obj, co)
	x, z = co[:, 0], co[:, 2]
	h = z.max()
	hip_z = 0.45 * h   # where the two crossed trunks meet
	crown_z = 0.72 * h
	split_x = -0.03
	legs = 1.0 - _smooth(hip_z - 0.12 * h, hip_z + 0.02 * h, z)
	left = _smooth(split_x + 0.05, split_x - 0.05, x)
	leg_l, leg_r = legs * left, legs * (1 - left)
	above = 1.0 - legs
	crown = above * _smooth(crown_z - 0.05 * h, crown_z + 0.08 * h, z)
	side = _smooth(0.28, 0.45, np.abs(x)) * _smooth(0.55 * h, 0.62 * h, z)
	branch_l = crown * side * (x < 0)
	branch_r = crown * side * (x > 0)
	crown = crown - branch_l - branch_r
	trunk = above - crown - branch_l - branch_r
	foot_l = co[(z < 0.08 * h) & (x < split_x)].mean(axis=0)
	foot_r = co[(z < 0.08 * h) & (x > split_x)].mean(axis=0)
	bones = [
		("Root", (0, 0, 0), (0, 0, 0.2 * h), None),
		("Hips", (split_x, 0, hip_z), (split_x, 0, hip_z + 0.1 * h), "Root"),
		("LegL", (split_x, 0, hip_z), (float(foot_l[0]), 0, 0.03 * h), "Hips"),
		("LegR", (split_x, 0, hip_z), (float(foot_r[0]), 0, 0.03 * h), "Hips"),
		("Trunk", (split_x, 0, hip_z + 0.1 * h), (0, 0, crown_z), "Hips"),
		("Crown", (0, 0, crown_z), (0, 0, h), "Trunk"),
		("BranchL", (-0.2, 0, crown_z), (-0.8, 0, 0.8 * h), "Trunk"),
		("BranchR", (0.2, 0, crown_z), (0.8, 0, 0.8 * h), "Trunk"),
		("Front", (0, -0.5, 0.1), (0, -0.6, 0.1), "Root"),
	]
	log("sentinel: %.2f m tall, hips at %.2f m, feet at x %.2f / %.2f" % (h, hip_z, foot_l[0], foot_r[0]))
	return _build(scene, obj, bones, {"LegL": leg_l, "LegR": leg_r, "Trunk": trunk, "Crown": crown,
		"BranchL": branch_l, "BranchR": branch_r, "Root": np.zeros(len(co))})


RIGS = {"Slime": rig_slime, "Mosquito": rig_mosquito, "Anaconda": rig_anaconda, "Sentinel": rig_sentinel}


def rig(model, scene):
	"""Rig the scene's one static mesh for MODEL; returns the new armature object."""
	if model not in RIGS:
		raise SystemExit("[meshy_rig] no rig for static model %s (known: %s)" % (model, ", ".join(sorted(RIGS))))
	obj = _mesh_object(scene)
	_apply_transform(obj)
	arm = RIGS[model](scene, obj)
	log("%s: %d bones" % (model, len(arm.data.bones)))
	return arm
