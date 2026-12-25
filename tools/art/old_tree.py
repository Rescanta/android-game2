"""The OLD TREE: a big old broadleaf tree whose bark is the user's own photo (SourceArt/Reference/old_tree_bark.jpg).

Writes SourceArt/Generated/OldTree/:
- Textures/T_OldBark.png (1024 x 2048, seamless both ways): the photo as it is at the bottom (bare wood, lichen, moss),
  above it more of the same bark quilted together from the photo's plain parts, so the bare patch never repeats up the trunk.
- Textures/T_OldLeaves.png: a spray of leaves drawn in code (alpha-masked).
- Meshes/SM_OldTree.gltf: one mesh, slots 0 bark, 1 leaves. The trunk's ridges are real geometry (the photo's dark
  furrows pushed in), roots flare out at the ground.
- ../Textures/T_QT_Bark.png: the photo's plain bark as a square seamless tile, for EVERY other tree.
Seeded, system Python (numpy + Pillow). Run by tools/build-old-tree.sh.
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

import thirdparty_trees as tt

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
PHOTO = os.path.join(ROOT, "SourceArt", "Reference", "old_tree_bark.jpg")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "OldTree")
RNG = np.random.default_rng(77)
TW, TH = 1024, 2048

# ------------------------------------------------------------------ bark texture


def blur(a, r):
	return np.asarray(Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r)), np.float32) / 255


def load_photo():
	im = Image.open(PHOTO).convert("RGB")
	w, h = im.size
	im = im.crop((int(w * 0.035), 0, int(w * 0.975), h))  # no background at the trunk's edges
	im = im.resize((1184, round(1184 * im.size[1] / im.size[0])), Image.LANCZOS)
	a = np.asarray(im, np.float32) / 255
	# Even out the light over the photo (broad brightness only: colours and cracks stay).
	lum = a.mean(axis=2)
	pad = 200
	low = blur(np.pad(lum, pad, mode="reflect"), 110)[pad:-pad, pad:-pad]
	return np.clip(a * ((lum.mean() / low) ** 0.8)[..., None], 0, 1)


def cut(err):
	"""Cheapest top-to-bottom path through err (rows x overlap): the column per row."""
	cost = err.copy()
	for y in range(1, len(cost)):
		p = np.pad(cost[y - 1], 1, constant_values=1e9)
		cost[y] += np.minimum(np.minimum(p[:-2], p[1:-1]), p[2:])
	path = np.zeros(len(cost), int)
	path[-1] = int(cost[-1].argmin())
	for y in range(len(cost) - 2, -1, -1):
		lo = max(path[y + 1] - 1, 0)
		path[y] = lo + int(cost[y][lo:path[y + 1] + 2].argmin())
	return path


def side_mask(err, feather=3.0):
	"""0 on the old side (left) .. 1 on the new side (right) of the cheapest seam."""
	path = cut(err)
	return np.clip((np.arange(err.shape[1])[None, :] - path[:, None]) / feather + 0.5, 0, 1)


def paste(canvas, filled, patch, x, y, ov):
	"""Lay the patch at (x, y), wrapping; where its rim (ov wide) lies on finished bark the seam follows the cracks."""
	h, w = patch.shape[:2]
	ys, xs = np.ix_((y + np.arange(h)) % canvas.shape[0], (x + np.arange(w)) % canvas.shape[1])
	old, was = canvas[ys, xs], filled[ys, xs]
	err = ((old - patch) ** 2).sum(axis=2) * was + 1e-5
	m = np.ones((h, w), np.float32)
	if was[h // 2 - 40:h // 2 + 40, :ov].mean() > 0.9:
		m[:, :ov] = np.minimum(m[:, :ov], side_mask(err[:, :ov]))
	if was[h // 2 - 40:h // 2 + 40, -ov:].mean() > 0.9:
		m[:, -ov:] = np.minimum(m[:, -ov:], side_mask(err[:, ::-1][:, :ov])[:, ::-1])
	if was[:ov, ov:-ov].mean() > 0.9:
		m[:ov] = np.minimum(m[:ov], side_mask(err[:ov].T).T)
	if was[-ov:, ov:-ov].mean() > 0.9:
		m[-ov:] = np.minimum(m[-ov:], side_mask(err[::-1][:ov].T).T[::-1])
	m = np.maximum(m, 1 - was)[..., None]
	canvas[ys, xs] = old * (1 - m) + patch * m
	filled[ys, xs] = 1


def save_bark(canvas, path):
	"""Up to the game's palette: a little brighter and richer than the dull-day photo."""
	lum = canvas.mean(axis=2, keepdims=True)
	out = np.clip(lum + (canvas - lum) * 1.12, 0, 1) ** 0.86
	Image.fromarray((out * 255).astype(np.uint8)).save(path)


