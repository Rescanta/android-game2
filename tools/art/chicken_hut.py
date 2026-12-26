"""Blender (headless): the hut on chicken legs (user's reference picture: SourceArt/Reference/chicken_hut.jpg), modelled
in code so it is reproducible. Log cabin with a shingle roof, brick chimney, a porch with railings round the front,
plank door (open), lantern, glowing windows, and the legs 2.2x as long as in the picture (hip ~12 m up). The inside
is walkable: a brick stove, a table, stools, a bench, a shelf, a cauldron, a broom. A long steep wooden stair leads
from the grass up to the porch.

Parts (separate meshes so the legs can walk later; pivots at the joints, keep in step with World/ChickenHut.h):
  SM_Hut_Body   pivot = middle of the underside of the floor platform (hip height)
  SM_Hut_Thigh  pivot = hip joint (feathered drumstick down to the knee)
  SM_Hut_Shin   pivot = knee (the joint that bends backwards) down to the ankle
  SM_Hut_Foot   pivot = ankle (3 long toes forward, 1 back, claws)
  SM_Hut_Stair  pivot = the hut's centre on the ground (fixed stair, not part of a walking hut)
Front of the hut = Blender -Y. Metres.

  blender -b --factory-startup -P chicken_hut.py -- OUT_DIR [--preview]
Writes OUT_DIR/Meshes/SM_Hut_*.glb, OUT_DIR/Textures/T_Hut*.png and with --preview OUT_DIR/preview_*.png (Cycles).
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
OUT = args[0]
PREVIEW = "--preview" in args
os.makedirs(os.path.join(OUT, "Meshes"), exist_ok=True)
os.makedirs(os.path.join(OUT, "Textures"), exist_ok=True)


def log(msg):
	print("[chicken_hut] " + msg)


# ------------------------------------------------------------------ dimensions (keep in step with World/ChickenHut.h)

HIP_H = 12.0                      # underside of the floor platform = hip joints, above the ground
PLATFORM = 0.55                   # platform beams + deck
FLOOR = HIP_H + PLATFORM          # floor / porch deck top
LOG_R = 0.15                      # wall log radius
LOG_STEP = 0.28                   # wall log row spacing
WALL_X = 3.4                      # side walls (centre line) at x = +-WALL_X
WALL_FRONT = -2.6                 # front wall (door) centre line
WALL_BACK = 2.8
LOG_OVER = 0.3                    # log ends past the corners
ROWS_FB = 10                      # front/back wall log rows
ROWS_SIDE = 11                    # side walls get one more (wall plate under the roof)
TOP = FLOOR + 0.29 + (ROWS_FB - 1) * LOG_STEP + LOG_R   # top of the front/back walls
PITCH = math.radians(40.0)
K = math.tan(PITCH)
EAVE_X = 4.15
ROOF_Y0, ROOF_Y1 = -3.45, 3.5
DECK_X = 3.9                      # deck (porch + floor) half width
DECK_Y0, DECK_Y1 = -4.8, 3.15     # deck front (porch edge) and back
DOOR = (0.6, 1.7, FLOOR, FLOOR + 2.25)          # x0, x1, z0, z1 in the front wall
HIP_X = 1.6                       # hips at x = +-HIP_X, y = HIP_Y
HIP_Y = 0.2
THIGH = Vector((0.0, 1.1, -5.4))  # hip -> knee
SHIN = Vector((0.0, -1.8, -6.0))  # knee -> ankle
ANKLE_H = 0.62                    # ankle above the ground (toe bottoms on it)
STAIR_Y = (-4.55, -3.35)          # stair width at the porch's right end (x = DECK_X)
STEP_RISE_N = 57                  # steps from the ground to the porch
STEP_TREAD = 0.26

# Texture tile sizes (metres per picture).
TILE = {"HutLogs": 2.0, "HutPlanks": 1.0, "HutShingles": 1.2, "HutBrick": 1.0, "HutSkin": 1.2, "HutFeather": 0.9,
	"HutClaw": 0.5, "HutIron": 0.5, "HutGlow": 1.0, "HutWindow": 1.0, "HutLogEnd": 1.0}

# ------------------------------------------------------------------ textures (numpy, seeded)

RNG = np.random.default_rng(1234)


def tile_noise(h, w, cy, cx, rng=RNG):
	"""Tileable smooth value noise: a cy x cx random grid, smoothstep-interpolated, wrapping."""
	g = rng.random((cy, cx)).astype(np.float32)
	y = np.arange(h, dtype=np.float32) * cy / h
	x = np.arange(w, dtype=np.float32) * cx / w
	y0 = np.floor(y).astype(int)
	x0 = np.floor(x).astype(int)
	fy = y - y0
	fx = x - x0
	fy = fy * fy * (3 - 2 * fy)
	fx = fx * fx * (3 - 2 * fx)
	y1 = (y0 + 1) % cy
	x1 = (x0 + 1) % cx
	y0 %= cy
	x0 %= cx
	a = g[y0][:, x0]
	b = g[y0][:, x1]
	c = g[y1][:, x0]
	d = g[y1][:, x1]
	top = a + (b - a) * fx[None, :]
	bot = c + (d - c) * fx[None, :]
	return top + (bot - top) * fy[:, None]


def fbm(h, w, cy, cx, octaves=4):
	out = np.zeros((h, w), np.float32)
	amp, tot = 1.0, 0.0
	for o in range(octaves):
		out += amp * tile_noise(h, w, cy * 2 ** o, cx * 2 ** o)
		tot += amp
		amp *= 0.5
	return out / tot


def colorize(v, c0, c1):
	v = np.clip(v, 0, 1)[..., None]
	return np.array(c0, np.float32) * (1 - v) + np.array(c1, np.float32) * v


def save(name, rgb):
	h, w = rgb.shape[:2]
	rgba = np.ones((h, w, 4), np.float32)
	rgba[..., :3] = np.clip(rgb, 0, 1)
	img = bpy.data.images.new(name, w, h, alpha=False)
	img.pixels.foreach_set(rgba[::-1].ravel())  # Blender rows go bottom-up
	path = os.path.join(OUT, "Textures", name + ".png")
	img.filepath_raw = path
	img.file_format = "PNG"
	img.save()
	return img


def tex_logs(n=512):
	# U (x) along the log, V (y) round it. Weathered grey-brown wood with long grain and a few cracks.
	grain = fbm(n, n, 48, 3, 4)
	broad = fbm(n, n, 4, 2, 3)
	v = 0.55 * grain + 0.45 * broad
	rgb = colorize(v, (0.22, 0.14, 0.08), (0.58, 0.41, 0.25))
	grey = fbm(n, n, 6, 3, 2)[..., None]
	rgb = rgb * (1 - 0.18 * grey) + np.array((0.42, 0.38, 0.33)) * 0.18 * grey
	for _ in range(14):
		y = RNG.integers(0, n)
		x0 = RNG.integers(0, n)
		ln = RNG.integers(n // 6, n // 2)
		xs = (x0 + np.arange(ln)) % n
		ys = (y + (np.sin(np.arange(ln) / 17.0 + RNG.random() * 6) * 2).astype(int)) % n
		rgb[ys, xs] *= 0.45
		rgb[(ys + 1) % n, xs] *= 0.7
	# A few knots.
	yy, xx = np.mgrid[0:n, 0:n]
	for _ in range(4):
		cy, cx = RNG.integers(0, n, 2)
		dy = (yy - cy + n // 2) % n - n // 2
		dx = (xx - cx + n // 2) % n - n // 2
		r = np.sqrt(dx * dx * 0.3 + dy * dy)
		rgb *= (1 - 0.5 * np.exp(-(r / 7.0) ** 2))[..., None]
	return save("T_HutLogs", rgb)


def tex_log_end(n=256):
	yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n - 0.5
	r = np.sqrt(xx * xx + yy * yy) * 2
	wob = fbm(n, n, 6, 6, 2) * 0.12
	rings = 0.5 + 0.5 * np.sin((r + wob) * 70)
	rgb = colorize(0.6 + 0.4 * rings, (0.42, 0.31, 0.2), (0.7, 0.58, 0.42))
	rgb *= (1 - 0.25 * r)[..., None]
	bark = np.clip((r - 0.86) / 0.06, 0, 1)[..., None]
	rgb = rgb * (1 - bark) + np.array((0.2, 0.15, 0.11)) * bark
	ang = np.arctan2(yy, xx)
	for a in RNG.random(3) * 2 * np.pi:
		crack = np.exp(-((np.angle(np.exp(1j * (ang - a))) * r * n / 2) / 1.2) ** 2) * (r < 0.85) * (r > 0.15)
		rgb *= (1 - 0.6 * crack)[..., None]
	return save("T_HutLogEnd", rgb)


def tex_planks(n=512):
	# 5 boards across V (0.2 m each in a 1 m tile), grain along U, dark gaps between boards.
	rgb = np.zeros((n, n, 3), np.float32)
	grain = fbm(n, n, 60, 3, 4)
	bw = n // 5
	for b in range(5):
		tint = 0.85 + 0.3 * RNG.random()
		sl = slice(b * bw, (b + 1) * bw)
		v = 0.6 * grain[sl] + 0.4 * fbm(bw, n, 3, 2, 2)
		rgb[sl] = colorize(v, (0.24, 0.16, 0.1), (0.56, 0.41, 0.27)) * tint
		rgb[b * bw:b * bw + 3] *= 0.25
		rgb[(b + 1) * bw - 2:(b + 1) * bw] *= 0.5
		# board butt joint somewhere along it
		x = RNG.integers(0, n)
		rgb[sl, x:x + 3] *= 0.3
	grey = fbm(n, n, 4, 4, 2)[..., None]
	rgb = rgb * (1 - 0.2 * grey) + np.array((0.42, 0.39, 0.35)) * 0.2 * grey
	return save("T_HutPlanks", rgb)


def tex_shingles(n=512):
	# Rows of wooden shingles along U, stacked down V (V grows down the roof), staggered.
	rows = 7
	rh = n // rows
	rgb = np.zeros((n, n, 3), np.float32)
	grain = fbm(n, n, 4, 80, 3)  # vertical grain (along the slope)
	for r in range(rows):
		x = int(RNG.integers(0, 40))
		y0 = r * rh
		while x < n + 80:
			w = int(RNG.integers(36, 80))
			t = 0.75 + 0.45 * RNG.random()
			base = np.array((0.3, 0.23, 0.17)) * t
			for xi in range(x, x + w):
				col = xi % n
				shade = 0.85 + 0.3 * grain[y0:y0 + rh, col]
				rgb[y0:y0 + rh, col] = base * shade[:, None]
			gap = slice(x % n, min(x % n + 3, n))
			rgb[y0:y0 + rh, gap] *= 0.25
			x += w
		# the next row's lower edge throws a shadow on the top of this one; the lower edge is lighter (worn)
		ramp = np.linspace(0.55, 1.05, rh)[:, None, None]
		rgb[y0:y0 + rh] *= ramp
		rgb[y0 + rh - 3:y0 + rh] *= 0.35
	moss = np.clip(fbm(n, n, 5, 5, 3) * 1.8 - 1.0, 0, 1)[..., None]
	rgb = rgb * (1 - 0.35 * moss) + np.array((0.25, 0.3, 0.15)) * 0.35 * moss
	return save("T_HutShingles", rgb)


def tex_brick(n=512):
	rows, per = 16, 4
	rh, bw = n // rows, n // per
	rgb = np.zeros((n, n, 3), np.float32) + np.array((0.62, 0.58, 0.52))
	noise = fbm(n, n, 24, 24, 3)
	for r in range(rows):
		off = (bw // 2) * (r % 2)
		for b in range(per + 1):
			x0 = b * bw - off
			c = np.array((0.5, 0.2, 0.13)) * (0.75 + 0.45 * RNG.random())
			c = c + np.array((0.08, 0.04, 0.0)) * RNG.random()
			for xi in range(max(x0 + 3, 0), min(x0 + bw - 2, n)):
				rgb[r * rh + 3:(r + 1) * rh - 1, xi] = c * (0.8 + 0.35 * noise[r * rh + 3:(r + 1) * rh - 1, xi])[:, None]
	soot = fbm(n, n, 3, 3, 2)[..., None]
	rgb *= 0.8 + 0.3 * soot
	return save("T_HutBrick", rgb)


def scale_cells(n, rows, cols, inner, edge, stagger=True, round_=0.35):
	yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n
	fy = yy * rows
	ry = np.floor(fy)
	fx = xx * cols + (0.5 * (ry % 2) if stagger else 0)
	cx = fx - np.floor(fx) - 0.5
	cy = fy - ry - 0.5
	# rounded-rectangle distance: 0 at the centre, 1 at the rim
	d = np.maximum(np.abs(cx), np.abs(cy)) * (1 - round_) + np.sqrt(cx * cx + cy * cy) * round_
	d = np.clip(d * 2, 0, 1)
	return d, cx, cy


def tex_skin(n=512):
	# Chicken-leg scales: wide, short yellow-orange plates (scutes) in staggered rows, thin darker seams.
	# U (x) runs along the leg (10 rows per tile), V (y) round it (4 plates).
	yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n
	fu = xx * 10
	ru = np.floor(fu)
	fv = yy * 4 + 0.5 * (ru % 2)
	cu = fu - ru - 0.5
	cv = fv - np.floor(fv) - 0.5
	d = np.maximum(np.abs(cu) * 2, (np.abs(cv) * 2) ** 3)
	seam = np.clip((d - 0.82) / 0.18, 0, 1)
	shade = 1.08 - 0.3 * (cu + 0.5) ** 2          # each plate lighter at its upper edge, overlapping the next
	rgb = np.array((0.92, 0.64, 0.24)) * shade[..., None]
	rgb = rgb * (1 - seam[..., None]) + np.array((0.48, 0.28, 0.09)) * seam[..., None]
	fine = fbm(n, n, 40, 40, 2)[..., None]
	rgb *= 0.88 + 0.2 * fine
	dirt = np.clip(fbm(n, n, 4, 4, 3) * 1.6 - 0.8, 0, 1)[..., None]
	rgb = rgb * (1 - 0.3 * dirt) + np.array((0.4, 0.3, 0.18)) * 0.3 * dirt
	return save("T_HutSkin", rgb)


def tex_feather(n=256):
	# One feather filling the picture: U (x) across it, V (y) from the root (0) to the tip (1); dark shaft in the
	# middle, slanted barbs, dark brown at the root to golden at the tip. (Also the broom's bristles.)
	yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n
	cu = xx - 0.5
	barbs = 0.5 + 0.5 * np.sin((yy * 3 - np.abs(cu) * 2.5) * 40 + fbm(n, n, 8, 8, 2) * 4)
	rgb = colorize(yy * 0.75 + 0.25 * barbs, (0.28, 0.16, 0.06), (0.86, 0.62, 0.28))
	rgb *= (1 - 0.35 * np.abs(cu) * 2)[..., None]
	shaft = np.exp(-(cu / 0.025) ** 2)[..., None]
	rgb = rgb * (1 - 0.55 * shaft) + np.array((0.2, 0.12, 0.05)) * 0.55 * shaft
	return save("T_HutFeather", rgb)


def tex_window(n=256):
	# Warm lit window: amber glass, dark muntins (2 x 3 panes) and frame.
	yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n
	glow = 1.0 - 0.45 * ((xx - 0.5) ** 2 + (yy - 0.55) ** 2) * 2.5
	rgb = np.stack([glow * 1.0, glow * 0.68, glow * 0.32], -1) * (0.85 + 0.2 * fbm(n, n, 4, 4, 2))[..., None]
	frame = np.array((0.14, 0.09, 0.05))
	m = 10
	bar = (xx * n < m) | (xx * n > n - m) | (yy * n < m) | (yy * n > n - m)
	bar |= np.abs(xx * n - n / 2) < m / 2
	bar |= (np.abs(yy * n - n / 3) < m / 2) | (np.abs(yy * n - 2 * n / 3) < m / 2)
	rgb[bar] = frame
	return save("T_HutWindow", rgb)


def tex_plain(name, c0, c1, n=128, cells=8):
	rgb = colorize(fbm(n, n, cells, cells, 3), c0, c1)
	return save(name, rgb)


def make_textures():
	t = {
		"HutLogs": tex_logs(),
		"HutLogEnd": tex_log_end(),
		"HutPlanks": tex_planks(),
		"HutShingles": tex_shingles(),
		"HutBrick": tex_brick(),
		"HutSkin": tex_skin(),
		"HutFeather": tex_feather(),
		"HutWindow": tex_window(),
		"HutClaw": tex_plain("T_HutClaw", (0.08, 0.07, 0.06), (0.3, 0.27, 0.22)),
		"HutIron": tex_plain("T_HutIron", (0.06, 0.06, 0.065), (0.2, 0.2, 0.21)),
		"HutGlow": tex_plain("T_HutGlow", (0.9, 0.55, 0.2), (1.0, 0.82, 0.45)),
	}
	log("textures: %d" % len(t))
	return t


# ------------------------------------------------------------------ mesh building


class Part:
	"""Triangles/quads with a material and UVs per corner; turned into one Blender mesh."""

	def __init__(self, name):
		self.name = name
		self.verts = []
		self.faces = []   # (vertex indices, material, uvs, smooth)

	def add_face(self, pts, mat, uvs, smooth=False):
		base = len(self.verts)
		self.verts += [tuple(p) for p in pts]
		self.faces.append((list(range(base, base + len(pts))), mat, uvs, smooth))

	def face_out(self, pts, mat, uv_fn, outward, smooth=False):
		"""Polygon whose normal must point along `outward` (flipped if needed)."""
		n = (pts[1] - pts[0]).cross(pts[2] - pts[0])
		if len(pts) > 3 and n.length < 1e-9:
			n = (pts[2] - pts[0]).cross(pts[3] - pts[0])
		if n.dot(outward) < 0:
			pts = list(reversed(pts))
		self.add_face(pts, mat, [uv_fn(p) for p in pts], smooth)

	# -- boxes ------------------------------------------------------------
	def obox(self, center, axes, half, mat, face_mats=None, uv_offset=(0.0, 0.0)):
		"""Oriented box. axes: 3 unit Vectors; half: 3 half sizes. face_mats: {(axis, sign): material}.
		UVs: planar per face in metres / tile, U along the box's longest axis in that face (wood grain)."""
		c = Vector(center)
		ax = [Vector(a).normalized() for a in axes]
		corners = {}
		for sx in (-1, 1):
			for sy in (-1, 1):
				for sz in (-1, 1):
					corners[(sx, sy, sz)] = c + ax[0] * half[0] * sx + ax[1] * half[1] * sy + ax[2] * half[2] * sz
		for a in range(3):
			for s in (-1, 1):
				m = (face_mats or {}).get((a, s), mat)
				others = [i for i in range(3) if i != a]
				i, j = others
				ui, vi = (i, j) if half[i] >= half[j] else (j, i)
				if m == "HutBrick" and abs(ax[ui].z) > abs(ax[vi].z):
					ui, vi = vi, ui   # brick courses run level
				tile = TILE.get(m, 1.0)
				quad = []
				for (p, q) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
					key = [0, 0, 0]
					key[a] = s
					key[i] = p
					key[j] = q
					quad.append(corners[tuple(key)])
				uv = lambda pt, ui=ui, vi=vi, tile=tile: ((pt - c).dot(ax[ui]) / tile + uv_offset[0], (pt - c).dot(ax[vi]) / tile + uv_offset[1])
				self.face_out(quad, m, uv, ax[a] * s)

	def box(self, x0, x1, y0, y1, z0, z1, mat, face_mats=None):
		self.obox(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))),
			((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2), mat, face_mats)

	def beam(self, a, b, width, height, mat, up=Vector((0, 0, 1))):
		"""Box from point a to b (its length), width sideways, height along `up` (made perpendicular)."""
		a, b = Vector(a), Vector(b)
		d = (b - a)
		L = d.length
		d.normalize()
		side = d.cross(up)
		if side.length < 1e-6:
			side = d.cross(Vector((1, 0, 0)))
		side.normalize()
		u2 = side.cross(d).normalized()
		self.obox((a + b) / 2, (d, side, u2), (L / 2, width / 2, height / 2), mat)

	# -- tubes ------------------------------------------------------------
	def tube(self, pts, radii, mat, sides=12, cap0=None, cap1=None, around_tiles=1.0, u_tile=None, smooth=True, v_offset=0.0):
		"""Round tube along pts with radius per point; U along the length (metres / tile), V round it."""
		pts = [Vector(p) for p in pts]
		n = len(pts)
		tangents = []
		for k in range(n):
			t = pts[min(k + 1, n - 1)] - pts[max(k - 1, 0)]
			tangents.append(t.normalized())
		# parallel-transported frame
		ref = Vector((0, 0, 1)) if abs(tangents[0].z) < 0.9 else Vector((1, 0, 0))
		nrm = (ref - tangents[0] * ref.dot(tangents[0])).normalized()
		frames = []
		for k in range(n):
			t = tangents[k]
			nrm = (nrm - t * nrm.dot(t)).normalized()
			frames.append((nrm.copy(), t.cross(nrm).normalized()))
		tile = u_tile or TILE.get(mat, 1.0)
		dist = [0.0]
		for k in range(1, n):
			dist.append(dist[-1] + (pts[k] - pts[k - 1]).length)
		rings = []
		for k in range(n):
			nn, bb = frames[k]
			ring = []
			for s in range(sides + 1):
				a = 2 * math.pi * s / sides
				ring.append(pts[k] + (nn * math.cos(a) + bb * math.sin(a)) * radii[k])
			rings.append(ring)
		for k in range(n - 1):
			for s in range(sides):
				q = [rings[k][s], rings[k][s + 1], rings[k + 1][s + 1], rings[k + 1][s]]
				uvq = [(dist[k] / tile, s / sides * around_tiles + v_offset), (dist[k] / tile, (s + 1) / sides * around_tiles + v_offset),
					(dist[k + 1] / tile, (s + 1) / sides * around_tiles + v_offset), (dist[k + 1] / tile, s / sides * around_tiles + v_offset)]
				mid = (q[0] + q[1] + q[2] + q[3]) / 4
				centre = (pts[k] + pts[k + 1]) / 2
				nrm_q = (q[1] - q[0]).cross(q[3] - q[0])
				if nrm_q.length < 1e-12:
					nrm_q = (q[2] - q[1]).cross(q[3] - q[1])
				if nrm_q.dot(mid - centre) < 0:
					q = list(reversed(q))
					uvq = list(reversed(uvq))
				self.add_face(q, mat, uvq, smooth)
		for cap, k, sign in ((cap0, 0, -1), (cap1, n - 1, 1)):
			if cap and radii[k] > 1e-4:
				ring = rings[k][:-1]
				nn, bb = frames[k]
				uv = lambda p, c=pts[k], nn=nn, bb=bb, r=radii[k]: (0.5 + 0.5 * (p - c).dot(nn) / r, 0.5 + 0.5 * (p - c).dot(bb) / r)
				self.face_out(ring, cap, uv, tangents[k] * sign)

	def log(self, a, b, r=LOG_R, sides=12, end=True):
		self.tube([a, b], [r, r], "HutLogs", sides, "HutLogEnd" if end else None, "HutLogEnd" if end else None)

	def quad2(self, pts, mat, uv_axes, outward):
		"""Two-sided flat polygon (glass, feathers). uv_axes = (origin, u_axis, v_axis) in metres -> 0..1."""
		o, ua, va = uv_axes
		uv = lambda p: ((p - o).dot(ua), (p - o).dot(va))
		self.face_out(pts, mat, uv, outward)
		self.face_out(list(reversed(pts)), mat, uv, -outward)

	# -- export ------------------------------------------------------------
	def to_object(self, pivot=Vector((0, 0, 0))):
		mats = []
		for f in self.faces:
			if f[1] not in mats:
				mats.append(f[1])
		mesh = bpy.data.meshes.new(self.name)
		verts = [Vector(v) - pivot for v in self.verts]
		mesh.from_pydata(verts, [], [f[0] for f in self.faces])
		mesh.update()
		uv = mesh.uv_layers.new(name="UVMap")
		for poly, f in zip(mesh.polygons, self.faces):
			poly.material_index = mats.index(f[1])
			poly.use_smooth = f[3]
			for li, (u, v) in zip(poly.loop_indices, f[2]):
				uv.data[li].uv = (u, v)
		obj = bpy.data.objects.new(self.name, mesh)
		bpy.context.scene.collection.objects.link(obj)
		for m in mats:
			obj.data.materials.append(material(m))
		tris = sum(len(f[0]) - 2 for f in self.faces)
		log("%-14s %6d tris, materials %s" % (self.name, tris, ",".join(mats)))
		return obj


