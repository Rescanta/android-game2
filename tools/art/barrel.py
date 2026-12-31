#!/usr/bin/env python3
"""Explosive red 200 l steel drum (SM_Barrel, tools/build-barrel.sh): matches SourceArt/Reference/red_barrel.jpg.

Two steps, both seeded and reproducible:
  python3 barrel.py                           removes studio softbox highlights from the user's red barrel photo, quilts
                                              a seamless paint tile (preserving its real hue, grain and fine scratches)
                                              and extracts rim/metal colours into SourceArt/Generated/Barrel/
  blender -b --factory-startup -P barrel.py -- [--preview]
                                              models a detailed high-poly drum (rolled chimes, two big rolling hoops,
                                              4+4 small corrugation ribs, recessed lid with shallow raised central disc,
                                              two bare-metal threaded bung openings) and bakes diffuse + AO + normal maps
                                              onto a phone-light mesh (< 900 tris, 1 material, 1024x1024 maps)
Output: SourceArt/Generated/Barrel/{Textures,Meshes}. 1 unit = 1 m, upright, base at z = 0, centred on Z.
"""
import math
import os
import sys

import numpy as np

try:
	import bpy
except ImportError:
	bpy = None

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PHOTO = os.path.join(ROOT, "SourceArt", "Reference", "red_barrel.jpg")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Barrel")
SIZE = 1024

# Drum dimensions (1 unit = 1 m): ~0.60 m outer diameter, 0.90 m height, pivot at base centre (0, 0, 0).
H = 0.900
R_BODY = 0.291
R_HOOP = 0.300
R_TOP_RIM = 0.299
R_BOT_RIM = 0.2975
Z_LID = 0.878
# Two big rolling hoops at ~36% and ~66% from the top (z = 0.576 m and z = 0.303 m).
Z_HOOP_HI = 0.576
Z_HOOP_LO = 0.303
# Two bare-metal threaded bungs on the recessed lid shelf (front-left big 2" bung, back-right small 3/4" bung).
# Camera in preview looks from -Y toward +Y, so -X,-Y is front-left and +X,+Y is back-right.
BIG_BUNG = (-0.172, -0.126, 0.036, 0.018)   # x, y, outer radius, height above Z_LID
SML_BUNG = (0.174, 0.128, 0.019, 0.015)


# ---------------------------------------------------------------- step 1: photo -> highlight-free paint tile + palette

def _seam(err):
	"""Min-error path down err (H, W): column index of cut in each row."""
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