def make_plain_bark(n=1024):
	"""T_QT_Bark, the bark of all the other trees (one picture goes once round a trunk, ~2.6 m, and repeats up it): the
	photo's plain parts quilted into a square, seamless both ways, without the bare wood that would show as a pattern."""
	rng = np.random.default_rng(5)
	photo = load_photo()
	ph, pw = photo.shape[:2]
	good = photo[:int(ph * 0.80), int(pw * 0.15):int(pw * 0.60)]
	canvas, filled = np.zeros((n, n, 3), np.float32), np.zeros((n, n), np.float32)
	size, step, used = 352, n // 4, []
	for r in range(4):
		for c in range(4):
			y, x = r * step, c * step + (r % 2) * step // 2
			ys, xs = np.ix_((y + np.arange(size)) % n, (x + np.arange(size)) % n)
			old, was = canvas[ys, xs], filled[ys, xs]
			tried = []
			for _ in range(400):
				gx, gy = rng.integers(0, good.shape[1] - size + 1), rng.integers(0, good.shape[0] - size + 1)
				p = good[gy:gy + size, gx:gx + size]
				near = min((abs(gx - q[0]) / 60 + abs(gy - q[1]) / 60 for q in used), default=9)
				tried.append(((((old - p)[::4, ::4] ** 2).sum(axis=2) * was[::4, ::4]).sum() * (1 + 1.5 * max(0, 2 - near)), gx, gy, p))
			best = min(tried, key=lambda q: q[0])
			used = (used + [best[1:3]])[-6:]
			paste(canvas, filled, best[3], x, y, size - step)
	assert filled.min() > 0
	os.makedirs(os.path.join(ROOT, "SourceArt", "Generated", "Textures"), exist_ok=True)
	save_bark(canvas, os.path.join(ROOT, "SourceArt", "Generated", "Textures", "T_QT_Bark.png"))