MATERIALS = {}
TEXTURES = {}
GLOWING = {"HutWindow": 2.5, "HutGlow": 6.0}


def material(name):
	if name in MATERIALS:
		return MATERIALS[name]
	m = bpy.data.materials.new(name)
	m.use_nodes = True
	nt = m.node_tree
	bsdf = nt.nodes["Principled BSDF"]
	img = TEXTURES.get(name)
	if img:
		tn = nt.nodes.new("ShaderNodeTexImage")
		tn.image = img
		nt.links.new(tn.outputs["Color"], bsdf.inputs["Base Color"])
		if name in GLOWING:
			nt.links.new(tn.outputs["Color"], bsdf.inputs["Emission Color"])
			bsdf.inputs["Emission Strength"].default_value = GLOWING[name]
	bsdf.inputs["Roughness"].default_value = 0.85
	MATERIALS[name] = m
	return m


# ------------------------------------------------------------------ the cabin


def wall_logs(part, along_x, fixed, a0, a1, z_first, rows, openings):
	"""One log wall: rows of logs from a0 to a1 (along X if along_x, else along Y), cut round the openings.
	openings: (A0, A1, Z0, Z1). Returns per opening the (low, high) z range the cut logs left open."""
	cut = {i: [None, None] for i in range(len(openings))}
	for r in range(rows):
		zc = z_first + r * LOG_STEP
		segs = [(a0, a1)]
		for i, (o0, o1, z0, z1) in enumerate(openings):
			o0, o1 = o0 - 0.045, o1 + 0.045
			if zc + LOG_R > z0 + 0.02 and zc - LOG_R < z1 - 0.02:
				lo, hi = cut[i]
				cut[i] = [min(lo, zc - LOG_R) if lo is not None else zc - LOG_R, max(hi, zc + LOG_R) if hi is not None else zc + LOG_R]
				new = []
				for (s0, s1) in segs:
					if o1 <= s0 or o0 >= s1:
						new.append((s0, s1))
						continue
					if o0 > s0:
						new.append((s0, o0))
					if o1 < s1:
						new.append((o1, s1))
				segs = new
		for (s0, s1) in segs:
			if s1 - s0 < 0.05:
				continue
			if along_x:
				part.log((s0, fixed, zc), (s1, fixed, zc))
			else:
				part.log((fixed, s0, zc), (fixed, s1, zc))
	return [tuple(cut[i]) for i in range(len(openings))]


