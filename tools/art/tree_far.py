"""The Lake's trees outside the fog as seen from far away: real 3D models of at most MAX_TRIS triangles, each made from its own full
model, so it stays the same tree (user's wish: no tree there turns into a flat picture). Seeded, system Python (numpy + Pillow).
Reads SourceArt/Generated/Meshes/SM_QT_*.gltf (thirdparty_trees.py) and OldTree/Meshes/SM_OldTree.gltf (old_tree.py), writes
- Meshes/SM_TreeFar_<n>.gltf: slot 0 bark, 1 leaves; <n> = the tree's picture number (FTreeImpostorRules::PictureFor),
- Textures/T_FarPine.png (the hem of a skirt), T_FarLeaves.png, T_FarBlossom.png, T_FarOldLeaves.png: a whole bunch of the tree's own leaves in one picture.
A pine's branches become jagged skirts, as wide on every side as its own; the other trees' leaves are gathered into bunches of two crossed pictures.
Run by tools/build-tree-far.sh and build-tree-views.sh.
"""
import base64
import json
import os

import numpy as np
from PIL import Image

import thirdparty_trees as tt

MAX_TRIS = 100
GEN = tt.OUT
TREES = ["SM_QT_Pine_%d" % i for i in range(1, 6)] + ["SM_QT_Tree_%d" % i for i in range(1, 6)] \
	+ ["SM_QT_TwistedTree_%d" % i for i in range(1, 6)] + ["SM_OldTree"]


def read(path):
	g = json.load(open(path))
	blob = base64.b64decode(g["buffers"][0]["uri"].split(",", 1)[1])
	return [[tt.accessor(g, blob, i).astype(np.float64) for i in (p["attributes"]["POSITION"], p["attributes"]["NORMAL"], p["attributes"]["TEXCOORD_0"])]
		+ [tt.accessor(g, blob, p["indices"]).reshape(-1, 3).astype(int)] for p in g["meshes"][0]["primitives"]]


def pieces(pos, tris, weld=True):
	"""Vertex numbers of each connected piece, the biggest first."""
	w = np.unique(np.round(pos, 4), axis=0, return_inverse=True)[1].ravel() if weld else np.arange(len(pos))
	up = list(range(w.max() + 1))

	def root(x):
		while up[x] != x:
			up[x] = up[up[x]]
			x = up[x]
		return x
	for a, b, c in w[tris]:
		up[root(b)] = root(a)
		up[root(c)] = root(a)
	r = np.array([root(x) for x in w])
	return sorted((np.flatnonzero(r == k) for k in np.unique(r)), key=lambda v: -len(v))


def unit(v):
	return v / max(np.linalg.norm(v), 1e-9)


class Part:
	def __init__(self):
		self.p, self.n, self.t, self.i = [], [], [], []

	def poly(self, corners, normals, uvs):
		"""A triangle or a four-cornered piece, its front on the side its normals point to."""
		q, m = [np.asarray(c, float) for c in corners], np.mean(normals, 0)
		tris = [(0, 1, 2)] if len(q) == 3 else [(0, 1, 2), (0, 2, 3)]
		if sum(np.cross(q[b] - q[a], q[c] - q[a]) for a, b, c in tris).dot(m) < 0:
			tris = [(a, c, b) for a, b, c in tris]
		at = len(self.p)
		self.p += q
		self.n += [unit(n) for n in normals]
		self.t += uvs
		self.i += [tuple(at + k for k in t) for t in tris]

	def tube(self, points, radii, sides, uv_metres=2.5):
		"""Around the points; radius 0 = a tip."""
		points, rings, along = [np.asarray(p, float) for p in points], [], 0.0
		for k, p in enumerate(points):
			d = unit(points[min(k + 1, len(points) - 1)] - points[max(k - 1, 0)])
			x = unit(np.cross(d, [0.31, 0.05, 1.0]))
			y = np.cross(d, x)
			rings.append([(p + radii[k] * v, v) for v in (np.cos(a) * x + np.sin(a) * y for a in np.arange(sides + 1) * 2 * np.pi / sides)])
		for k in range(len(points) - 1):
			end = along + np.linalg.norm(points[k + 1] - points[k]) / uv_metres
			for s in range(sides):
				c = [rings[k][s], rings[k][s + 1], rings[k + 1][s + 1], rings[k + 1][s]]
				uv = [(s / sides, along), ((s + 1) / sides, along), ((s + 1) / sides, end), (s / sides, end)]
				n = 3 if radii[k + 1] == 0 else 4
				self.poly([e[0] for e in c[:n]], [e[1] for e in c[:n]], uv[:n])
			along = end

	def done(self):
		return np.array(self.p), np.array(self.n), np.array(self.t, float), np.array(self.i)