def make_bark():
	photo = load_photo()
	ph, pw = photo.shape[:2]
	canvas = np.zeros((TH, TW, 3), np.float32)
	filled = np.zeros((TH, TW), np.float32)
	# The whole photo at the bottom, its right rim cut into its own left rim (wraps round the trunk).
	ov = pw - TW
	y0 = TH - ph
	canvas[y0:, :] = photo[:, :TW]
	filled[y0:, :] = 1
	rim = photo[:, TW:]
	m = side_mask(((rim - photo[:, :ov]) ** 2).sum(axis=2) + 1e-5)[..., None]
	canvas[y0:, :ov] = rim * (1 - m) + photo[:, :ov] * m
	# Above: patches of the plain bark (no bare wood), each picked to fit what is already there.
	good = photo[:int(ph * 0.80), int(pw * 0.15):int(pw * 0.60)]
	gh, gw = good.shape[:2]
	bw, bh, o = 352, 400, 96
	gap = TH - ph
	rows = math.ceil((gap + o) / (bh - o))
	cols = math.ceil(TW / (bw - o))
	used = []
	for r in range(rows):
		y = round(-o + r * (gap + 2 * o - bh) / (rows - 1))
		for c in range(cols):
			x = round(c * TW / cols) + (r % 2) * 128
			ys, xs = np.ix_((y + np.arange(bh)) % TH, (x + np.arange(bw)) % TW)
			old, was = canvas[ys, xs], filled[ys, xs]
			tried = []
			for _ in range(260):
				gx, gy = RNG.integers(0, gw - bw + 1), RNG.integers(0, gh - bh + 1)
				p = good[gy:gy + bh, gx:gx + bw]
				if RNG.random() < 0.5:
					p = p[:, ::-1]
				e = (((old - p)[::4, ::4] ** 2).sum(axis=2) * was[::4, ::4]).sum()
				near = min((abs(gx - q[0]) / 60 + abs(gy - q[1]) / 60 for q in used), default=9)
				tried.append((e * (1 + 1.5 * max(0, 2 - near)), gx, gy, p))  # not the same piece again and again
			best = min(tried, key=lambda q: q[0])
			used = (used + [best[1:3]])[-6:]
			paste(canvas, filled, best[3], x, y, o)
	assert filled.min() > 0
	# The bare wood runs out of the photo's top: close it with a ragged arch of bark hanging over it, shaded beneath.
	x0, x1, deep = int(pw * 0.575), int(pw * 0.83), 210
	sx = int(gw * 0.12)
	lid = good[90:90 + deep + 40, sx:sx + x1 - x0]
	t = np.linspace(-1, 1, x1 - x0)
	jag = np.interp(np.arange(x1 - x0), np.arange(0, x1 - x0 + 14, 14), RNG.uniform(-16, 16, len(np.arange(0, x1 - x0 + 14, 14))))
	edge = deep * np.abs(t) ** 1.7 + 38 + jag
	yy = np.arange(lid.shape[0])[:, None]
	m = np.clip((edge[None, :] - yy) / 2 + 0.5, 0, 1) * np.clip((1 - np.abs(t)) * 9, 0, 1)[None, :]
	m *= np.clip(yy / 30, 0, 1)
	shade = 1 - 0.6 * np.exp(-np.maximum(yy - edge[None, :], 0) / 13) * (1 - m) * np.clip((1 - np.abs(t)) * 6, 0, 1)[None, :] * np.clip(yy / 30, 0, 1)
	spot = canvas[y0:y0 + lid.shape[0], x0:x1]
	spot[:] = spot * shade[..., None] * (1 - m[..., None]) + lid * m[..., None]
	save_bark(canvas, os.path.join(OUT, "Textures", "T_OldBark.png"))
	# Depth for the geometry: dark furrows are deep, light ridges stand out (-1 .. 1).
	pad = 64
	g = np.pad(canvas.mean(axis=2), pad, mode="wrap")
	d = (blur(g, 9) - blur(g, 60))[pad:-pad, pad:-pad]
	return np.clip(d / (2.2 * d.std()), -1, 1)


# ------------------------------------------------------------------ leaves