def opening_frame(part, along_x, fixed, o, cut, window, thick=0.42):
	"""Plank frame round an opening (fills the gap the cut logs left) and, for a window, its glass."""
	a0, a1, z0, z1 = o
	lo, hi = cut
	lo = min(lo if lo is not None else z0, z0)
	hi = max(hi if hi is not None else z1, z1)
	fw = 0.09
	t2 = thick / 2

	def bx(A0, A1, Z0, Z1, T=t2 - 0.01):
		if along_x:
			part.box(A0, A1, fixed - T, fixed + T, Z0, Z1, "HutPlanks")
		else:
			part.box(fixed - T, fixed + T, A0, A1, Z0, Z1, "HutPlanks")

	if window:
		bx(a0 - fw, a1 + fw, lo, z0, t2 + 0.03)          # sill, sticks out a little
	bx(a0 - fw - 0.012, a1 + fw + 0.012, z1, hi + 0.02, t2)   # head
	bx(a0 - fw, a0, lo if window else z0, hi)           # sides
	bx(a1, a1 + fw, lo if window else z0, hi)
	if window:
		if along_x:
			pts = [Vector((a0, fixed, z0)), Vector((a1, fixed, z0)), Vector((a1, fixed, z1)), Vector((a0, fixed, z1))]
			part.quad2(pts, "HutWindow", (Vector((a0, fixed, z0)), Vector((1 / (a1 - a0), 0, 0)), Vector((0, 0, 1 / (z1 - z0)))), Vector((0, -1, 0)))
		else:
			pts = [Vector((fixed, a0, z0)), Vector((fixed, a1, z0)), Vector((fixed, a1, z1)), Vector((fixed, a0, z1))]
			part.quad2(pts, "HutWindow", (Vector((fixed, a0, z0)), Vector((0, 1 / (a1 - a0), 0)), Vector((0, 0, 1 / (z1 - z0)))), Vector((1, 0, 0)))