def trunk(bark, part, body, heights, sides=4):
	"""The trunk's middle and thickness at these heights, followed upwards step by step, drawn as a tube ending in a tip."""
	pos = bark[0][body]
	foot = pos[pos[:, 1] < pos[:, 1].min() + 0.5]
	mid, r, y = np.median(foot, 0), 0.0, pos[:, 1].min()
	r = np.percentile(np.linalg.norm((foot - mid)[:, [0, 2]], axis=1), 50)
	path, drift = [(y, mid, r)], np.zeros(3)
	while y < max(heights):
		y += 0.2
		guess = mid + drift
		near = pos[(np.abs(pos[:, 1] - y) < 0.3) & (np.linalg.norm((pos - guess)[:, [0, 2]], axis=1) < r * 1.45 + 0.1)]
		if len(near) >= 3:  # (else: a gap between two rings of the model: straight on)
			new = 0.6 * near.mean(0) + 0.4 * guess
			drift = 0.6 * drift + 0.4 * (new - mid)
			r = min(r, 0.7 * r + 0.3 * np.percentile(np.linalg.norm((near - near.mean(0))[:, [0, 2]], axis=1), 60))
			mid = new
		else:
			mid = guess
		path.append((y, mid, r))
	ys = [q[0] for q in path]
	points, radii = [], []
	for h in [ys[0]] + list(heights[1:]):
		points.append(np.array([np.interp(h, ys, [q[1][0] for q in path]), h, np.interp(h, ys, [q[1][2] for q in path])]))
		radii.append(np.interp(h, ys, [q[2] for q in path]) * 1.12)
	radii[-1] = 0.0
	part.tube(points, radii, sides)
	return points


def limb(pos, axis):
	"""A side branch: from its end near the trunk to its other end, and how thick it starts."""
	d = np.linalg.norm(pos[:, [0, 2]] - axis(pos[:, 1]), axis=1)
	a, b = pos[d <= np.percentile(d, 12)].mean(0), pos[d >= np.percentile(d, 97)].mean(0)
	return a, b, np.percentile(np.linalg.norm(pos[d <= np.percentile(d, 12)] - a, axis=1), 60)


def pine(bark, leaves, tiers=9):
	b, l = Part(), Part()
	parts = pieces(bark[0], bark[3])
	top = leaves[0][:, 1].max()
	low = np.percentile(leaves[0][:, 1], 4)
	points = trunk(bark, b, parts[0], [0.15, low * 0.5, low + 0.45 * (top - low)])
	pts = np.array(points)
	axis = lambda y: np.stack([np.interp(y, pts[:, 1], pts[:, 0]), np.interp(y, pts[:, 1], pts[:, 2])], -1)
	twigs = [limb(bark[0][p], axis) for p in parts[1:]]
	twigs = sorted((t for t in twigs if t[0][1] < low + 0.3), key=lambda t: -np.linalg.norm(t[1] - t[0]))[:8]
	for a, e, r in twigs:  # dead twigs under the crown: one upright triangle each
		n = unit(np.cross(e - a, [0, 1, 0]))
		b.poly([a - [0, max(r, 0.05), 0], a + [0, max(r, 0.05), 0], e], [n, n, n], [(0, 0), (0.2, 0), (0.1, 0.5)])
	# The branches: skirts one above the other, each as wide and as low on every side as the real branches there.
	left = MAX_TRIS - len(b.i)
	P = leaves[0]
	reach = np.linalg.norm(P[:, [0, 2]] - axis(P[:, 1]), axis=1)
	angle = np.arctan2(P[:, 2] - axis(P[:, 1])[:, 1], P[:, 0] - axis(P[:, 1])[:, 0])
	base = np.percentile(P[:, 1], 3)
	step = (top - base) / (tiers + 0.35)
	for k in range(tiers):
		sides = left // tiers + (k < left % tiers)
		y = base + k * step
		turn = k * 2.4
		ring = []
		for q in range(sides):
			a = turn + 2 * np.pi * q / sides
			off = np.abs((angle - a + np.pi) % (2 * np.pi) - np.pi)
			near = reach[(np.abs(P[:, 1] - y - 0.2 * step) < 0.7 * step) & (off < 2 * np.pi / sides)]
			far = np.percentile(near, 96) if len(near) > 3 else 0.12 * (top - y) + 0.15
			ring.append((a, far * (1.12 if q % 2 else 0.9)))
		mean = np.mean([f for _, f in ring])
		tip = min(y + max(1.75 * step, 0.62 * mean), top)
		if k == tiers - 1:
			tip = top
		c = axis(np.array([tip]))[0]
		ring = [(np.array([c[0] + f * np.cos(a), y + 0.25 * (mean - f), c[1] + f * np.sin(a)]), np.array([np.cos(a), 1.0, np.sin(a)])) for a, f in ring]
		for q in range(sides):
			(e, n), (g, m) = ring[q], ring[(q + 1) % sides]
			l.poly([[c[0], tip, c[1]], e, g], [n + m, n, m], [(0.5, 0.0), (0.0, 1.0), (1.0, 1.0)])
	return b, l