def make_leaves(n=512, ss=4):
	N = n * ss
	im = Image.new("RGBA", (N, N), (62, 88, 30, 0))
	d = ImageDraw.Draw(im)

	def leaf(x, y, ang, ln, shade):
		"""Pointed oval with a light midrib, one half in slight shade."""
		base = np.array([72, 112, 34]) * shade + np.array([RNG.uniform(-6, 26), RNG.uniform(-6, 10), RNG.uniform(-6, 6)])
		ca, sa = math.cos(ang), math.sin(ang)
		t = np.linspace(0, 1, 18)
		wid = 0.30 * ln * np.sin(np.pi * t ** 0.8) ** 0.85
		bend = 0.10 * ln * RNG.uniform(-1, 1) * t ** 2
		pt = lambda u, v: (x + u * ca - v * sa, y + u * sa + v * ca)
		mid = [pt(a * ln, b) for a, b in zip(t, bend)]
		for sgn, k in ((1, 1.08), (-1, 0.84)):
			rim = [pt(a * ln, b + sgn * w) for a, b, w in zip(t, bend, wid)]
			c = tuple(int(v) for v in np.clip(base * k, 0, 255))
			d.polygon(mid + rim[::-1], fill=c + (255,))
			v = tuple(int(q) for q in np.clip(base * k * 1.16, 0, 255))
			for i in range(3, 15, 3):
				d.line([mid[i], pt(t[i + 2] * ln, bend[i + 2] + sgn * wid[i + 2] * 0.8)], fill=v + (255,), width=ss)
		c = tuple(int(v) for v in np.clip(base * 1.35 + 12, 0, 255))
		d.line(mid, fill=c + (255,), width=int(1.4 * ss))

	# Twig from the bottom middle with side twigs; the back leaves (darker) first.
	twigs = [((0.5, 1.0), (0.5, 0.12))]
	for k, h in enumerate((0.80, 0.66, 0.52, 0.38)):
		s = -1 if k % 2 else 1
		for s in (s, -s):
			hh = h + RNG.uniform(-0.04, 0.04)
			reach = 0.40 * (1.1 - abs(h - 0.6))
			twigs.append(((0.5, hh), (0.5 + s * reach, hh - RNG.uniform(0.10, 0.24))))
	for shade in (0.62, 0.85, 1.08):
		for (ax, ay), (bx, by) in twigs:
			d.line([(ax * N, ay * N), (bx * N, by * N)], fill=(74, 58, 38, 255), width=int(2.2 * ss))
			ang = math.atan2(by - ay, bx - ax)
			for t in np.linspace(0.2, 1.0, 8):
				if RNG.random() < 0.12:
					continue
				t = min(t + RNG.uniform(-0.08, 0.08), 1)
				a = ang + (RNG.choice((-1, 1)) * RNG.uniform(0.45, 1.15) if t < 0.95 else RNG.uniform(-0.3, 0.3))
				x, y = (ax + (bx - ax) * t) * N, (ay + (by - ay) * t) * N
				ln = N * RNG.uniform(0.095, 0.135)
				ex, ey = x + ln * math.cos(a), y + ln * math.sin(a)
				if min(ex, ey) > N * 0.02 and max(ex, ey) < N * 0.98:
					leaf(x, y, a, ln, shade * RNG.uniform(0.92, 1.08))
	# Shrink colour and alpha apart: no dark or light rims round the leaves.
	a = np.asarray(im.getchannel("A").resize((n, n), Image.LANCZOS))
	full = np.asarray(im, np.float32)
	w = full[..., 3:] / 255
	box = lambda q: q.reshape(n, ss, n, ss, -1).mean(axis=(1, 3))
	rgb = box(full[..., :3] * w) / np.maximum(box(w), 1e-3)
	rgb = np.where(box(w) > 0.02, rgb, np.array([62, 88, 30]))
	Image.fromarray(np.dstack([rgb, a]).clip(0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT, "Textures", "T_OldLeaves.png"))


# ------------------------------------------------------------------ geometry (metres, Y up like glTF)

UP = np.array([0.0, 1.0, 0.0])
unit = lambda v: v / max(np.linalg.norm(v), 1e-9)


class Parts:
	def __init__(self):
		self.p, self.n, self.t, self.i, self.base = [], [], [], [], 0

	def add(self, p, n, t, i):
		self.p.append(p)
		self.n.append(n)
		self.t.append(t)
		self.i.append(i + self.base)
		self.base += len(p)

	def done(self):
		return tuple(np.concatenate(x) for x in (self.p, self.n, self.t, self.i))


def sample(depth, u, v):
	return depth[(np.floor(v * TH).astype(int)) % TH, (np.floor(u * TW).astype(int)) % TW]


def tube(parts, pts, radii, sides, around, v, depth=None, amp=None, shape=None, phase=0.0):
	"""Skin round a path; radii per ring, v per ring, `around` bark pictures round it. depth/amp: ridges; shape(ring, angle)."""
	n = len(pts)
	tan = np.gradient(pts, axis=0)
	tan /= np.linalg.norm(tan, axis=1, keepdims=True)
	x = unit(np.cross(tan[0], [0.0, 0.0, 1.0]) if abs(tan[0][2]) < 0.9 else np.cross(tan[0], [1.0, 0.0, 0.0]))
	ang = np.linspace(0, 2 * np.pi, sides + 1)
	pos = np.zeros((n, sides + 1, 3))
	uv = np.zeros((n, sides + 1, 2))
	for k in range(n):
		x = unit(x - tan[k] * x.dot(tan[k]))
		y = np.cross(tan[k], x)
		r = np.full(sides + 1, radii[k])
		if shape is not None:
			r = r * shape(k, ang)
		u = around * np.arange(sides + 1) / sides + phase
		if depth is not None:
			r = r + amp[k] * sample(depth, u, np.full(sides + 1, v[k]))
		r[-1] = r[0]
		pos[k] = pts[k] + (np.cos(ang) * r)[:, None] * x + (np.sin(ang) * r)[:, None] * y
		uv[k] = np.stack([u, np.full(sides + 1, v[k])], axis=1)
	ring = np.concatenate([pos[:, -2:-1], pos, pos[:, 1:2]], axis=1)
	du = ring[:, 2:] - ring[:, :-2]
	dv = np.gradient(pos, axis=0)
	nrm = np.cross(du, dv)
	nrm /= np.maximum(np.linalg.norm(nrm, axis=2, keepdims=True), 1e-9)
	if (nrm[0, 0] * (pos[0, 0] - pts[0])).sum() < 0:
		nrm = -nrm
	k, s = np.meshgrid(np.arange(n - 1), np.arange(sides), indexing="ij")
	a = (k * (sides + 1) + s).ravel()
	b, c, e = a + 1, a + sides + 1, a + sides + 2
	tri = np.stack([a, c, b, b, c, e], axis=1).reshape(-1, 3)
	# glTF: counter-clockwise seen from outside.
	f = pos.reshape(-1, 3)
	q = tri[0]
	if np.cross(f[q[1]] - f[q[0]], f[q[2]] - f[q[0]]).dot(nrm.reshape(-1, 3)[q[0]]) < 0:
		tri = tri[:, ::-1]
	parts.add(f, nrm.reshape(-1, 3), uv.reshape(-1, 2), tri.reshape(-1))