def roof_under(x):
	return TOP + (WALL_X + LOG_R - abs(x)) * K


def build_body():
	p = Part("SM_Hut_Body")
	# --- platform: three sill beams, cross joists, plank deck (floor inside + porch in front)
	for x in (-3.0, 0.0, 3.0):
		p.box(x - 0.17, x + 0.17, DECK_Y0 + 0.1, DECK_Y1 - 0.05, HIP_H, HIP_H + 0.3, "HutLogs")
	for y in (-4.3, -2.6, 0.0, 2.8):
		p.log((-DECK_X + 0.05, y, HIP_H + 0.42), (DECK_X - 0.05, y, HIP_H + 0.42), 0.13, 10)
	p.box(-DECK_X, DECK_X, DECK_Y0, DECK_Y1, FLOOR - 0.1, FLOOR, "HutPlanks")
	# --- log walls with door + windows
	win_z = (FLOOR + 1.0, FLOOR + 2.0)
	front_open = [(DOOR[0], DOOR[1], DOOR[2], DOOR[3]), (-2.5, -1.1, win_z[0], win_z[1])]
	back_open = [(0.6, 1.8, win_z[0], win_z[1])]
	left_open = [(-0.9, 0.5, win_z[0], win_z[1])]
	right_open = [(-0.4, 1.0, win_z[0], win_z[1])]
	ax0, ax1 = -WALL_X - LOG_OVER, WALL_X + LOG_OVER
	ay0, ay1 = WALL_FRONT - LOG_OVER, WALL_BACK + LOG_OVER
	zf_fb = FLOOR + 0.29
	zf_side = FLOOR + 0.15
	cuts = wall_logs(p, True, WALL_FRONT, ax0, ax1, zf_fb, ROWS_FB, front_open)
	opening_frame(p, True, WALL_FRONT, front_open[0], cuts[0], False)
	opening_frame(p, True, WALL_FRONT, front_open[1], cuts[1], True)
	cuts = wall_logs(p, True, WALL_BACK, ax0, ax1, zf_fb, ROWS_FB, back_open)
	opening_frame(p, True, WALL_BACK, back_open[0], cuts[0], True)
	cuts = wall_logs(p, False, -WALL_X, ay0, ay1, zf_side, ROWS_SIDE, left_open)
	opening_frame(p, False, -WALL_X, left_open[0], cuts[0], True)
	cuts = wall_logs(p, False, WALL_X, ay0, ay1, zf_side, ROWS_SIDE, right_open)
	opening_frame(p, False, WALL_X, right_open[0], cuts[0], True)
	# bottom: a half log under the front/back walls closes the gap down to the floor (none in the doorway)
	for y, spans in ((WALL_FRONT, ((-WALL_X, DOOR[0]), (DOOR[1], WALL_X))), (WALL_BACK, ((-WALL_X, WALL_X),))):
		for (s0, s1) in spans:
			p.box(s0, s1, y - 0.12, y + 0.12, FLOOR - 0.02, FLOOR + 0.16, "HutLogs")
	# --- the door: open outwards, flat against the front wall to the right of the doorway
	dz0, dz1 = DOOR[2] + 0.02, DOOR[3] - 0.03
	dy = WALL_FRONT - LOG_R - 0.05
	p.box(DOOR[1] + 0.05, DOOR[1] + 0.05 + (DOOR[1] - DOOR[0]), dy - 0.05, dy, dz0, dz1, "HutPlanks",
		{(0, -1): "HutPlanks"})
	for zz in (dz0 + 0.3, dz1 - 0.3):
		p.box(DOOR[1] + 0.1, DOOR[1] + (DOOR[1] - DOOR[0]), dy - 0.09, dy - 0.05, zz - 0.07, zz + 0.07, "HutPlanks")
	p.beam((DOOR[1] + 0.12, dy - 0.07, dz0 + 0.37), (DOOR[1] + (DOOR[1] - DOOR[0]) - 0.02, dy - 0.07, dz1 - 0.37), 0.04, 0.12, "HutPlanks", Vector((0, -1, 0)))
	p.box(DOOR[1] + 0.9, DOOR[1] + 0.95, dy - 0.14, dy - 0.05, FLOOR + 1.0, FLOOR + 1.15, "HutIron")
	# --- gables: vertical boards up to the roof line, a small window in each
	for gy, sgn in ((WALL_FRONT, -1), (WALL_BACK, 1)):
		gx0, gx1 = -WALL_X - LOG_R, WALL_X + LOG_R
		win = (-0.35, 0.35, TOP + 0.55, TOP + 1.35)
		x = gx0
		k = 0
		while x < gx1 - 1e-3:
			xa, xb = x, min(x + 0.2, gx1)
			za, zb = roof_under(xa), roof_under(xb)
			overlaps = xb > win[0] and xa < win[1]
			segs = [(TOP - 0.06, 99.0)] if not overlaps else [(TOP - 0.06, win[2] - 0.08), (win[3] + 0.08, 99.0)]
			for (z0, zcap) in segs:
				corners = []
				for (yy) in (gy - 0.05, gy + 0.05):
					zt_a = min(za, zcap)
					zt_b = min(zb, zcap)
					if zt_a <= z0 + 0.01 and zt_b <= z0 + 0.01:
						corners = None
						break
					corners.append([Vector((xa, yy, z0)), Vector((xb, yy, z0)), Vector((xb, yy, max(zt_b, z0 + 0.01))), Vector((xa, yy, max(zt_a, z0 + 0.01)))])
				if not corners:
					continue
				f, b = corners
				uv = lambda pt, k=k: (pt.z / TILE["HutPlanks"], (pt.x - xa) / TILE["HutPlanks"] + 0.2 * (k % 5) + 0.01)
				cen = (f[0] + f[2] + b[0] + b[2]) / 4
				p.face_out(f, "HutPlanks", uv, Vector((0, -1, 0)))
				p.face_out(b, "HutPlanks", uv, Vector((0, 1, 0)))
				for i in range(4):
					j = (i + 1) % 4
					quad = [f[i], f[j], b[j], b[i]]
					mid = (quad[0] + quad[1] + quad[2] + quad[3]) / 4
					out = mid - cen
					out.y = 0
					if out.length < 1e-6:
						continue
					p.face_out(quad, "HutPlanks", uv, out)
			x = xb
			k += 1
		opening_frame(p, True, gy, win, (win[2] - 0.08, win[3] + 0.08), True, 0.16)
	# --- roof: two shingle slabs (planks underneath), ridge cap, barge boards, purlins with log ends under the gables
	for s in (-1, 1):
		down = Vector((s * math.cos(PITCH), 0, -math.sin(PITCH)))
		nrm = Vector((s * math.sin(PITCH), 0, math.cos(PITCH)))
		top_pt = Vector((-s * 0.08, 0, roof_under(0) + 0.08 * K))
		eave_pt = Vector((s * EAVE_X, 0, roof_under(EAVE_X)))
		L = (eave_pt - top_pt).length
		thick = 0.2
		mid = (top_pt + eave_pt) / 2 + nrm * thick / 2
		mid.y = (ROOF_Y0 + ROOF_Y1) / 2
		p.obox(mid, (Vector((0, 1, 0)), down, nrm), ((ROOF_Y1 - ROOF_Y0) / 2, L / 2, thick / 2), "HutPlanks", {(2, 1): "HutShingles"})
		for by in (ROOF_Y0 - 0.03, ROOF_Y1 + 0.03):
			a = top_pt + nrm * 0.05
			b = eave_pt + nrm * 0.05
			a.y = b.y = by
			p.beam(a, b, 0.06, 0.34, "HutPlanks", nrm)
		for px in (s * 1.9,):
			zc = roof_under(px) - 0.14
			p.log((px, ROOF_Y0 + 0.25, zc), (px, ROOF_Y1 - 0.25, zc), 0.14)
		# tie beam end under the eave
		p.log((s * (WALL_X + 0.05), ROOF_Y0 + 0.4, TOP + 0.06), (s * (WALL_X + 0.05), ROOF_Y1 - 0.4, TOP + 0.06), 0.12)
	ridge_z = roof_under(0)
	p.log((0, ROOF_Y0 + 0.2, ridge_z - 0.16), (0, ROOF_Y1 - 0.2, ridge_z - 0.16), 0.16)
	p.box(-0.2, 0.2, ROOF_Y0 - 0.02, ROOF_Y1 + 0.02, ridge_z + 0.12, ridge_z + 0.3, "HutPlanks", {(2, 1): "HutShingles"})
	for y in (-0.9, 1.1):
		p.log((-WALL_X, y, TOP + 0.05), (WALL_X, y, TOP + 0.05), 0.13, 10, False)
	# --- porch railings (opening on the right for the stair), posts at the corners
	rail_h = FLOOR + 1.0
	py0 = DECK_Y0 + 0.08
	px = DECK_X - 0.08

	posts = set()

	def railing(a, b, posts_at_ends=True):
		a, b = Vector(a), Vector(b)
		if posts_at_ends:
			for q in (a, b):
				if (round(q.x, 3), round(q.y, 3)) in posts:
					continue
				posts.add((round(q.x, 3), round(q.y, 3)))
				p.box(q.x - 0.07, q.x + 0.07, q.y - 0.07, q.y + 0.07, FLOOR, rail_h + 0.12, "HutLogs")
		p.beam(Vector((a.x, a.y, rail_h)), Vector((b.x, b.y, rail_h)), 0.1, 0.09, "HutPlanks")
		p.beam(Vector((a.x, a.y, FLOOR + 0.12)), Vector((b.x, b.y, FLOOR + 0.12)), 0.06, 0.07, "HutPlanks")
		L = (b - a).length
		n = max(int(L / 0.16), 1)
		for i in range(1, n):
			q = a + (b - a) * (i / n)
			p.tube([(q.x, q.y, FLOOR + 0.12), (q.x, q.y, rail_h)], [0.022, 0.022], "HutLogs", 6)

	railing((-px, py0, 0), (-1.2, py0, 0))
	railing((-1.2, py0, 0), (1.4, py0, 0))
	railing((1.4, py0, 0), (px, py0, 0))
	railing((-px, py0, 0), (-px, WALL_FRONT - LOG_R - 0.1, 0))
	railing((px, STAIR_Y[1] + 0.1, 0), (px, WALL_FRONT - LOG_R - 0.1, 0))
	p.box(px - 0.07, px + 0.07, STAIR_Y[0] - 0.17, STAIR_Y[0] - 0.03, FLOOR, rail_h + 0.12, "HutLogs")
	# --- lantern on an iron bracket left of the door
	lx, ly, lz = DOOR[0] - 0.45, WALL_FRONT - LOG_R - 0.25, FLOOR + 2.15
	p.box(lx - 0.02, lx + 0.02, WALL_FRONT - LOG_R - 0.3, WALL_FRONT - LOG_R + 0.02, lz + 0.33, lz + 0.37, "HutIron")
	p.box(lx - 0.1, lx + 0.1, ly - 0.1, ly + 0.1, lz, lz + 0.03, "HutIron")
	p.box(lx - 0.08, lx + 0.08, ly - 0.08, ly + 0.08, lz + 0.03, lz + 0.25, "HutGlow")
	p.tube([(lx, ly, lz + 0.25), (lx, ly, lz + 0.33)], [0.12, 0.02], "HutIron", 8, "HutIron")
	for cx_ in (-1, 1):
		for cy_ in (-1, 1):
			p.box(lx + cx_ * 0.09 - 0.012, lx + cx_ * 0.09 + 0.012, ly + cy_ * 0.09 - 0.012, ly + cy_ * 0.09 + 0.012, lz, lz + 0.26, "HutIron")
	# --- inside: brick stove (Russian pech) in the back-left corner with its chimney through the roof
	sx0, sx1, sy0, sy1 = -WALL_X + LOG_R + 0.02, -1.75, 0.95, WALL_BACK - LOG_R - 0.02
	stove_top = FLOOR + 1.7
	p.box(sx0, sx1, sy0, sy1, FLOOR, stove_top, "HutBrick")
	p.box(sx0 - 0.02, sx1 + 0.06, sy0 - 0.06, sy1, stove_top, stove_top + 0.1, "HutBrick")
	mx = (sx0 + sx1) / 2
	p.box(mx - 0.42, mx + 0.42, sy0 - 0.03, sy0 + 0.02, FLOOR + 0.55, FLOOR + 1.12, "HutIron")
	p.box(mx - 0.32, mx + 0.32, sy0 - 0.05, sy0 - 0.02, FLOOR + 0.62, FLOOR + 1.02, "HutGlow")
	chx, chy = -2.55, 1.95
	ch_top = roof_under(0) + 0.75
	p.box(chx - 0.33, chx + 0.33, chy - 0.33, chy + 0.33, stove_top + 0.1, ch_top, "HutBrick")
	p.box(chx - 0.42, chx + 0.42, chy - 0.42, chy + 0.42, ch_top, ch_top + 0.12, "HutBrick")
	p.box(chx - 0.38, chx + 0.38, chy - 0.38, chy + 0.38, ch_top - 0.45, ch_top - 0.35, "HutBrick")
	p.box(chx - 0.22, chx + 0.22, chy - 0.22, chy + 0.22, ch_top + 0.12, ch_top + 0.125, "HutIron")
	# table, stools, bench, shelf with pots, cauldron, broom
	tx0, tx1, ty0, ty1, th = 0.7, 2.2, 0.9, 1.75, FLOOR + 0.78
	p.box(tx0, tx1, ty0, ty1, th - 0.06, th, "HutPlanks")
	for x in (tx0 + 0.1, tx1 - 0.1):
		for y in (ty0 + 0.1, ty1 - 0.1):
			p.box(x - 0.05, x + 0.05, y - 0.05, y + 0.05, FLOOR, th - 0.06, "HutLogs")
	for (sx, sy) in ((1.1, 0.45), (1.9, 2.2)):
		p.tube([(sx, sy, FLOOR), (sx, sy, FLOOR + 0.42)], [0.17, 0.15], "HutLogs", 10, None, "HutLogEnd")
	p.box(WALL_X - LOG_R - 0.42, WALL_X - LOG_R - 0.02, -1.8, 0.0, FLOOR + 0.4, FLOOR + 0.47, "HutPlanks")
	for y in (-1.65, -0.15):
		p.box(WALL_X - LOG_R - 0.35, WALL_X - LOG_R - 0.09, y - 0.05, y + 0.05, FLOOR, FLOOR + 0.4, "HutPlanks")
	shz = FLOOR + 1.55
	p.box(-0.6, 0.45, WALL_BACK - LOG_R - 0.3, WALL_BACK - LOG_R - 0.02, shz - 0.04, shz, "HutPlanks")
	for i, x in enumerate((-0.45, -0.15, 0.2)):
		h = (0.22, 0.3, 0.18)[i]
		p.tube([(x, WALL_BACK - LOG_R - 0.16, shz), (x, WALL_BACK - LOG_R - 0.16, shz + h * 0.5), (x, WALL_BACK - LOG_R - 0.16, shz + h)],
			[0.08, 0.11, 0.05], "HutClaw" if i != 1 else "HutIron", 10, None, "HutIron")
	cz = FLOOR
	p.tube([(-1.35, 2.15, cz), (-1.35, 2.15, cz + 0.12), (-1.35, 2.15, cz + 0.3), (-1.35, 2.15, cz + 0.5), (-1.35, 2.15, cz + 0.62)],
		[0.2, 0.26, 0.33, 0.33, 0.28], "HutIron", 12, "HutIron", None)
	p.tube([(-1.35, 2.15, cz + 0.6), (-1.35, 2.15, cz + 0.57)], [0.27, 0.27], "HutGlow", 12, None, "HutGlow")
	bx_, by_ = -WALL_X + LOG_R + 0.25, WALL_FRONT + LOG_R + 0.25
	p.tube([(bx_ + 0.25, by_ + 0.15, FLOOR + 0.35), (bx_, by_, FLOOR + 1.7)], [0.025, 0.025], "HutLogs", 6)
	p.tube([(bx_ + 0.32, by_ + 0.19, FLOOR + 0.02), (bx_ + 0.25, by_ + 0.15, FLOOR + 0.38)], [0.16, 0.05], "HutFeather", 10, "HutFeather")
	return p