def crown(bark, leaves, rng, limbs=5, bunches=16):
	b, l = Part(), Part()
	parts = pieces(bark[0], bark[3])
	body = bark[0][parts[0]]
	P, N = leaves[0], leaves[1]
	high = body[:, 1].max()
	fork = min(np.percentile(P[:, 1], 25), high * 0.6)
	points = trunk(bark, b, parts[0], [0.15, fork * 0.5, fork, min(high, np.percentile(P[:, 1], 90)) - 0.2])
	pts = np.array(points)
	axis = lambda y: np.stack([np.interp(y, pts[:, 1], pts[:, 0]), np.interp(y, pts[:, 1], pts[:, 2])], -1)
	arms = [limb(bark[0][p], axis) for p in parts[1:] if len(p) > 6]
	arms = sorted(arms, key=lambda a: -np.linalg.norm(a[1] - a[0]) * (a[2] + 0.05))[:limbs]
	for a, e, r in arms:
		b.tube([a, e], [max(r * 1.2, 0.08), 0.0], 3)
	bunches = min(bunches, (MAX_TRIS - len(b.i)) // 4)
	# Bunches of leaves that lie together (k-means, begun far apart).
	C = [P[rng.integers(len(P))]]
	while len(C) < bunches:
		C.append(P[np.argmax(np.min([((P - c) ** 2).sum(1) for c in C], 0))])
	C = np.array(C)
	for _ in range(40):
		who = np.argmin(((P[:, None] - C[None]) ** 2).sum(2), 1)
		C = np.array([P[who == k].mean(0) if (who == k).any() else C[k] for k in range(bunches)])
	mid = P.mean(0)
	for k in range(bunches):
		Q = P[who == k]
		if len(Q) < 3:
			continue
		ax = np.linalg.eigh(np.cov((Q - C[k]).T) + np.eye(3) * 1e-6)[1][:, ::-1].T  # its long, middle and short side
		far = [np.percentile(np.abs((Q - C[k]) @ a), 95) * 1.12 + 0.08 for a in ax]
		for x, y in ((0, 1), (0, 2)):
			hx, hy = far[x], max(far[y], 0.72 * far[x])
			c = [C[k] + i * hx * ax[x] + j * hy * ax[y] for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
			# Lit like the round bunch it stands for, on its side of the crown: the side away from the sun is dark, as on the full tree.
			own = 0.45 * unit(rng.normal(size=3))  # (no two cards quite alike: light and dark mixed, as among the real leaves)
			n = [unit(N[who == k].mean(0)) * 0.35 + 0.6 * unit(e - C[k]) + 0.55 * unit(C[k] - mid) + [0, 0.12, 0] + own for e in c]
			l.poly(c, n, [(0, 0), (1, 0), (1, 1), (0, 1)])
	return b, l


def bunch_picture(src, dst, rng, count, share, size=512):
	"""Many of the tree's own leaf pictures in one, filling a round-cornered square; two of five in the shade, as many cards
	of the full trees are (their light changes from leaf to leaf, a bunch has only one)."""
	leaf = Image.open(src).convert("RGBA")
	a = np.asarray(leaf, np.float32)
	mean = a[a[..., 3] > 128][:, :3].mean(0)
	big = size * 2
	out = np.zeros((big, big, 4), np.float32)
	out[..., :3] = mean
	for k in range(count):
		s = int(big * share * rng.uniform(0.85, 1.15))
		one = np.asarray(leaf.resize((s, s), Image.LANCZOS).rotate(rng.uniform(0, 360), Image.BICUBIC), np.float32)
		reach = (1 - share * 1.0) / 2 * np.sqrt((k + 0.5) / count)
		t = k * 2.39996
		stretch = min(1 / max(abs(np.cos(t)), abs(np.sin(t))), 1.22)
		x, y = (int(big / 2 + big * reach * stretch * f(t) - s / 2) for f in (np.cos, np.sin))
		x, y = np.clip([x, y], 2, big - s - 2)
		on = one[..., 3] > 128
		out[y:y + s, x:x + s][on] = np.append(np.clip(mean * (rng.uniform(0.22, 0.4) if rng.random() < 0.4 else rng.uniform(0.88, 1.1)), 0, 255), 255)
	Image.fromarray(out.astype(np.uint8), "RGBA").resize((size, size), Image.BOX).save(dst)


def skirt_picture(src, dst, rng, size=256):
	"""A pine's skirt: the colour of its needles, darker under the skirt above, its hem cut into twigs."""
	a = np.asarray(Image.open(src).convert("RGBA"), np.float32)
	mean = a[a[..., 3] > 128][:, :3].mean(0)
	x = np.arange(size) / size
	hem = np.full(size, 0.72)
	for k in range(9):  # overlapping round-ended twigs, the middle ones longer; both edges meet the next picture
		at, long, wide = (k + 0.5) / 9 + rng.uniform(-0.02, 0.02), rng.uniform(0.84, 0.99), rng.uniform(0.05, 0.075)
		hem = np.maximum(hem, 0.72 + (long - 0.72) * np.sqrt(np.clip(1 - ((x - at) / wide) ** 2, 0, 1)))
	y = (np.arange(size)[:, None] + 0.5) / size
	out = np.zeros((size, size, 4), np.float32)
	out[..., :3] = mean * np.clip(0.62 + 0.6 * y, 0, 1.12)[..., None]
	out[..., 3] = np.where(y < hem[None], 255, 0)
	Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGBA").save(dst)


def main():
	rng = np.random.default_rng(11)
	tex = os.path.join(GEN, "Textures")
	bunch_picture(os.path.join(tex, "T_QT_Leaves.png"), os.path.join(tex, "T_FarLeaves.png"), rng, 60, 0.3)
	bunch_picture(os.path.join(tex, "T_QT_LeavesTwisted.png"), os.path.join(tex, "T_FarBlossom.png"), rng, 60, 0.3)
	bunch_picture(os.path.join(GEN, "OldTree", "Textures", "T_OldLeaves.png"), os.path.join(tex, "T_FarOldLeaves.png"), rng, 60, 0.3)
	skirt_picture(os.path.join(tex, "T_QT_Pine.png"), os.path.join(tex, "T_FarPine.png"), rng)
	for n, name in enumerate(TREES):
		folder = os.path.join(GEN, "OldTree", "Meshes") if name == "SM_OldTree" else os.path.join(GEN, "Meshes")
		bark, leaves = read(os.path.join(folder, name + ".gltf"))
		b, l = pine(bark, leaves) if "Pine" in name else crown(bark, leaves, rng)
		tris = len(b.i) + len(l.i)
		assert 80 <= tris <= MAX_TRIS, (name, tris)
		tt.write_mesh("SM_TreeFar_%d" % n, [b.done(), l.done()])
		print("tree_far: %s %d triangles (bark %d, leaves %d)" % (name, tris, len(b.i), len(l.i)))


if __name__ == "__main__":
	main()