def _quilt(patches_src, patch, overlap, cells, rng):
	"""Seamless square tile sewn from highlight-removed patches of the photo (torus image quilting)."""
	step = patch - overlap
	n = step * cells
	canvas = np.zeros((n, n, 3), np.float32)
	filled = np.zeros((n, n), bool)
	ramp = np.arange(overlap)[None, :]
	for cy in range(cells):
		for cx in range(cells):
			ys = (np.arange(patch) + cy * step) % n
			xs = (np.arange(patch) + cx * step) % n
			old, has = canvas[np.ix_(ys, xs)], filled[np.ix_(ys, xs)]
			best, best_err = None, 1e30
			for _ in range(100):
				src = patches_src[rng.integers(len(patches_src))]
				sh, sw = src.shape[:2]
				px, py = rng.integers(0, sw - patch + 1), rng.integers(0, sh - patch + 1)
				p = src[py:py + patch, px:px + patch]
				if rng.random() < 0.5:
					p = p[:, ::-1]
				if rng.random() < 0.5:
					p = p[::-1, :]
				e = (((p - old) ** 2).sum(2) * has).sum() / max(has.sum(), 1)
				if e < best_err:
					best, best_err = p, e
			err = ((best - old) ** 2).sum(2)
			keep = np.ones((patch, patch), np.float32)
			for turn in range(4):
				e, k, f = np.rot90(err, turn), np.rot90(keep, turn), np.rot90(has, turn)
				if f[patch // 2, 2]:
					k[:, :overlap] *= np.clip((ramp - _seam(e[:, :overlap])[:, None]) / 3.0 + 0.5, 0, 1)
			keep = np.where(has, keep, 1.0)[..., None]
			canvas[np.ix_(ys, xs)] = old * (1 - keep) + best * keep
			filled[np.ix_(ys, xs)] = True
	return np.clip(canvas, 0, 1)


def _dehighlight(crop, ref_rgb, blur_radius=20):
	"""Strip smooth studio softbox gradients from a painted crop while keeping real scratches & mottling."""
	from PIL import Image, ImageFilter
	# First strip horizontal softbox gradient per column, then 2D smooth blur, so zero broad pale patches survive.
	col_mean = crop.mean(axis=0, keepdims=True)
	leveled = np.clip(crop - col_mean + ref_rgb[None, None, :], 0.0, 1.0)
	blur = np.asarray(
		Image.fromarray((leveled * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius=blur_radius)),
		np.float32,
	) / 255.0
	return np.clip(leveled - blur + ref_rgb[None, None, :], 0.0, 1.0)


def _add_fine_scratches(tile, rng):
	"""Add subtle straight/wispy handling scratches matching the photo's fine wear."""
	h, w = tile.shape[:2]
	scratch_val = np.zeros((h, w), np.float32)
	scratch_bump = np.zeros((h, w), np.float32)
	# Fine, mostly straight or very gently bowed hairline scratches (much like the photo's scuffs)
	for _ in range(135):
		x0, y0 = rng.uniform(0, w), rng.uniform(0, h)
		length = rng.uniform(10, 58)
		# Bias slightly toward shallow diagonal & horizontal handling marks
		ang = rng.uniform(-math.pi, math.pi)
		curve = rng.uniform(-0.0025, 0.0025)
		bright = rng.uniform(0.035, 0.115) if rng.random() < 0.72 else -rng.uniform(0.035, 0.09)
		steps = int(length * 1.5)
		t = np.linspace(0, 1, max(steps, 4))
		dx, dy = math.cos(ang), math.sin(ang)
		nx, ny = -dy, dx
		xs = (x0 + dx * t * length + nx * curve * (t * length) ** 2) % w
		ys = (y0 + dy * t * length + ny * curve * (t * length) ** 2) % h
		fade = np.sin(t * math.pi) ** 0.5
		ix, iy = xs.astype(int), ys.astype(int)
		for ox, oy, wt in ((0, 0, 1.0), (1, 0, 0.25), (0, 1, 0.25)):
			px, py = (ix + ox) % w, (iy + oy) % h
			wgt = fade * wt
			scratch_val[py, px] = np.where(np.abs(bright * wgt) > np.abs(scratch_val[py, px]), bright * wgt, scratch_val[py, px])
			if bright > 0:
				scratch_bump[py, px] = np.maximum(scratch_bump[py, px], wgt * (bright / 0.115))
	# Very subtle dark smudge/wear patches
	ys_g, xs_g = np.mgrid[0:h, 0:w].astype(np.float32)
	for _ in range(24):
		cx, cy = rng.uniform(0, w), rng.uniform(0, h)
		rx, ry = rng.uniform(14, 46), rng.uniform(8, 24)
		dx = np.minimum(np.abs(xs_g - cx), w - np.abs(xs_g - cx)) / rx
		dy = np.minimum(np.abs(ys_g - cy), h - np.abs(ys_g - cy)) / ry
		blob = np.exp(-0.5 * (dx * dx + dy * dy))
		scratch_val -= blob * rng.uniform(0.010, 0.028)

	out = tile.copy()
	pale = np.clip(scratch_val, 0, 1)[..., None]
	dark = np.clip(-scratch_val, 0, 1)[..., None]
	scuff_col = np.array([0.70, 0.44, 0.38], np.float32)
	out = out * (1.0 - pale * 1.15) + scuff_col * (pale * 1.15)
	out = out * (1.0 - dark * 1.55)
	return np.clip(out, 0, 1), np.clip(scratch_bump, 0, 1)


def make_tiles():
	from PIL import Image
	photo = np.asarray(Image.open(PHOTO).convert("RGB"), np.float32) / 255.0
	os.makedirs(OUT, exist_ok=True)
	rng = np.random.default_rng(2027)

	# True unlit red paint from the studio-neutral belly centre (away from left/right softboxes).
	# Keep G & B rich and deep so the paint reads as deep crimson-red under sunlight, not chalky pink.
	belly_neutral = np.median(photo[730:850, 945:1055].reshape(-1, 3), axis=0)
	ref_paint = np.clip(belly_neutral * np.array([1.07, 0.94, 0.88], np.float32), 0.0, 1.0)

	# Clean painted regions well inside the softbox edges (middle belly + upper smooth skirt).
	crops = [
		_dehighlight(photo[710:865, 800:1200], ref_paint, blur_radius=20),
		_dehighlight(photo[330:440, 810:1190], ref_paint, blur_radius=18),
	]
	tile = _quilt(crops, patch=96, overlap=32, cells=8, rng=rng)
	tile, scratch_bump = _add_fine_scratches(tile, rng)

	# Sample bare-metal bung & dark worn rim colours directly from the photo.
	bung_patch = photo[238:255, 750:810]
	bung_metal = bung_patch[(bung_patch.max(2) - bung_patch.min(2)) < 0.12]
	metal_hi = np.clip(np.percentile(bung_metal, 80, axis=0) * 1.25, 0.0, 1.0)
	metal_lo = np.clip(np.percentile(bung_metal, 20, axis=0) * 0.92, 0.0, 1.0)
	rim_patch = photo[296:312, 850:1150].reshape(-1, 3)
	rim_dark = np.clip(np.percentile(rim_patch, 15, axis=0) * 0.80, 0.0, 1.0)

	Image.fromarray((tile * 255).astype(np.uint8)).save(os.path.join(OUT, "tile_paint.png"))
	Image.fromarray((scratch_bump * 255).astype(np.uint8)).save(os.path.join(OUT, "tile_scratch.png"))
	np.savez(
		os.path.join(OUT, "palette.npz"),
		ref_paint=ref_paint,
		metal_hi=metal_hi,
		metal_lo=metal_lo,
		rim_dark=rim_dark,
	)
	print("[barrel] tile_paint.png %s ref=%s rim_dark=%s metal=%s..%s" % (
		tile.shape, ref_paint.round(3), rim_dark.round(3), metal_lo.round(3), metal_hi.round(3)))


# ---------------------------------------------------------------- step 2: Blender modelling + baking

def _smoothstep(x, a, b):
	t = np.clip((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3.0 - 2.0 * t)


def _hoop_bump(z, zc, half_w=0.028, amp=0.0092):
	"""Smooth rounded rolling hoop matching the photo's silhouette (+9 mm protrusion)."""
	d = abs(z - zc)
	if d > half_w + 0.009:
		return 0.0
	if d <= half_w:
		t = d / half_w
		return amp * (1.0 - t * t) ** 1.45 * (1.0 + 0.42 * t * t)
	u = (d - half_w) / 0.009
	return -0.0010 * math.sin(u * math.pi)


def _small_ribs_bump(z, z0, z1, count=4, amp=0.0028):
	"""Four rounded corrugation ribs (swedges) between a rolling hoop and its end skirt."""
	if z < z0 or z > z1:
		return 0.0
	u = (z - z0) / (z1 - z0)
	wave = -math.cos(u * count * 2.0 * math.pi)
	env = math.sin(u * math.pi) ** 0.35
	return amp * wave * env


def _high_body_profile():
	"""(r, z, rim_wear, grime) points from bottom centre up the wall, over top chime, across recessed lid to top centre."""
	pts = []
	# Bottom recessed cap -> bottom rolled chime (z=0.000..0.026)
	for r in np.linspace(0.0, 0.278, 8):
		pts.append((float(r), 0.008, 0.15, 0.35))
	for a in np.linspace(0.0, 1.0, 6)[1:]:
		r = 0.278 + 0.015 * a
		z = 0.008 * (1.0 - a * a)
		pts.append((float(r), float(z), 0.55, 0.55))
	pts.append((0.295, 0.000, 0.85, 0.65))
	# Outer roll of bottom chime (protrudes smoothly to R_BOT_RIM = 0.2975)
	for i in range(1, 13):
		ang = -math.pi * 0.45 + (i / 12.0) * math.pi * 0.95
		r = 0.2925 + (R_BOT_RIM - 0.2925) * math.cos(ang)
		z = 0.012 + 0.012 * math.sin(ang)
		# Concentrate dark worn paint along the lower ground-scuffed lip and seam crease
		wear = 0.78 * (1.0 - abs(i - 3) / 9.0) ** 1.2
		pts.append((float(r), float(max(z, 0.0)), float(max(wear, 0.0)), 0.35))
	pts.append((R_BODY - 0.0014, 0.0255, 0.55, 0.68))
	pts.append((R_BODY, 0.029, 0.12, 0.22))

	# Main cylinder wall from z = 0.031 up to z = 0.870
	zs = np.linspace(0.031, 0.870, 260)
	for z in zs:
		zf = float(z)
		dr = 0.0
		dr += _small_ribs_bump(zf, 0.122, 0.268, count=4, amp=0.0028)
		dr += _hoop_bump(zf, Z_HOOP_LO, half_w=0.028, amp=R_HOOP - R_BODY)
		dr += _hoop_bump(zf, Z_HOOP_HI, half_w=0.028, amp=R_HOOP - R_BODY)
		dr += _small_ribs_bump(zf, 0.610, 0.756, count=4, amp=0.0028)
		r = R_BODY + dr
		# Subtle dark wear along the very crest of both rolling hoops
		hoop_w = max(
			max(0.0, 1.0 - abs(zf - Z_HOOP_LO) / 0.014),
			max(0.0, 1.0 - abs(zf - Z_HOOP_HI) / 0.014),
		) ** 1.8 * 0.32
		grime = max(0.0, -dr / 0.003) * 0.20
		pts.append((float(r), zf, float(hoop_w), float(grime)))

	# Top rolled chime (z = 0.871 .. 0.900) -> inner drop to recessed lid (z = 0.878)
	pts.append((R_BODY - 0.0014, 0.872, 0.58, 0.68))
	for i in range(1, 15):
		t = i / 14.0
		ang = -math.pi * 0.45 + t * math.pi * 1.42
		r = 0.2912 + (R_TOP_RIM - 0.2912) * math.cos(ang)
		z = 0.8885 + 0.0115 * math.sin(ang)
		# Mottled dark worn paint on the top rolled lip & outer crease while letting red paint show through
		wear = 0.72 * (math.sin(t * math.pi) ** 1.15)
		pts.append((float(r), float(min(z, H)), float(wear), 0.22))
	# Inner chime wall dropping cleanly to lid shelf
	pts.append((0.282, 0.885, 0.48, 0.45))
	pts.append((0.281, 0.8795, 0.38, 0.78))
	pts.append((0.278, Z_LID - 0.0008, 0.28, 0.82))

	# Recessed lid surface from r = 0.275 inward to r = 0.000
	rs = np.linspace(0.275, 0.0, 56)
	for r in rs:
		rf = float(r)
		disc = float(_smoothstep(0.175 - rf, 0.0, 0.012)) * 0.0045
		ridge = math.exp(-((rf - 0.171) / 0.0042) ** 2) * 0.0022
		groove = -math.exp(-((rf - 0.178) / 0.0038) ** 2) * 0.0012
		dome = (1.0 - (rf / 0.17) ** 2) * 0.0010 if rf < 0.17 else 0.0
		z = Z_LID + disc + ridge + groove + dome
		grime = 0.30 * math.exp(-((rf - 0.178) / 0.006) ** 2) + 0.32 * math.exp(-((rf - 0.274) / 0.010) ** 2)
		wear = 0.14 * math.exp(-((rf - 0.171) / 0.005) ** 2)
		pts.append((rf, float(z), float(wear), float(grime)))
	return pts


def _lathe_mesh(name, profile, segs, smooth=True, origin=(0.0, 0.0, 0.0), wear_col=True, cylindrical_uv=False):
	"""Build a surface of revolution mesh with Wear vertex colours and optional seamless cylindrical+planar UVs."""
	mesh = bpy.data.meshes.new(name)
	ox, oy, oz = origin
	verts = []
	vcols = []
	faces = []
	ring_idx = []

	for r, z, w, g in profile:
		if r < 1e-6:
			idx = len(verts)
			verts.append((ox, oy, oz + z))
			vcols.append((w, 0.0, g, 1.0))
			ring_idx.append([idx])
		else:
			start = len(verts)
			for i in range(segs):
				a = (i / segs) * 2.0 * math.pi
				verts.append((ox + r * math.cos(a), oy + r * math.sin(a), oz + z))
				vcols.append((w, 0.0, g, 1.0))
			ring_idx.append(list(range(start, start + segs)))

	for k in range(len(ring_idx) - 1):
		r0, r1 = ring_idx[k], ring_idx[k + 1]
		if len(r0) == 1 and len(r1) == segs:
			c = r0[0]
			for i in range(segs):
				j = (i + 1) % segs
				faces.append((c, r1[j], r1[i]))
		elif len(r0) == segs and len(r1) == 1:
			c = r1[0]
			for i in range(segs):
				j = (i + 1) % segs
				faces.append((r0[i], r0[j], c))
		elif len(r0) == segs and len(r1) == segs:
			for i in range(segs):
				j = (i + 1) % segs
				faces.append((r0[i], r0[j], r1[j], r1[i]))

	mesh.from_pydata(verts, [], faces)
	mesh.update()
	import bmesh
	bm = bmesh.new()
	bm.from_mesh(mesh)
	bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
	bm.to_mesh(mesh)
	bm.free()

	if cylindrical_uv:
		# Seamless cylindrical UVs on wall (3x around circumference, 1.6x along Z), planar XY on lid/bottom.
		uv_layer = mesh.uv_layers.new(name="PaintUV")
		uvs = np.empty(len(mesh.loops) * 2, np.float32)
		for poly in mesh.polygons:
			# Check face normal Z to choose planar (lid/bottom) vs cylindrical (wall)
			if abs(poly.normal.z) > 0.65:
				for li in poly.loop_indices:
					co = mesh.vertices[mesh.loops[li].vertex_index].co
					uvs[li * 2] = (co.x - ox) * 1.65 + 0.5
					uvs[li * 2 + 1] = (co.y - oy) * 1.65 + 0.5
			else:
				# Compute angles for the face and unwrap continuously across the 2*pi seam
				angs = []
				zs = []
				for li in poly.loop_indices:
					co = mesh.vertices[mesh.loops[li].vertex_index].co
					angs.append(math.atan2(co.y - oy, co.x - ox))
					zs.append(co.z - oz)
				a0 = angs[0]
				for idx_in_poly, li in enumerate(poly.loop_indices):
					da = angs[idx_in_poly] - a0
					if da > math.pi:
						da -= 2.0 * math.pi
					elif da < -math.pi:
						da += 2.0 * math.pi
					u = ((a0 + da) / (2.0 * math.pi)) * 3.0
					v = zs[idx_in_poly] * 1.65
					uvs[li * 2] = u
					uvs[li * 2 + 1] = v
		uv_layer.data.foreach_set("uv", uvs)

	if wear_col:
		ca = mesh.color_attributes.new("Wear", "FLOAT_COLOR", "POINT")
		ca.data.foreach_set("color", np.asarray(vcols, np.float32).ravel())
	if smooth:
		mesh.shade_smooth()
	ob = bpy.data.objects.new(name, mesh)
	bpy.context.collection.objects.link(ob)
	return ob


def _high_bung(name, x, y, r_out, height, big=True):
	"""Detailed bare-metal threaded bung opening sitting on the recessed lid."""
	r_in = r_out * (0.74 if big else 0.66)
	z0 = Z_LID - 0.001
	z_top = Z_LID + height
	z_floor = Z_LID + 0.0025
	pts = []
	# Narrow base collar skirt (painted/darkened) -> bare metal from r_out*1.03 upward & everywhere inside!
	pts.append((r_out * 1.09, z0, 0.25, 0.85))
	pts.append((r_out * 1.02, z0 + 0.002, 0.15, 0.65))
	# Outer threaded metal collar
	n_steps = 22 if big else 14
	n_threads = 3.0 if big else 2.0
	for i in range(n_steps + 1):
		t = i / n_steps
		z = z0 + 0.0022 + t * (height - 0.0022)
		th = math.sin(t * n_threads * 2.0 * math.pi) * (0.0012 if big else 0.0008)
		r = r_out + th
		grime = max(0.0, -th / 0.0012) * 0.55
		pts.append((float(r), float(z), 0.05, float(grime)))
	# Rolled bare-metal top lip
	for i in range(1, 7):
		ang = (i / 6.0) * math.pi
		rm = 0.5 * (r_out + r_in)
		rw = 0.5 * (r_out - r_in)
		r = rm + rw * math.cos(ang)
		z = z_top + (0.0014 if big else 0.0010) * math.sin(ang)
		pts.append((float(r), float(z), 0.0, 0.05))
	# Inner threaded wall dropping into dark metal plug
	for i in range(1, 13):
		t = i / 12.0
		z = z_top - t * (z_top - z_floor)
		th = math.sin(t * 2.5 * 2.0 * math.pi) * (0.0008 if big else 0.0005)
		pts.append((float(r_in + th), float(z), 0.0, float(0.45 + 0.35 * t)))
	# Recessed bare-metal plug floor with concentric pressed groove
	for r in np.linspace(r_in * 0.96, 0.0, 8):
		rf = float(r)
		groove = -0.0012 * math.exp(-((rf - r_in * 0.55) / (r_in * 0.14)) ** 2)
		pts.append((rf, float(z_floor + groove), 0.0, 0.72))

	ob = _lathe_mesh(name, pts, segs=64 if big else 48, smooth=True, origin=(x, y, 0.0), wear_col=True, cylindrical_uv=True)
	# Entire bung above/inside its base flange is 100% bare metal (Wear.G = 1.0)!
	ca = ob.data.color_attributes["Wear"]
	n_verts = len(ob.data.vertices)
	cols = np.empty(n_verts * 4, np.float32)
	ca.data.foreach_get("color", cols)
	cols = cols.reshape(-1, 4)
	co = np.empty(n_verts * 3, np.float32)
	ob.data.vertices.foreach_get("co", co)
	co = co.reshape(-1, 3)
	rad = np.hypot(co[:, 0] - x, co[:, 1] - y)
	# Only the outermost base flange ring at lid height stays painted; everything else (including deep plug floor) is bare metal
	metal = 1.0 - _smoothstep(rad, r_out * 1.02, r_out * 1.07) * (1.0 - _smoothstep(co[:, 2], Z_LID + 0.001, Z_LID + 0.003))
	cols[:, 1] = np.clip(metal, 0.0, 1.0)
	ca.data.foreach_set("color", cols.ravel())
	return ob


def _add_subtle_sheet_waviness(ob):
	"""Very gentle rolled-steel surface undulation so sun highlights feel like real metal, not plastic."""
	from mathutils import Vector, noise
	mesh = ob.data
	n = len(mesh.vertices)
	co = np.empty(n * 3, np.float32)
	mesh.vertices.foreach_get("co", co)
	co = co.reshape(-1, 3)
	r = np.hypot(co[:, 0], co[:, 1])
	wall = _smoothstep(co[:, 2], 0.04, 0.08) * (1.0 - _smoothstep(co[:, 2], 0.83, 0.865)) * (r > 0.25)
	if wall.any():
		off = Vector((11.3, 4.7, 2.9))
		d = np.array([noise.fractal(Vector(p) * 5.5 + off, 1.0, 2.0, 3) for p in co], np.float32)
		radial = np.zeros_like(co)
		safe_r = np.maximum(r, 1e-6)
		radial[:, 0] = co[:, 0] / safe_r
		radial[:, 1] = co[:, 1] / safe_r
		co += radial * (d * wall * 0.00050)[:, None]
		mesh.vertices.foreach_set("co", co.ravel())
		mesh.update()


def dress_high(ob, palette):
	"""Assign the photo-derived painted steel + rim wear + bare-metal shader using seamless PaintUV (no box seams!)."""
	mat = bpy.data.materials.new("BarrelHigh")
	mat.use_nodes = True
	nt = mat.node_tree
	bsdf = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED")
	link = nt.links.new

	where = nt.nodes.new("ShaderNodeNewGeometry")
	uv_node = nt.nodes.new("ShaderNodeUVMap")
	uv_node.uv_map = "PaintUV"
	wear = nt.nodes.new("ShaderNodeVertexColor")
	wear.layer_name = "Wear"
	split = nt.nodes.new("ShaderNodeSeparateColor")
	link(wear.outputs["Color"], split.inputs["Color"])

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

	def uv_tex(filename):
		img = nt.nodes.new("ShaderNodeTexImage")
		img.image = bpy.data.images.load(os.path.join(OUT, filename))
		img.image.colorspace_settings.name = "Non-Color"
		link(uv_node.outputs["UV"], img.inputs["Vector"])
		return img.outputs["Color"]

	paint = uv_tex("tile_paint.png")
	scratch = uv_tex("tile_scratch.png")

	# Break up rim wear organically around the circumference with 3D noise
	n_wear = nt.nodes.new("ShaderNodeTexNoise")
	n_wear.inputs["Scale"].default_value = 9.5
	n_wear.inputs["Detail"].default_value = 6.0
	n_wear.inputs["Roughness"].default_value = 0.65
	link(where.outputs["Position"], n_wear.inputs["Vector"])

	n_fine = nt.nodes.new("ShaderNodeTexNoise")
	n_fine.inputs["Scale"].default_value = 34.0
	n_fine.inputs["Detail"].default_value = 5.0
	link(where.outputs["Position"], n_fine.inputs["Vector"])

	wear_mod = nt.nodes.new("ShaderNodeMath")
	wear_mod.operation = "MULTIPLY"
	link(split.outputs["Red"], wear_mod.inputs[0])
	wear_bias = nt.nodes.new("ShaderNodeMapRange")
	wear_bias.inputs["From Min"].default_value = 0.28
	wear_bias.inputs["From Max"].default_value = 0.75
	wear_bias.inputs["To Min"].default_value = 0.12
	wear_bias.inputs["To Max"].default_value = 1.0
	link(n_wear.outputs["Fac"], wear_bias.inputs["Value"])
	link(wear_bias.outputs["Result"], wear_mod.inputs[1])

	rim_dark = tuple(float(x) for x in palette["rim_dark"]) + (1.0,)
	metal_hi = tuple(float(x) for x in palette["metal_hi"]) + (1.0,)
	metal_lo = tuple(float(x) for x in palette["metal_lo"]) + (1.0,)

	# Base paint -> darkened worn rim/hoop paint -> tiny chipped bare-steel specks on rims -> crevice grime
	col = mix("MIX", wear_mod.outputs["Value"], paint, rim_dark)
	chip_mul = nt.nodes.new("ShaderNodeMath")
	chip_mul.operation = "MULTIPLY"
	link(split.outputs["Red"], chip_mul.inputs[0])
	link(n_fine.outputs["Fac"], chip_mul.inputs[1])
	chip_ramp = nt.nodes.new("ShaderNodeMapRange")
	chip_ramp.inputs["From Min"].default_value = 0.56
	chip_ramp.inputs["From Max"].default_value = 0.65
	link(chip_mul.outputs["Value"], chip_ramp.inputs["Value"])
	col = mix("MIX", chip_ramp.outputs["Result"], col, metal_lo)

	grime_mul = nt.nodes.new("ShaderNodeMath")
	grime_mul.operation = "MULTIPLY"
	link(split.outputs["Blue"], grime_mul.inputs[0])
	grime_mul.inputs[1].default_value = 0.50
	col = mix("MULTIPLY", grime_mul.outputs["Value"], col, (0.46, 0.34, 0.30, 1.0))

	# Bare metal threaded bungs (Wear.G): clean galvanized steel with dark thread grooves
	metal_col = mix("MIX", n_fine.outputs["Fac"], metal_lo, metal_hi)
	metal_col = mix("MULTIPLY", split.outputs["Blue"], metal_col, (0.42, 0.40, 0.38, 1.0))
	col = mix("MIX", split.outputs["Green"], col, metal_col)
	link(col, bsdf.inputs["Base Color"])

	# Fine scratch + subtle sheet-metal paint micro-bump
	sbw = nt.nodes.new("ShaderNodeRGBToBW")
	link(scratch, sbw.inputs[0])
	inv_s = nt.nodes.new("ShaderNodeMath")
	inv_s.operation = "MULTIPLY"
	link(sbw.outputs[0], inv_s.inputs[0])
	inv_s.inputs[1].default_value = -1.0
	bump_s = nt.nodes.new("ShaderNodeBump")
	bump_s.inputs["Strength"].default_value = 0.22
	bump_s.inputs["Distance"].default_value = 0.0015
	link(inv_s.outputs[0], bump_s.inputs["Height"])

	bump_m = nt.nodes.new("ShaderNodeBump")
	bump_m.inputs["Strength"].default_value = 0.05
	bump_m.inputs["Distance"].default_value = 0.0012
	link(n_fine.outputs["Fac"], bump_m.inputs["Height"])
	link(bump_s.outputs[0], bump_m.inputs["Normal"])
	link(bump_m.outputs[0], bsdf.inputs["Normal"])

	ob.data.materials.append(mat)
	return mat


def _build_low_parts():
	"""Build low-poly barrel body + two low-poly bungs with clean, non-overlapping UVs (< 900 tris total)."""
	segs = 26  # 868 tris total

	# Profile of outer wall + chimes + both big hoops (15 rings = 14 strips)
	wall_prof = [
		(0.295, 0.000),      # 0: bottom outer edge
		(R_BOT_RIM, 0.012),  # 1: bottom chime crest
		(R_BODY, 0.026),     # 2: bottom chime top
		(R_BODY, 0.275),     # 3: lower hoop bottom base
		(R_HOOP, 0.294),     # 4: lower hoop lower crown
		(R_HOOP, 0.312),     # 5: lower hoop upper crown
		(R_BODY, 0.331),     # 6: lower hoop top base
		(R_BODY, 0.548),     # 7: upper hoop bottom base
		(R_HOOP, 0.567),     # 8: upper hoop lower crown
		(R_HOOP, 0.585),     # 9: upper hoop upper crown
		(R_BODY, 0.604),     # 10: upper hoop top base
		(R_BODY, 0.871),     # 11: top chime bottom
		(R_TOP_RIM, 0.887),  # 12: top chime crest
		(0.293, 0.900),      # 13: top chime lip
		(0.281, Z_LID),      # 14: inner rim drop to recessed lid
	]
	arc = [0.0]
	for (r0, z0), (r1, z1) in zip(wall_prof, wall_prof[1:]):
		arc.append(arc[-1] + math.hypot(r1 - r0, z1 - z0))
	arc = [a / arc[-1] for a in arc]

	def make_part(name, builders):
		mesh = bpy.data.meshes.new(name)
		verts, tris, loop_uvs = [], [], []
		for fn in builders:
			fn(verts, tris, loop_uvs)
		mesh.from_pydata(verts, [], tris)
		mesh.update()
		uv = mesh.uv_layers.new(name="UVMap")
		uv.data.foreach_set("uv", np.asarray(loop_uvs, np.float32).ravel())
		mesh.shade_smooth()
		ob = bpy.data.objects.new(name, mesh)
		bpy.context.collection.objects.link(ob)
		return ob

	def add_wall(verts, tris, loop_uvs):
		# Main barrel wall strip: u = 0.015..0.985, v = 0.015..0.605
		base = len(verts)
		v0, v1 = 0.015, 0.605
		u0, u1 = 0.015, 0.985
		for k, (r, z) in enumerate(wall_prof):
			for i in range(segs):
				a = math.pi * 0.5 + (i / segs) * 2.0 * math.pi
				verts.append((r * math.cos(a), r * math.sin(a), z))
		for k in range(len(wall_prof) - 1):
			va, vb = v0 + (v1 - v0) * arc[k], v0 + (v1 - v0) * arc[k + 1]
			for i in range(segs):
				j = (i + 1) % segs
				ua = u0 + (u1 - u0) * (i / segs)
				ub = u0 + (u1 - u0) * ((i + 1) / segs)
				i00 = base + k * segs + i
				i01 = base + k * segs + j
				i10 = base + (k + 1) * segs + i
				i11 = base + (k + 1) * segs + j
				tris.append((i00, i01, i11))
				loop_uvs.extend([(ua, va), (ub, va), (ub, vb)])
				tris.append((i00, i11, i10))
				loop_uvs.extend([(ua, va), (ub, vb), (ua, vb)])

	def add_lid(verts, tris, loop_uvs):
		# Top recessed lid disc: centre (0.19, 0.81), radius 0.165 (v = 0.645..0.975, u = 0.025..0.355)
		uc, vc, ur = 0.19, 0.81, 0.165
		center = len(verts)
		verts.append((0.0, 0.0, Z_LID + 0.002))
		ring = len(verts)
		for i in range(segs):
			a = math.pi * 0.5 + (i / segs) * 2.0 * math.pi
			verts.append((0.281 * math.cos(a), 0.281 * math.sin(a), Z_LID))
		for i in range(segs):
			j = (i + 1) % segs
			ai = math.pi * 0.5 + (i / segs) * 2.0 * math.pi
			aj = math.pi * 0.5 + ((i + 1) / segs) * 2.0 * math.pi
			tris.append((center, ring + i, ring + j))
			loop_uvs.extend([
				(uc, vc),
				(uc + ur * math.cos(ai), vc + ur * math.sin(ai)),
				(uc + ur * math.cos(aj), vc + ur * math.sin(aj)),
			])

	def add_bottom(verts, tris, loop_uvs):
		# Bottom cap disc: centre (0.515, 0.845), radius 0.125 (v = 0.720..0.970, u = 0.390..0.640)
		uc, vc, ur = 0.515, 0.845, 0.125
		ring = len(verts)
		uvs = []
		for i in range(segs):
			a = math.pi * 0.5 + (i / segs) * 2.0 * math.pi
			verts.append((0.295 * math.cos(a), 0.295 * math.sin(a), 0.0))
			uvs.append((uc + ur * math.cos(a), vc + ur * math.sin(a)))
		for i in range(1, segs - 1):
			tris.append((ring, ring + i + 1, ring + i))
			loop_uvs.extend([uvs[0], uvs[i + 1], uvs[i]])

	def add_big_bung(verts, tris, loop_uvs):
		# 10-sided bare-metal bung with real recessed hollow interior (68 tris).
		bx, by, ro, bh = BIG_BUNG
		ri = ro * 0.74
		n = 10
		# Outer cylindrical wall: u = 0.69..0.98, v = 0.630..0.680
		base = len(verts)
		for z in (Z_LID - 0.0005, Z_LID + bh):
			for i in range(n):
				a = (i / n) * 2.0 * math.pi
				verts.append((bx + ro * math.cos(a), by + ro * math.sin(a), z))
		for i in range(n):
			j = (i + 1) % n
			ua, ub = 0.69 + 0.29 * (i / n), 0.69 + 0.29 * ((i + 1) / n)
			i00, i01, i10, i11 = base + i, base + j, base + n + i, base + n + j
			tris.append((i00, i01, i11))
			loop_uvs.extend([(ua, 0.630), (ub, 0.630), (ub, 0.680)])
			tris.append((i00, i11, i10))
			loop_uvs.extend([(ua, 0.630), (ub, 0.680), (ua, 0.680)])
		# Inner recessed cylindrical wall (inward-facing winding!): u = 0.69..0.98, v = 0.705..0.745
		in_base = len(verts)
		for z in (Z_LID + bh, Z_LID + 0.003):
			for i in range(n):
				a = (i / n) * 2.0 * math.pi
				verts.append((bx + ri * math.cos(a), by + ri * math.sin(a), z))
		for i in range(n):
			j = (i + 1) % n
			ua, ub = 0.69 + 0.29 * (i / n), 0.69 + 0.29 * ((i + 1) / n)
			i00, i01, i10, i11 = in_base + i, in_base + j, in_base + n + i, in_base + n + j
			# z goes downward from i00 -> i10, so (i00, i01, i11) has normal pointing INWARD toward bung axis!
			tris.append((i00, i01, i11))
			loop_uvs.extend([(ua, 0.705), (ub, 0.705), (ub, 0.745)])
			tris.append((i00, i11, i10))
			loop_uvs.extend([(ua, 0.705), (ub, 0.745), (ua, 0.745)])
		# Top metal lip + recessed plug floor: disc at (0.875, 0.875), r = 0.098 (v = 0.777..0.973, u = 0.777..0.973)
		uc, vc = 0.875, 0.875
		r_top_out = len(verts)
		for i in range(n):
			a = (i / n) * 2.0 * math.pi
			verts.append((bx + ro * math.cos(a), by + ro * math.sin(a), Z_LID + bh))
		r_top_in = len(verts)
		for i in range(n):
			a = (i / n) * 2.0 * math.pi
			verts.append((bx + ri * math.cos(a), by + ri * math.sin(a), Z_LID + bh))
		for i in range(n):
			j = (i + 1) % n
			ai, aj = (i / n) * 2.0 * math.pi, ((i + 1) / n) * 2.0 * math.pi
			u_o = (uc + 0.098 * math.cos(ai), vc + 0.098 * math.sin(ai))
			u_oj = (uc + 0.098 * math.cos(aj), vc + 0.098 * math.sin(aj))
			u_i = (uc + 0.072 * math.cos(ai), vc + 0.072 * math.sin(ai))
			u_ij = (uc + 0.072 * math.cos(aj), vc + 0.072 * math.sin(aj))
			tris.append((r_top_out + i, r_top_out + j, r_top_in + j))
			loop_uvs.extend([u_o, u_oj, u_ij])
			tris.append((r_top_out + i, r_top_in + j, r_top_in + i))
			loop_uvs.extend([u_o, u_ij, u_i])
		# Inner plug floor cap (separate from lip with margin: radius 0.052 inside 0.072)
		fl = len(verts)
		f_uvs = []
		for i in range(n):
			a = (i / n) * 2.0 * math.pi
			verts.append((bx + ri * math.cos(a), by + ri * math.sin(a), Z_LID + 0.003))
			f_uvs.append((uc + 0.052 * math.cos(a), vc + 0.052 * math.sin(a)))
		for i in range(1, n - 1):
			tris.append((fl, fl + i, fl + i + 1))
			loop_uvs.extend([f_uvs[0], f_uvs[i], f_uvs[i + 1]])

	def add_small_bung(verts, tris, loop_uvs):
		# 8-sided small bare-metal bung (22 tris).
		bx, by, ro, bh = SML_BUNG
		n = 8
		# Side wall strip: u = 0.39..0.64, v = 0.630..0.680 (cleanly below bottom cap which starts at v = 0.720!)
		base = len(verts)
		for z in (Z_LID - 0.0005, Z_LID + bh):
			for i in range(n):
				a = (i / n) * 2.0 * math.pi
				verts.append((bx + ro * math.cos(a), by + ro * math.sin(a), z))
		for i in range(n):
			j = (i + 1) % n
			ua, ub = 0.39 + 0.25 * (i / n), 0.39 + 0.25 * ((i + 1) / n)
			i00, i01, i10, i11 = base + i, base + j, base + n + i, base + n + j
			tris.append((i00, i01, i11))
			loop_uvs.extend([(ua, 0.630), (ub, 0.630), (ub, 0.680)])
			tris.append((i00, i11, i10))
			loop_uvs.extend([(ua, 0.630), (ub, 0.680), (ua, 0.680)])
		# Top cap disc: centre (0.710, 0.900), radius 0.045 (u = 0.665..0.755, v = 0.855..0.945 — zero overlap!)
		uc, vc, ur = 0.710, 0.900, 0.045
		cap = len(verts)
		c_uvs = []
		for i in range(n):
			a = (i / n) * 2.0 * math.pi
			verts.append((bx + ro * math.cos(a), by + ro * math.sin(a), Z_LID + bh))
			c_uvs.append((uc + ur * math.cos(a), vc + ur * math.sin(a)))
		for i in range(1, n - 1):
			tris.append((cap, cap + i, cap + i + 1))
			loop_uvs.extend([c_uvs[0], c_uvs[i], c_uvs[i + 1]])

	low_body = make_part("LowBody", [add_wall, add_lid, add_bottom])
	low_bungs = make_part("LowBungs", [add_big_bung, add_small_bung])
	low_full = make_part("SM_Barrel", [add_wall, add_lid, add_bottom, add_big_bung, add_small_bung])
	return low_body, low_bungs, low_full


def _spread(a, hit, pixels=16):
	"""Dilate baked pixels past UV island edges so mipmaps never bleed background colour."""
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
	if (~hit).any() and hit.any():
		a[~hit] = a[hit].mean(0)
	return a


def _bake_pass(sources, target, cage_extrusion, max_ray_distance, tag):
	"""Bake DIFFUSE(color), AO, and NORMAL from selected sources onto active target."""
	mat = bpy.data.materials.new("Bake_%s" % tag)
	mat.use_nodes = True
	target.data.materials.clear()
	target.data.materials.append(mat)
	nt = mat.node_tree
	node = nt.nodes.new("ShaderNodeTexImage")
	nt.nodes.active = node

	bpy.ops.object.select_all(action="DESELECT")
	for s in sources:
		s.select_set(True)
	target.select_set(True)
	bpy.context.view_layer.objects.active = target

	scene = bpy.context.scene
	out = {}
	for kind, samples in (("DIFFUSE", 8), ("AO", 64), ("NORMAL", 8)):
		img = bpy.data.images.new("%s_%s" % (kind, tag), SIZE, SIZE, float_buffer=True)
		img.colorspace_settings.name = "Non-Color"
		node.image = img
		scene.cycles.samples = samples
		args = dict(
			type=kind,
			use_selected_to_active=True,
			cage_extrusion=cage_extrusion,
			max_ray_distance=max_ray_distance,
			margin=0,
		)
		if kind == "DIFFUSE":
			args["pass_filter"] = {"COLOR"}
		bpy.ops.object.bake(**args)
		out[kind] = np.array(img.pixels[:], np.float32).reshape(SIZE, SIZE, 4)
	hit = out["DIFFUSE"][..., :3].sum(2) > 0.01
	return out, hit


def bake_all(high_body, high_bungs, low_body, low_bungs, low_full):
	"""Two interference-free bake passes (body, then bungs) composited into one 1024x1024 diffuse + normal pair."""
	low_full.hide_render = True
	low_full.hide_viewport = True

	# Pass 1: bake high barrel body onto low barrel body (hide bungs for diffuse/normal, show them for contact AO)
	for hb in high_bungs:
		hb.hide_render = True
	low_bungs.hide_render = True
	low_body.hide_render = False
	out_b, hit_b = _bake_pass([high_body], low_body, cage_extrusion=0.014, max_ray_distance=0.040, tag="Body")
	for hb in high_bungs:
		hb.hide_render = False
	mat_ao = low_body.data.materials[0]
	node_ao = mat_ao.node_tree.nodes.active
	img_ao = bpy.data.images.new("AO_BodyFull", SIZE, SIZE, float_buffer=True)
	img_ao.colorspace_settings.name = "Non-Color"
	node_ao.image = img_ao
	bpy.ops.object.select_all(action="DESELECT")
	high_body.select_set(True)
	low_body.select_set(True)
	bpy.context.view_layer.objects.active = low_body
	bpy.context.scene.cycles.samples = 64
	bpy.ops.object.bake(type="AO", use_selected_to_active=True, cage_extrusion=0.014, max_ray_distance=0.040, margin=0)
	out_b["AO"] = np.array(img_ao.pixels[:], np.float32).reshape(SIZE, SIZE, 4)

	# Pass 2: bake high bungs onto low bungs (keep high_body visible for lid contact AO)
	low_body.hide_render = True
	low_bungs.hide_render = False
	high_body.hide_render = False
	for hb in high_bungs:
		hb.hide_render = False
	out_g, hit_g = _bake_pass(high_bungs, low_bungs, cage_extrusion=0.006, max_ray_distance=0.022, tag="Bungs")

	hit = hit_b | hit_g
	merged = {}
	for k in ("DIFFUSE", "AO", "NORMAL"):
		a = np.where(hit_g[..., None], out_g[k][..., :3], out_b[k][..., :3])
		merged[k] = _spread(a, hit, pixels=14)

	ao = np.clip(merged["AO"], 0.0, 1.0)
	colour = np.clip(merged["DIFFUSE"] * (0.45 + 0.55 * ao) ** (1.0 / 2.2), 0.0, 1.0)
	normal_gl = np.clip(merged["NORMAL"], 0.0, 1.0)
	normal_dx = normal_gl.copy()
	normal_dx[..., 1] = 1.0 - normal_dx[..., 1]  # Unreal DirectX normal map: green points down

	os.makedirs(os.path.join(OUT, "Textures"), exist_ok=True)
	for name, arr in (("T_Barrel", colour), ("T_Barrel_N", normal_dx)):
		img = bpy.data.images.new(name, SIZE, SIZE)
		img.colorspace_settings.name = "Non-Color"
		img.pixels[:] = np.dstack([arr, np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
		img.filepath_raw = os.path.join(OUT, "Textures", name + ".png")
		img.file_format = "PNG"
		img.save()

	# Dress low_full with the baked maps for preview (and clean single material slot for glTF export)
	low_full.hide_render = False
	low_full.hide_viewport = False
	mat = bpy.data.materials.new("M_Barrel")
	mat.use_nodes = True
	low_full.data.materials.clear()
	low_full.data.materials.append(mat)
	nt = mat.node_tree
	bsdf = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED")
	bsdf.inputs["Roughness"].default_value = 0.48
	if "Specular IOR Level" in bsdf.inputs:
		bsdf.inputs["Specular IOR Level"].default_value = 0.52

	c_node = nt.nodes.new("ShaderNodeTexImage")
	c_node.image = bpy.data.images.new("PreviewC", SIZE, SIZE, float_buffer=True)
	c_node.image.colorspace_settings.name = "Non-Color"
	c_node.image.pixels[:] = np.dstack([colour ** 2.2, np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
	nt.links.new(c_node.outputs["Color"], bsdf.inputs["Base Color"])

	n_node = nt.nodes.new("ShaderNodeTexImage")
	n_node.image = bpy.data.images.new("PreviewN", SIZE, SIZE, float_buffer=True)
	n_node.image.colorspace_settings.name = "Non-Color"
	n_node.image.pixels[:] = np.dstack([normal_gl, np.ones((SIZE, SIZE), np.float32)]).astype(np.float32).ravel()
	nmap = nt.nodes.new("ShaderNodeNormalMap")
	nt.links.new(n_node.outputs["Color"], nmap.inputs["Color"])
	nt.links.new(nmap.outputs[0], bsdf.inputs["Normal"])


def export_mesh(low_full):
	os.makedirs(os.path.join(OUT, "Meshes"), exist_ok=True)
	bpy.ops.object.select_all(action="DESELECT")
	low_full.select_set(True)
	bpy.context.view_layer.objects.active = low_full
	out_path = os.path.join(OUT, "Meshes", "SM_Barrel.glb")
	bpy.ops.export_scene.gltf(
		filepath=out_path,
		export_format="GLB",
		use_selection=True,
		export_materials="PLACEHOLDER",
		export_yup=True,
	)
	tris = sum(len(p.vertices) - 2 for p in low_full.data.polygons)
	dims = tuple(round(x, 4) for x in low_full.dimensions)
	print("[barrel] SM_Barrel: %d triangles, size %s m" % (tris, dims))


def preview(low_full):
	"""Render the light mesh with its baked textures from about the same angle & framing as red_barrel.jpg."""
	from mathutils import Vector
	scene = bpy.context.scene
	for ob in scene.objects:
		ob.hide_render = (ob != low_full)
	low_full.hide_render = False

	# Light neutral studio floor (receives contact shadow like the photo)
	bpy.ops.mesh.primitive_plane_add(size=18, location=(0, 0, 0))
	ground = bpy.context.object
	gmat = bpy.data.materials.new("Ground")
	gmat.use_nodes = True
	gbsdf = next(n for n in gmat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
	gbsdf.inputs["Base Color"].default_value = (0.88, 0.88, 0.88, 1.0)
	gbsdf.inputs["Roughness"].default_value = 0.92
	ground.data.materials.append(gmat)

	# Outdoor sun key from upper front-left + gentle opposite bounce so ribs, hoops, lid and bungs show clearly
	bpy.ops.object.light_add(type="SUN", rotation=(0.65, 0.28, -0.62))
	bpy.context.object.data.energy = 2.8
	bpy.context.object.data.angle = math.radians(3.5)
	bpy.ops.object.light_add(type="AREA", location=(2.2, -1.8, 1.6))
	fill = bpy.context.object
	fill.rotation_euler = (Vector((0, 0, 0.45)) - fill.location).to_track_quat("-Z", "Y").to_euler()
	fill.data.energy = 30.0
	fill.data.size = 1.6

	scene.world = bpy.data.worlds.new("Sky")
	scene.world.use_nodes = True
	bg = next(n for n in scene.world.node_tree.nodes if n.type == "BACKGROUND")
	bg.inputs[0].default_value = (0.34, 0.37, 0.42, 1.0)
	bg.inputs[1].default_value = 0.65

	# Match photo framing: ~16 deg pitch down so the recessed lid, raised disc and both bungs show clearly
	bpy.ops.object.camera_add(location=(0.0, -3.45, 1.46))
	cam = bpy.context.object
	cam.data.lens = 72.0
	cam.rotation_euler = (Vector((0.0, 0.0, 0.45)) - cam.location).to_track_quat("-Z", "Y").to_euler()
	scene.camera = cam
	scene.render.resolution_x, scene.render.resolution_y = 1200, 900
	scene.cycles.samples = 64
	scene.view_settings.view_transform = "Standard"
	scene.render.image_settings.file_format = "OPEN_EXR"
	scene.render.filepath = os.path.join(OUT, "preview.exr")
	bpy.ops.render.render(write_still=True)

	img = bpy.data.images.load(scene.render.filepath)
	a = np.array(img.pixels[:], np.float32).reshape(-1, 4)
	a[:, :3] = np.clip(a[:, :3], 0.0, 1.0) ** (1.0 / 2.2)
	png = bpy.data.images.new("preview", *img.size)
	png.colorspace_settings.name = "Non-Color"
	png.pixels[:] = a.ravel()
	png.filepath_raw, png.file_format = os.path.join(OUT, "preview.png"), "PNG"
	png.save()
	print("[barrel] preview.png saved")


def main():
	bpy.ops.wm.read_factory_settings(use_empty=True)
	scene = bpy.context.scene
	scene.render.engine = "CYCLES"
	scene.cycles.use_denoising = False

	palette = np.load(os.path.join(OUT, "palette.npz"))

	high_body = _lathe_mesh("HighBody", _high_body_profile(), segs=128, smooth=True, wear_col=True, cylindrical_uv=True)
	_add_subtle_sheet_waviness(high_body)
	mat = dress_high(high_body, palette)

	high_big = _high_bung("HighBigBung", *BIG_BUNG, big=True)
	high_sml = _high_bung("HighSmlBung", *SML_BUNG, big=False)
	for hb in (high_big, high_sml):
		hb.data.materials.append(mat)

	low_body, low_bungs, low_full = _build_low_parts()
	bake_all(high_body, [high_big, high_sml], low_body, low_bungs, low_full)
	export_mesh(low_full)
	if "--preview" in sys.argv:
		preview(low_full)
	print("[barrel] DONE")


if __name__ == "__main__":
	make_tiles() if bpy is None else main()