# ------------------------------------------------------------------ legs


def lerp_path(a, b, n, bend):
	out = []
	for i in range(n):
		t = i / (n - 1)
		out.append(a + (b - a) * t + bend * math.sin(math.pi * t))
	return out


def feather_ring(part, centre_fn, radius_fn, t, count, length, width, seed, tilt=0.35):
	"""A ring of flat (two-sided) feathers growing out of the leg at t, hanging down and out."""
	rng = np.random.default_rng(seed)
	c, axis = centre_fn(t)
	r = radius_fn(t)
	ref = Vector((1, 0, 0))
	side0 = (ref - axis * ref.dot(axis)).normalized()
	side1 = axis.cross(side0).normalized()
	for i in range(count):
		a = 2 * math.pi * (i + 0.5 * rng.random()) / count
		out = (side0 * math.cos(a) + side1 * math.sin(a))
		root = c + out * r * 0.9
		down = (axis * (1 - tilt) + out * tilt).normalized()
		tang = out.cross(down).normalized()
		L = length * (0.8 + 0.4 * rng.random())
		w = width * (0.8 + 0.4 * rng.random())
		pts = [root - tang * w * 0.3, root + tang * w * 0.3, root + down * L * 0.6 + tang * w * 0.5, root + down * L,
			root + down * L * 0.6 - tang * w * 0.5]
		o = root - tang * w * 0.5
		part.quad2(pts, "HutFeather", (o, tang / w, down / L), out)