def wander(start, direction, length, n, bend, lift):
	"""A crooked path: random turns, slowly pulled up (lift > 0) or down."""
	pts, d, turn = [np.array(start, float)], unit(np.array(direction, float)), RNG.normal(size=3)
	for _ in range(n - 1):
		turn = 0.6 * turn + RNG.normal(size=3)
		d = unit(d + bend * turn / math.sqrt(n) + lift * UP / n)
		pts.append(pts[-1] + d * length / (n - 1))
	return np.array(pts)


def rand_side(axis):
	return unit(np.cross(axis, unit(RNG.normal(size=3))))


V_METRES = 4.6   # height of one bark picture on the trunk (keeps the photo's proportions there)


def make_tree(depth):
	bark, leaves, sprays = Parts(), Parts(), []
	# Trunk: 11 m leader, thick and straight-ish, rings close together near the eye.
	H = 10.5
	hs = np.concatenate([np.linspace(-0.45, 3.4, 30), np.linspace(3.4, H, 14)[1:]])
	bendx = 0.35 * np.sin(np.maximum(hs, 0) * 0.42) + 0.10 * np.sin(np.maximum(hs, 0) * 1.1)
	bendz = 0.28 * np.sin(np.maximum(hs, 0) * 0.31 + 0.6) - 0.28 * math.sin(0.6)
	trunk = np.stack([bendx, hs, bendz], axis=1)
	rad = lambda h: np.interp(h, [-1, 0, 1.2, 3.4, 5.0, 7.5, H], [0.80, 0.78, 0.70, 0.64, 0.50, 0.27, 0.05])
	lobes = [(0.2, 1.0), (1.35, 0.75), (2.5, 1.1), (3.75, 0.8), (5.1, 1.0)]

	def flare(k, ang):
		h = max(hs[k], 0.0)
		f = 0.16 * math.exp(-h / 0.8)
		out = np.full(len(ang), 1.0 + f)
		for at, size in lobes:
			dd = np.abs((ang - at + np.pi) % (2 * np.pi) - np.pi)
			out += size * np.exp(-(dd / 0.36) ** 2) * (0.55 * math.exp(-h / 0.34) + 0.10 * math.exp(-h / 1.5))
		return out

	tube(bark, trunk, rad(hs), 60, 2, 1 - hs / V_METRES, depth, np.interp(hs, [0, 4, H], [0.050, 0.040, 0.004]), flare)

	def branch(start, direction, length, r0, level):
		n = (0, 13, 8, 5)[level]
		sides = (0, 9, 4, 3)[level]
		pts = wander(start, direction, length, n, (0, 0.42, 0.55, 0.6)[level], (0, 0.75, 0.45, 0.1)[level])
		t = np.linspace(0, 1, n)
		r = r0 * (1 - t) ** 0.8 + 0.012
		if level == 1:
			r = r * (1 + 0.45 * np.exp(-t * 12))  # collar at the trunk
		tile = 2 * 2 * math.pi * r0 * 0.75
		# Few triangles (a phone game): only these of the path's points become rings.
		k = [None, [0, 1, 2, 4, 6, 8, 10, 12], [0, 2, 4, 5, 7], [0, 2, 4]][level]
		tube(bark, pts[k], r[k], sides, 1, (0.45 - t * length / max(tile, 0.5))[k], depth if level == 1 else None,
			0.05 * r[k] if level == 1 else None, phase=RNG.random())
		at = lambda q: np.array([np.interp(q, t, pts[:, k]) for k in range(3)])
		if level < 3:
			count = (0, 7, 4)[level]
			side = rand_side(unit(pts[-1] - pts[0]))
			for j in range(count):
				q = (0.30 if level == 1 else 0.28) + (0.97 - 0.30) * (j + RNG.uniform(0, 0.7)) / count
				d = unit(at(min(q + 0.05, 1)) - at(q - 0.05))
				side = unit(np.cross(d, side) + 0.35 * RNG.normal(size=3))
				side = unit(side - d * side.dot(d))
				branch(at(q), d * 0.75 + side * RNG.uniform(0.7, 1.1), length * RNG.uniform(0.36, 0.5) * (1.15 - 0.45 * q),
					np.interp(q, t, r) * 0.62, level + 1)
		if level >= 2:
			for q in np.linspace(0.35 if level == 2 else 0.2, 1.0, 5 if level == 2 else 5):
				d = unit(at(min(q + 0.05, 1)) - at(q - 0.05))
				sprays.append((at(q), unit(d + 0.9 * rand_side(d) + 0.15 * UP)))

	golden = 2.4
	for j in range(9):
		h = 3.5 + 5.6 * (j / 8) ** 0.95
		a = golden * j + RNG.uniform(-0.3, 0.3)
		c = np.array([np.interp(h, hs, trunk[:, k]) for k in range(3)])
		rise = np.interp(h, [3.5, 9], [0.42, 1.3])
		branch(c, [math.cos(a), rise, math.sin(a)], np.interp(h, [3.5, 5.5, 9.1], [5.6, 5.4, 3.0]) * RNG.uniform(0.92, 1.1),
			float(rad(h)) * 0.52, 1)
	branch([trunk[-3][0], H - 0.6, trunk[-3][2]], [0.1, 1, 0.1], 2.4, 0.09, 2)

	pts = np.array([s[0] for s in sprays])
	mid = pts.mean(axis=0) - np.array([0, 1.2, 0])
	for at, d in sprays:
		size = RNG.uniform(0.95, 1.35)
		out = unit(at - mid)
		face = unit(out + 0.75 * RNG.normal(size=3))
		face = unit(face - d * face.dot(d))
		x = np.cross(d, face)
		o = at - d * size * 0.12
		corners = np.array([o - x * size / 2, o + x * size / 2, o + x * size / 2 + d * size, o - x * size / 2 + d * size])
		if np.cross(corners[1] - corners[0], corners[2] - corners[0]).dot(face) < 0:
			idx = np.array([0, 2, 1, 0, 3, 2])
		else:
			idx = np.array([0, 1, 2, 0, 2, 3])
		# Lit like one round crown, not like separate cards.
		nrm = np.array([unit(unit(c - mid) + 0.35 * UP + 0.25 * face) for c in corners])
		leaves.add(corners, nrm, np.array([[0, 1], [1, 1], [1, 0], [0, 0]], float), idx)
	b, l = bark.done(), leaves.done()
	print("old_tree: %d bark tris, %d leaf cards, top %.1f m, crown %.1f x %.1f m" % (len(b[3]) // 3, len(sprays),
		l[0][:, 1].max(), np.ptp(l[0][:, 0]), np.ptp(l[0][:, 2])))
	return [b, l]


def main():
	for d in ("Textures", "Meshes"):
		os.makedirs(os.path.join(OUT, d), exist_ok=True)
	depth = make_bark()
	make_leaves()
	keep, tt.OUT = tt.OUT, OUT
	tt.write_mesh("SM_OldTree", make_tree(depth))
	tt.OUT = keep
	make_plain_bark()


if __name__ == "__main__":
	main()
