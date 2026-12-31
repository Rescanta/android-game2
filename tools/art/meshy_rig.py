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

SNAKE_BONES = 36
ANACONDA_THICKNESS = 1.5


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


def _gaussian_smooth(pts, passes=4):
	"""Smooth a 3D polyline while keeping its endpoints pinned."""
	out = pts.copy()
	w = np.array([0.06, 0.24, 0.40, 0.24, 0.06])
	for _ in range(passes):
		pad = np.pad(out, ((2, 2), (0, 0)), mode="edge")
		sm = np.stack([np.convolve(pad[:, k], w, mode="valid") for k in range(out.shape[1])], axis=1)
		sm[0] = pts[0]
		sm[-1] = pts[-1]
		out = sm
	return out


def rig_anaconda(scene, obj):
	co = _coords(obj)
	# Head tip: the vertex furthest towards -Y (the head lies at the bottom of the picture); tail tip: the vertex
	# furthest from it along the surface.
	head_tip = int(np.argmin(co[:, 1]))
	g = _geodesic(obj, head_tip)
	tail_tip = int(np.argmax(np.where(np.isfinite(g), g, -1)))
	g = np.where(np.isfinite(g), g, 0.0)
	g_max = float(g.max())
	# Centre line: the mean of the vertices at the same geodesic distance along the surface, paired with each bin's
	# true geodesic distance so hairpin bends never mis-match vertices.
	bins = 220
	edges = np.linspace(0, g_max + 1e-6, bins + 1)
	idx = np.clip(np.digitize(g, edges) - 1, 0, bins - 1)
	centre_list, g_list = [], []
	for b in range(bins):
		m = idx == b
		if np.any(m):
			centre_list.append(co[m].mean(axis=0))
			g_list.append(float(g[m].mean()))
	centre = np.vstack([co[head_tip], np.array(centre_list), co[tail_tip]])
	g_bins = np.concatenate([[0.0], np.array(g_list), [g_max]])
	centre = _gaussian_smooth(centre, passes=6)
	# Resample centre line AND true geodesic distance evenly by arc length.
	seg = np.linalg.norm(np.diff(centre, axis=0), axis=1)
	s_raw = np.concatenate([[0.0], np.cumsum(seg)])
	length = float(s_raw[-1])
	n_line = 600
	s_line = np.linspace(0.0, length, n_line)
	line = np.stack([np.interp(s_line, s_raw, centre[:, k]) for k in range(3)], axis=1)
	line = _gaussian_smooth(line, passes=3)
	g_line = np.interp(s_line, s_raw, g_bins)
	tang = np.gradient(line, axis=0)
	tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
	# Build a twist-free horizontal/vertical frame along the centre line: side is horizontal perpendicular to tang,
	# up_v is orthogonal to both so the belly stays flat on Z=0 and never shears.
	world_up = np.array([0.0, 0.0, 1.0])
	side = np.cross(world_up, tang)
	side_len = np.linalg.norm(side, axis=1, keepdims=True)
	side = np.where(side_len > 1e-6, side / np.maximum(side_len, 1e-6), np.array([1.0, 0.0, 0.0]))
	up_v = np.cross(tang, side)
	# Project each vertex onto the continuous centre-line segment nearest it within its geodesic window.
	out = np.empty_like(co)
	for i, p in enumerate(co):
		near = np.nonzero(np.abs(g_line - g[i]) < 0.22)[0]
		if len(near) == 0:
			near = np.arange(n_line)
		d = np.linalg.norm(line[near] - p, axis=1)
		k = int(near[int(np.argmin(d))])
		# Refine continuously along the local tangent.
		off = p - line[k]
		da = float(off @ tang[k])
		a = float(np.clip(s_line[k] + da, 0.0, length))
		# Interpolate frame at continuous arc length a for silky-smooth straightening.
		fk = a / length * (n_line - 1)
		k0 = min(int(fk), n_line - 2)
		frac = fk - k0
		c_a = line[k0] * (1.0 - frac) + line[k0 + 1] * frac
		s_a = side[k0] * (1.0 - frac) + side[k0 + 1] * frac
		s_a /= np.linalg.norm(s_a) + 1e-9
		u_a = up_v[k0] * (1.0 - frac) + up_v[k0 + 1] * frac
		u_a /= np.linalg.norm(u_a) + 1e-9
		rel = p - c_a
		out[i] = (float(rel @ s_a), a, float(rel @ u_a))
	# Straight along +Y from the head (y = 0) to the tail; belly on z = 0; head forward = -Y.
	out[:, 1] -= out[:, 1].min()
	length = float(out[:, 1].max())
	# Re-centre each slice along X so Gaussian smoothing of tight coil bends never leaves lateral wobbles.
	n_slices = 120
	slice_y = np.linspace(0.0, length, n_slices)
	slice_x = np.zeros(n_slices)
	half_win = length / n_slices * 1.5
	for s_i, sy in enumerate(slice_y):
		m = np.abs(out[:, 1] - sy) <= half_win
		if np.any(m):
			slice_x[s_i] = 0.5 * (float(out[m, 0].min()) + float(out[m, 0].max()))
	slice_x = _gaussian_smooth(slice_x[:, None], passes=3)[:, 0]
	out[:, 0] -= np.interp(out[:, 1], slice_y, slice_x)
	out[:, 2] -= out[:, 2].min()
	# Thicken the cross-section (width & height) while keeping length and belly-on-ground untouched.
	out[:, 0] *= ANACONDA_THICKNESS
	out[:, 2] *= ANACONDA_THICKNESS
	_set_coords(obj, out)
	mid_z = float(np.median(out[:, 2]))
	# Denser bones near the head/neck (power 1.25) so rearing S-curves bend smoothly without kinks.
	n = SNAKE_BONES
	u = np.linspace(0.0, 1.0, n)
	ys = length * (u ** 1.2)
	bones, weights = [], {}
	y = out[:, 1]
	for k in range(n):
		name = "B%02d" % k
		tail = ys[k + 1] if k + 1 < n else ys[k] + (ys[-1] - ys[-2])
		bones.append((name, (0, float(ys[k]), mid_z), (0, float(tail), mid_z), "B%02d" % (k - 1) if k else None))
		# Smooth Hermite (3t^2 - 2t^3) weight falloff to neighbouring bones for crease-free bending.
		w = np.zeros(len(y))
		if k > 0:
			span_l = max(ys[k] - ys[k - 1], 1e-6)
			m_l = (y >= ys[k - 1]) & (y <= ys[k])
			t_l = (y[m_l] - ys[k - 1]) / span_l
			w[m_l] = t_l * t_l * (3.0 - 2.0 * t_l)
		else:
			w[y <= ys[0]] = 1.0
		if k < n - 1:
			span_r = max(ys[k + 1] - ys[k], 1e-6)
			m_r = (y > ys[k]) & (y <= ys[k + 1])
			t_r = 1.0 - (y[m_r] - ys[k]) / span_r
			w[m_r] = t_r * t_r * (3.0 - 2.0 * t_r)
		else:
			w[y >= ys[-1]] = 1.0
		weights[name] = w
	bones[0] = ("Root", bones[0][1], bones[0][2], None)
	weights["Root"] = weights.pop("B00")
	bones[1] = (bones[1][0], bones[1][1], bones[1][2], "Root")
	bones.append(("Front", (0, -0.3, mid_z), (0, -0.4, mid_z), "Root"))
	log("anaconda: straightened, %.2f m long (coiled in %.2f m), %d bones, head tip %d tail tip %d"
		% (length, float(np.ptp(co[:, 1])), n, head_tip, tail_tip))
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