def build_thigh():
	p = Part("SM_Hut_Thigh")
	a = Vector((0, 0, 0.35))
	b = THIGH.copy()
	path = lerp_path(a, b, 10, Vector((0, -0.2, 0)))
	radii = [0.6, 0.64, 0.6, 0.53, 0.46, 0.4, 0.36, 0.33, 0.34, 0.38]
	p.tube(path, radii, "HutSkin", 16, "HutSkin", None)

	def centre(t):
		i = min(int(t * 9), 8)
		f = t * 9 - i
		c = path[i] + (path[i + 1] - path[i]) * f
		return c, (path[i + 1] - path[i]).normalized()

	def rad(t):
		i = min(int(t * 9), 8)
		f = t * 9 - i
		return radii[i] + (radii[i + 1] - radii[i]) * f

	feather_ring(p, centre, rad, 0.0, 28, 1.4, 0.42, 1, 0.55)
	feather_ring(p, centre, rad, 0.05, 26, 1.2, 0.38, 2, 0.45)
	feather_ring(p, centre, rad, 0.1, 22, 0.95, 0.32, 3, 0.35)
	return p


def build_shin():
	p = Part("SM_Hut_Shin")
	# knee knob (the joint bends backwards, like a bird's "heel")
	p.tube([(0, 0, 0.45), (0, 0.05, 0.25), (0, 0.08, 0.0), (0, 0.05, -0.25), (0, 0, -0.45)], [0.02, 0.33, 0.43, 0.36, 0.05], "HutSkin", 14, None, None)
	a = Vector((0, 0, 0))
	b = SHIN.copy()
	path = lerp_path(a, b, 10, Vector((0, 0.15, 0)))
	radii = [0.34, 0.28, 0.25, 0.23, 0.22, 0.22, 0.23, 0.24, 0.27, 0.3]
	p.tube(path, radii, "HutSkin", 14, None, None)
	return p


def build_foot():
	p = Part("SM_Hut_Foot")
	p.tube([(0, 0, 0.36), (0, 0, 0.2), (0, -0.05, -0.05), (0, -0.05, -0.3), (0, 0, -0.42)], [0.02, 0.3, 0.38, 0.33, 0.1], "HutSkin", 14, None, None)
	g = -ANKLE_H  # ground, relative to the ankle
	toes = [(-35, 1.0), (0, 1.12), (35, 1.0), (180, 0.5)]
	for ang, s in toes:
		a = math.radians(ang)
		d = Vector((math.sin(a), -math.cos(a), 0))   # 0 deg = forward (-Y)
		r0 = 0.22 if s > 0.6 else 0.17
		pts = [Vector((0, 0, -0.12)), d * 0.5 * s + Vector((0, 0, g + 0.2)), d * 1.05 * s + Vector((0, 0, g + 0.12)),
			d * 1.35 * s + Vector((0, 0, g + 0.13)), d * 1.62 * s + Vector((0, 0, g + 0.11))]
		radii = [r0, 0.16, 0.12, 0.115, 0.09]
		p.tube(pts, radii, "HutSkin", 10, None, None)
		tip = pts[-1]
		claw = [tip - d * 0.04, tip + d * 0.2 + Vector((0, 0, 0.02)), tip + d * 0.36 + Vector((0, 0, -0.04)), tip + d * 0.45 + Vector((0, 0, -0.12))]
		p.tube(claw, [0.085, 0.07, 0.04, 0.004], "HutClaw", 8, "HutClaw", None)
	return p


# ------------------------------------------------------------------ stair from the grass to the porch


def stair_geometry():
	rise = FLOOR / STEP_RISE_N
	x_bottom = DECK_X + STEP_RISE_N * STEP_TREAD
	return rise, x_bottom


def build_stair():
	p = Part("SM_Hut_Stair")
	rise, xb = stair_geometry()
	y0, y1 = STAIR_Y
	# steps k = 0..N-1: top at (k+1)*rise, from x = xb-(k+1)*tread to xb-k*tread (the last one level with the porch)
	for k in range(STEP_RISE_N):
		zt = (k + 1) * rise
		xa = xb - (k + 1) * STEP_TREAD
		xb_ = xb - k * STEP_TREAD
		p.box(xa - 0.02, xb_, y0, y1, max(zt - rise - 0.06, -0.3), zt, "HutPlanks", {(2, 1): "HutPlanks"})
	# stringers along the slope (under the step ends)
	run = STEP_RISE_N * STEP_TREAD
	low = Vector((xb, 0, -0.35))
	high = Vector((DECK_X, 0, FLOOR - 0.15))
	for y in (y0 - 0.06, y1 + 0.06):
		a = low.copy()
		b = high.copy()
		a.y = b.y = y
		p.beam(a + Vector((0, 0, 0.05)), b + Vector((0, 0, 0.05)), 0.1, 0.4, "HutPlanks")
	# handrails both sides, posts every 6 steps
	for y in (y0 - 0.17, y1 + 0.17):
		pts = []
		for k in range(2, STEP_RISE_N, 6):
			x = xb - (k + 0.5) * STEP_TREAD
			z = (k + 1) * rise
			p.box(x - 0.05, x + 0.05, y - 0.05, y + 0.05, z - 0.25, z + 0.95, "HutLogs")
			pts.append(Vector((x, y, z + 0.95)))
		top = Vector((DECK_X - 0.08, y, FLOOR + 1.0))
		if y < (y0 + y1) / 2:
			top.y = STAIR_Y[0] - 0.1
		p.beam(Vector((xb - 1.0 * STEP_TREAD, y, 1.15)), top, 0.08, 0.08, "HutPlanks")
	# trestles: pairs of log posts from the ground up under the stringers, with a cross beam
	slope = FLOOR / run
	x = xb - 2.5
	while x > DECK_X + 1.0:
		z_under = (xb - x) * slope - 0.45
		if z_under > 0.6:
			for y in (y0 - 0.05, y1 + 0.05):
				p.tube([(x, y, -0.5), (x, y, z_under)], [0.11, 0.11], "HutLogs", 10, None, "HutLogEnd")
			p.beam((x, y0 - 0.25, z_under - 0.1), (x, y1 + 0.25, z_under - 0.1), 0.18, 0.18, "HutLogs")
			if z_under > 3.0:
				p.beam((x, y0 - 0.05, 0.4), (x, y1 + 0.05, z_under - 0.5), 0.08, 0.08, "HutPlanks")
		x -= 2.8
	return p


# ------------------------------------------------------------------ assemble, export, preview


def export(obj):
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	path = os.path.join(OUT, "Meshes", obj.name + ".glb")
	bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
		export_materials="EXPORT", export_image_format="NONE", export_texcoords=True, export_normals=True)


def preview(objs):
	"""Cycles renders of the hut put together (legs placed at their joints), for checking without the editor."""
	scene = bpy.context.scene
	world = bpy.data.worlds.new("W")
	world.use_nodes = True
	world.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.7, 0.85, 1)
	world.node_tree.nodes["Background"].inputs[1].default_value = 0.8
	scene.world = world
	sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
	sun.data.energy = 4.0
	sun.rotation_euler = (math.radians(50), 0, math.radians(-35))
	scene.collection.objects.link(sun)
	ground = bpy.data.meshes.new("G")
	ground.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
	gobj = bpy.data.objects.new("G", ground)
	gm = bpy.data.materials.new("Grass")
	gm.use_nodes = True
	gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.2, 0.35, 0.1, 1)
	gobj.data.materials.append(gm)
	scene.collection.objects.link(gobj)
	scene.render.engine = "CYCLES"
	scene.cycles.device = "CPU"
	scene.cycles.samples = 24
	scene.cycles.use_denoising = False
	scene.render.resolution_x = 900
	scene.render.resolution_y = 900
	scene.view_settings.view_transform = "Standard"
	cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
	scene.collection.objects.link(cam)
	scene.camera = cam

	def shoot(name, loc, target, lens=35):
		cam.location = loc
		d = Vector(target) - Vector(loc)
		cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
		cam.data.lens = lens
		scene.render.filepath = os.path.join(OUT, "preview_%s.png" % name)
		bpy.ops.render.render(write_still=True)
		log("preview " + name)

	shoot("front", (14, -30, 9), (2, 0, 8.5), 30)
	shoot("side", (-30, -10, 14), (0, 0, 10), 32)
	shoot("porch", (6, -9, FLOOR + 2.5), (0, -2.6, FLOOR + 1.5), 24)
	sun.data.energy = 2.0
	shoot("inside", (1.2, -2.0, FLOOR + 1.65), (-1.5, 2.0, FLOOR + 1.0), 16)


def main():
	bpy.ops.wm.read_factory_settings(use_empty=True)
	TEXTURES.update(make_textures())
	parts = [build_body(), build_thigh(), build_shin(), build_foot()]  # build_stair(): removed from the game
	pivots = {"SM_Hut_Body": Vector((0, 0, HIP_H))}
	objs = {}
	for part in parts:
		obj = part.to_object(pivots.get(part.name, Vector((0, 0, 0))))
		objs[part.name] = obj
		export(obj)
	log("exported %d meshes to %s" % (len(objs), os.path.join(OUT, "Meshes")))
	rise, xb = stair_geometry()
	log("stair: %d steps of %.3f m, foot at x = %.2f m; floor %.2f m up" % (STEP_RISE_N, rise, xb, FLOOR))
	if PREVIEW:
		# Put the parts together like the game does (World/ChickenHut.cpp) for the renders.
		objs["SM_Hut_Body"].location = (0, 0, HIP_H)
		legs = []
		for side in (-1, 1):
			hip = Vector((side * HIP_X, HIP_Y, HIP_H))
			for name, at in (("SM_Hut_Thigh", hip), ("SM_Hut_Shin", hip + THIGH), ("SM_Hut_Foot", hip + THIGH + SHIN)):
				o = objs[name] if side == -1 else objs[name].copy()
				if side == 1:
					bpy.context.scene.collection.objects.link(o)
				o.location = at
		preview(objs)
	log("DONE")


main()
