#!/usr/bin/env python3
"""Procedural 3D multiplayer character parts & textures (tools/build-character.sh -> /Game/Character).

Two stages, seeded and reproducible (zero downloaded art):
  1. python3 tools/art/character.py
       Generates small (<= 512 px) stylized textures in SourceArt/Generated/Character/Textures/:
         - T_CharSkinShade.png (256x256): subtle head/neck/ear ambient shading
         - T_CharFace_0..7.png without 3 (512x512 RGBA): 7 crisp expressive faces (alpha blends features over any SkinColor)
         - T_CharOutfit_0..4_Base.png & _Zone.png (256x256): cloth weave, folds, trim, boots + RGB tint zones
         - T_CharHelmet_Base.png & _Zone.png (256x256): brushed shell, trim, straps + RGB tint zones
         - T_CharMask_1..7_Base.png & _Zone.png (256x256): detailed mask textures
  2. blender -b --factory-startup -P tools/art/character.py -- [--preview]
       Models all modular articulated parts in SourceArt/Generated/Character/Meshes/*.glb:
         - SM_Char_Head (pivot at neck z=1.50 m, sculpted nose/ears/brow/jaw/neck)
         - SM_Char_Pelvis_0..4 (pivot at waist z=0.88 m, uses LegMat so trouser hips/waist match legs!)
         - SM_Char_Torso_0..4 (pivot at waist z=0.88 m, distinct silhouettes per outfit)
         - SM_Char_UpperArm{L,R}_0..4 (pivot at shoulder z=1.38 m, extends -Z to elbow -0.28 m)
         - SM_Char_Forearm{L,R}_0..4 (pivot at elbow, extends -Z to fist/grip -0.27 m)
         - SM_Char_Thigh{L,R}_0..4 (pivot at hip z=0.88 m, extends -Z to knee -0.41 m)
         - SM_Char_Shin{L,R}_0..4 (pivot at knee z=0.47 m, extends -Z to sole -0.47 m)
         - SM_Char_Helmet_0..4 (pivot at neck z=1.50 m, inner clearance >= head+18 mm, open front Z>=+0.205)
         - SM_Char_Mask_1..7 (pivot at neck z=1.50 m, fits every face & under every helmet without clipping)

Coordinate system: Blender +X = forward, +Y = character LEFT, +Z = up, 1 unit = 1 m.
glTF export (export_yup=True) -> UE5 Interchange maps (x, y, z) -> UE (x*100, -y*100, z*100):
  UE +X = forward, UE -Y = character LEFT, UE +Y = character RIGHT, UE +Z = up.
"""
import math
import os
import sys

import numpy as np

try:
	import bpy
	import bmesh
	from mathutils import Matrix, Vector
except ImportError:
	bpy = None

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Character")
TEX_DIR = os.path.join(OUT, "Textures")
MESH_DIR = os.path.join(OUT, "Meshes")

# Joint dimensions (keep in step with Player/CharacterFigure.cpp!)
Z_PELVIS = 0.88
HIP_Y = 0.094
THIGH_LEN = 0.41
SHIN_LEN = 0.47          # knee 0.47 -> sole 0.00
SHOULDER_Z = 1.38
SHOULDER_Y = 0.198       # natural anatomical shoulder width seamlessly joining upper torso
UPPER_ARM_LEN = 0.28
FOREARM_LEN = 0.27       # elbow -> fist grip center
NECK_Z = 1.465           # sturdy natural neck height (head sits solidly on athletic shoulders)
HEAD_CENTER_LOCAL_Z = 0.15
HEAD_SCALE = 1.08        # heroic head-to-body ratio applied uniformly to head, all helmets & all masks!

NUM_OUTFITS = 5
NUM_FACES = 8
NUM_MASKS = 7   # 1..7 (0 = None)
NUM_HELMETS = 5


def log(msg):
	print("[character] " + msg)


# ==============================================================================
# STEP 1: PROCEDURAL TEXTURES (PIL + numpy, system Python)
# ==============================================================================

def _uv_grid(w, h):
	u = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]
	v = np.linspace(1.0, 0.0, h, dtype=np.float32)[:, None]
	return u, v


def _save_img(arr, path, mode="RGB"):
	from PIL import Image
	os.makedirs(os.path.dirname(path), exist_ok=True)
	img = Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), mode=mode)
	img.save(path, optimize=True)


def _noise2d(h, w, seed, freq=16):
	rng = np.random.default_rng(seed)
	gh, gw = max(2, freq), max(2, freq)
	grid = rng.uniform(0.0, 1.0, (gh, gw)).astype(np.float32)
	from PIL import Image
	img = Image.fromarray((grid * 255).astype(np.uint8), mode="L").resize((w, h), Image.Resampling.BILINEAR)
	return np.asarray(img, dtype=np.float32) / 255.0


def make_skin_shade():
	"""256x256 subtle anatomical head/neck/ear ambient shading (multiplied by SkinColor)."""
	s = 256
	u, v = _uv_grid(s, s)
	shade = np.full((s, s), 0.96, dtype=np.float32)
	for ex in (0.415, 0.585):
		d = ((u - ex) / 0.062) ** 2 + ((v - 0.575) / 0.044) ** 2
		shade -= 0.09 * np.exp(-d * 1.7)
	dn = ((u - 0.50) / 0.042) ** 2 + ((v - 0.435) / 0.028) ** 2
	shade -= 0.08 * np.exp(-dn * 2.0)
	# Soft cheek contours
	for cx in (0.34, 0.66):
		dc = ((u - cx) / 0.08) ** 2 + ((v - 0.36) / 0.09) ** 2
		shade -= 0.05 * np.exp(-dc * 1.5)
	neck = np.clip((0.20 - v) / 0.16, 0.0, 1.0)
	shade -= 0.10 * neck
	fine = (_noise2d(s, s, 101, 48) - 0.5) * 0.025
	shade = np.clip(shade + fine, 0.72, 1.0)
	rgb = np.stack([shade, shade * 0.985, shade * 0.975], axis=-1)
	_save_img(rgb, os.path.join(TEX_DIR, "T_CharSkinShade.png"), "RGB")


def _draw_face(face_idx):
	"""Draw one 512x512 RGBA stylized action-hero face overlay (alpha=0 = pure skin, alpha>0 = crisp features)."""
	from PIL import Image, ImageDraw, ImageFilter

	S = 512
	W = 1024
	img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
	draw = ImageDraw.Draw(img, "RGBA")

	def pt(u, v):
		return (u * W, (1.0 - v) * W)

	def box(u0, v0, u1, v1):
		x0, y1 = pt(u0, v0)
		x1, y0 = pt(u1, v1)
		return [min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)]

	eye_colors = [
		(78, 52, 32),    # 0 CLASSIC: brown
		(102, 72, 38),   # 1 BEARDED: hazel
		(82, 106, 124),  # 2 SCARRED: steel grey
		(44, 146, 72),   # 3 SMIRK: emerald green
		(46, 140, 218),  # 4 WARPAINT: ice blue
		(112, 74, 40),   # 5 MOUSTACHE: chestnut
		(168, 108, 38),  # 6 FRECKLES: warm amber
		(62, 36, 26),    # 7 FIERCE: dark espresso
	]
	brow_colors = [
		(38, 28, 22),
		(32, 24, 18),
		(50, 42, 38),
		(34, 24, 18),
		(24, 22, 22),
		(82, 50, 28),
		(132, 72, 36),
		(22, 18, 18),
	]

	# --- 1. Soft under-layer (stubble, freckles, warpaint) ---
	soft = Image.new("RGBA", (W, W), (0, 0, 0, 0))
	sdraw = ImageDraw.Draw(soft, "RGBA")

	if face_idx in (2, 7):
		# Natural contoured jaw stubble (follows jawline cleanly instead of a big round blob)
		alpha = 95 if face_idx == 2 else 130
		col = (34, 28, 26, alpha)
		sdraw.polygon([
			pt(0.32, 0.39), pt(0.39, 0.365), pt(0.45, 0.375), pt(0.55, 0.375), pt(0.61, 0.365), pt(0.68, 0.39),
			pt(0.69, 0.27), pt(0.63, 0.19), pt(0.50, 0.155), pt(0.37, 0.19), pt(0.31, 0.27),
		], fill=col)
		sdraw.ellipse(box(0.42, 0.295, 0.58, 0.360), fill=(0, 0, 0, 0))
		soft = soft.filter(ImageFilter.GaussianBlur(radius=16))
		rng = np.random.default_rng(700 + face_idx)
		sdraw2 = ImageDraw.Draw(soft, "RGBA")
		for _ in range(700):
			su = float(rng.normal(0.50, 0.085))
			sv = float(rng.uniform(0.17, 0.37))
			if ((su - 0.50) / 0.17) ** 2 + ((sv - 0.27) / 0.11) ** 2 <= 1.0:
				if not (0.42 < su < 0.58 and 0.295 < sv < 0.355):
					x, y = pt(su, sv)
					sdraw2.ellipse([x - 2, y - 2, x + 2, y + 2], fill=(24, 20, 18, 125))

	if face_idx == 6:
		# Warm freckles across nose bridge & cheeks + subtle rosy cheek blush
		for side in (-1.0, 1.0):
			sdraw.ellipse(box(0.50 + side * 0.10 - 0.06, 0.42, 0.50 + side * 0.10 + 0.06, 0.50), fill=(196, 98, 84, 52))
		soft = soft.filter(ImageFilter.GaussianBlur(radius=18))
		sdraw = ImageDraw.Draw(soft, "RGBA")
		rng = np.random.default_rng(606)
		for _ in range(95):
			side = rng.choice([-1.0, 1.0])
			if rng.random() < 0.28:
				fu = 0.50 + float(rng.normal(0.0, 0.03))
				fv = 0.48 + float(rng.normal(0.0, 0.02))
			else:
				fu = 0.50 + side * float(rng.uniform(0.055, 0.155))
				fv = 0.465 + float(rng.normal(0.0, 0.030))
			r = float(rng.uniform(2.8, 5.0))
			x, y = pt(fu, fv)
			sdraw.ellipse([x - r, y - r, x + r, y + r], fill=(138, 72, 36, 165))
		soft = soft.filter(ImageFilter.GaussianBlur(radius=1.2))

	if face_idx == 4:
		# Bold tactical camo warpaint stripes across cheekbones & bridge of nose
		paint_dark = (22, 26, 22, 232)
		paint_olive = (52, 74, 38, 220)
		for side in (-1.0, 1.0):
			p1 = [pt(0.50 + side * 0.035, 0.522), pt(0.50 + side * 0.175, 0.505),
				pt(0.50 + side * 0.185, 0.468), pt(0.50 + side * 0.042, 0.484)]
			sdraw.polygon(p1, fill=paint_dark)
			p2 = [pt(0.50 + side * 0.052, 0.456), pt(0.50 + side * 0.170, 0.438),
				pt(0.50 + side * 0.165, 0.408), pt(0.50 + side * 0.056, 0.426)]
			sdraw.polygon(p2, fill=paint_olive)
		sdraw.polygon([pt(0.455, 0.524), pt(0.545, 0.524), pt(0.540, 0.494), pt(0.460, 0.494)], fill=paint_dark)
		sdraw.polygon([pt(0.486, 0.695), pt(0.514, 0.695), pt(0.510, 0.600), pt(0.490, 0.600)], fill=paint_olive)
		soft = soft.filter(ImageFilter.GaussianBlur(radius=2.0))

	img = Image.alpha_composite(img, soft)
	draw = ImageDraw.Draw(img, "RGBA")

	# --- 2. Beard / Goatee / Moustache ---
	if face_idx == 1:
		beard_dark = (32, 22, 16, 248)
		beard_mid = (58, 40, 28, 225)
		pts = [
			pt(0.29, 0.44), pt(0.33, 0.39), pt(0.39, 0.365), pt(0.44, 0.362),
			pt(0.56, 0.362), pt(0.61, 0.365), pt(0.67, 0.39), pt(0.71, 0.44),
			pt(0.72, 0.32), pt(0.68, 0.21), pt(0.59, 0.135), pt(0.50, 0.115),
			pt(0.41, 0.135), pt(0.32, 0.21), pt(0.28, 0.32),
		]
		draw.polygon(pts, fill=beard_dark)
		rng = np.random.default_rng(111)
		for _ in range(180):
			bu = float(rng.uniform(0.32, 0.68))
			bv = float(rng.uniform(0.145, 0.375))
			if ((bu - 0.50) / 0.20) ** 2 + ((bv - 0.27) / 0.14) ** 2 < 0.90:
				x0, y0 = pt(bu, bv)
				x1, y1 = pt(bu + (bu - 0.50) * 0.04, bv - 0.030)
				draw.line([x0, y0, x1, y1], fill=beard_mid, width=4)
		draw.polygon([
			pt(0.395, 0.345), pt(0.45, 0.386), pt(0.50, 0.380), pt(0.55, 0.386), pt(0.605, 0.345),
			pt(0.585, 0.328), pt(0.50, 0.352), pt(0.415, 0.328)
		], fill=(46, 32, 22, 250))

	if face_idx == 3:
		draw.polygon([
			pt(0.448, 0.270), pt(0.552, 0.270), pt(0.542, 0.198), pt(0.50, 0.175), pt(0.458, 0.198)
		], fill=(34, 24, 18, 240))
		draw.ellipse(box(0.478, 0.270, 0.522, 0.296), fill=(44, 32, 24, 225))

	if face_idx == 5:
		stache = (72, 42, 22, 250)
		stache_hi = (108, 68, 38, 215)
		for side in (-1.0, 1.0):
			pts = [
				pt(0.50, 0.386), pt(0.50 + side * 0.055, 0.390), pt(0.50 + side * 0.115, 0.364),
				pt(0.50 + side * 0.145, 0.382), pt(0.50 + side * 0.132, 0.346),
				pt(0.50 + side * 0.095, 0.338), pt(0.50 + side * 0.045, 0.350), pt(0.50, 0.354),
			]
			draw.polygon(pts, fill=stache)
			draw.line([pt(0.50 + side * 0.015, 0.375), pt(0.50 + side * 0.085, 0.364), pt(0.50 + side * 0.128, 0.367)],
				fill=stache_hi, width=5)

	# --- 3. Confident Action-Hero Almond Eyes (upper lid overlaps top of iris -> natural, NEVER wide-eyed!) ---
	eye_y = 0.568
	eye_w = 0.048
	eye_h = 0.023 if face_idx not in (2, 7) else 0.019
	iris_col = eye_colors[face_idx]

	# Draw eyes on a separate layer and clip them cleanly to almond eye shapes!
	eye_layer = Image.new("RGBA", (W, W), (0, 0, 0, 0))
	edraw = ImageDraw.Draw(eye_layer, "RGBA")
	mask_layer = Image.new("L", (W, W), 0)
	mdraw = ImageDraw.Draw(mask_layer)

	for side in (-1.0, 1.0):
		eu = 0.50 + side * 0.086
		# Almond polygon for eye opening
		almond = [
			pt(eu - side * eye_w, eye_y - 0.002),              # inner corner
			pt(eu - side * eye_w * 0.35, eye_y + eye_h),       # upper inner arch
			pt(eu + side * eye_w * 0.35, eye_y + eye_h * 0.92),# upper outer arch
			pt(eu + side * eye_w, eye_y + 0.003),              # outer corner
			pt(eu + side * eye_w * 0.30, eye_y - eye_h * 0.85),# lower outer
			pt(eu - side * eye_w * 0.35, eye_y - eye_h * 0.82),# lower inner
		]
		mdraw.polygon(almond, fill=255)
		edraw.polygon(almond, fill=(242, 240, 236, 255))
		# Iris slightly tucked under upper eyelid (center at eye_y + 0.002, radius 0.021 > eye_h*0.85 -> natural cool gaze!)
		ir = 0.0215
		edraw.ellipse(box(eu - ir, eye_y + 0.002 - ir, eu + ir, eye_y + 0.002 + ir), fill=(*iris_col, 255))
		edraw.ellipse(box(eu - ir, eye_y + 0.002 - ir, eu + ir, eye_y + 0.002 + ir), outline=(22, 18, 16, 230), width=4)
		# Pupil
		pr = 0.0105
		edraw.ellipse(box(eu - pr, eye_y + 0.002 - pr, eu + pr, eye_y + 0.002 + pr), fill=(12, 10, 12, 255))
		# Crisp catchlight
		cr = 0.006
		edraw.ellipse(box(eu - 0.009 - cr, eye_y + 0.008 - cr, eu - 0.009 + cr, eye_y + 0.008 + cr), fill=(255, 255, 255, 250))

	eye_layer.putalpha(mask_layer)
	img = Image.alpha_composite(img, eye_layer)
	draw = ImageDraw.Draw(img, "RGBA")

	# Bold upper lash line & subtle lower rim
	for side in (-1.0, 1.0):
		eu = 0.50 + side * 0.086
		upper = [
			pt(eu - side * (eye_w + 0.004), eye_y - 0.002),
			pt(eu - side * eye_w * 0.35, eye_y + eye_h + 0.002),
			pt(eu + side * eye_w * 0.35, eye_y + eye_h * 0.94 + 0.002),
			pt(eu + side * (eye_w + 0.005), eye_y + 0.004),
		]
		draw.line(upper, fill=(20, 14, 12, 250), width=9, joint="curve")
		lower = [
			pt(eu - side * eye_w * 0.85, eye_y - 0.004),
			pt(eu, eye_y - eye_h * 0.86),
			pt(eu + side * eye_w * 0.85, eye_y - 0.001),
		]
		draw.line(lower, fill=(42, 28, 24, 160), width=4, joint="curve")

	# --- 4. Eyebrows (expressive shapes per face) ---
	bc = brow_colors[face_idx]
	b_hi = (min(255, bc[0] + 40), min(255, bc[1] + 34), min(255, bc[2] + 30), 190)
	for side in (-1.0, 1.0):
		inner_u = 0.50 + side * 0.032
		mid_u = 0.50 + side * 0.088
		outer_u = 0.50 + side * 0.142
		if face_idx == 7:
			pts = [pt(inner_u, 0.598), pt(mid_u, 0.628), pt(outer_u, 0.652),
				pt(outer_u, 0.674), pt(mid_u, 0.654), pt(inner_u, 0.624)]
		elif face_idx == 2:
			pts = [pt(inner_u, 0.606), pt(mid_u, 0.614), pt(outer_u, 0.610),
				pt(outer_u, 0.632), pt(mid_u, 0.636), pt(inner_u, 0.628)]
		elif face_idx == 3 and side < 0:
			pts = [pt(inner_u, 0.624), pt(mid_u, 0.658), pt(outer_u, 0.638),
				pt(outer_u, 0.658), pt(mid_u, 0.680), pt(inner_u, 0.644)]
		elif face_idx == 1:
			pts = [pt(inner_u, 0.612), pt(mid_u, 0.626), pt(outer_u, 0.614),
				pt(outer_u, 0.644), pt(mid_u, 0.658), pt(inner_u, 0.644)]
		elif face_idx == 6:
			pts = [pt(inner_u, 0.618), pt(mid_u, 0.638), pt(outer_u, 0.622),
				pt(outer_u, 0.640), pt(mid_u, 0.656), pt(inner_u, 0.636)]
		else:
			pts = [pt(inner_u, 0.614), pt(mid_u, 0.628), pt(outer_u, 0.618),
				pt(outer_u, 0.638), pt(mid_u, 0.650), pt(inner_u, 0.636)]
		draw.polygon(pts, fill=(*bc, 248))
		draw.line([pts[5], pts[4], pts[3]], fill=b_hi, width=3)

	# --- 5. Subtle Nose Nostrils ---
	for side in (-1.0, 1.0):
		draw.ellipse(box(0.50 + side * 0.020 - 0.010, 0.440, 0.50 + side * 0.020 + 0.010, 0.454),
			fill=(36, 22, 18, 125))
	draw.arc(box(0.472, 0.432, 0.528, 0.464), start=15, end=165, fill=(46, 28, 22, 95), width=4)

	# --- 6. Mouth ---
	if face_idx == 7:
		draw.rounded_rectangle(box(0.418, 0.298, 0.582, 0.344), radius=14, fill=(32, 14, 14, 248), outline=(22, 12, 12, 252), width=5)
		draw.rounded_rectangle(box(0.428, 0.306, 0.572, 0.336), radius=10, fill=(240, 236, 222, 252))
		draw.line([pt(0.428, 0.321), pt(0.572, 0.321)], fill=(52, 34, 30, 210), width=4)
		for tu in (0.452, 0.476, 0.500, 0.524, 0.548):
			draw.line([pt(tu, 0.306), pt(tu, 0.336)], fill=(120, 108, 96, 175), width=3)
	elif face_idx == 3:
		draw.line([pt(0.436, 0.322), pt(0.495, 0.322), pt(0.548, 0.336), pt(0.582, 0.354)],
			fill=(62, 28, 24, 245), width=9, joint="curve")
		draw.line([pt(0.448, 0.310), pt(0.535, 0.322)], fill=(152, 82, 72, 155), width=7)
	elif face_idx in (5, 6):
		draw.chord(box(0.424, 0.294, 0.576, 0.354), start=0, end=180, fill=(134, 54, 48, 240), outline=(58, 24, 22, 248), width=5)
		draw.chord(box(0.438, 0.314, 0.562, 0.350), start=0, end=180, fill=(242, 238, 228, 248))
	elif face_idx == 1:
		draw.line([pt(0.446, 0.318), pt(0.50, 0.322), pt(0.554, 0.318)], fill=(148, 78, 66, 240), width=10, joint="curve")
		draw.line([pt(0.452, 0.320), pt(0.548, 0.320)], fill=(48, 20, 18, 235), width=4)
	elif face_idx in (2, 4):
		draw.line([pt(0.430, 0.322), pt(0.50, 0.328), pt(0.570, 0.322)], fill=(54, 24, 22, 245), width=8, joint="curve")
		draw.line([pt(0.454, 0.308), pt(0.546, 0.308)], fill=(128, 68, 58, 135), width=6)
	else:
		draw.line([pt(0.432, 0.328), pt(0.476, 0.318), pt(0.524, 0.318), pt(0.568, 0.328)],
			fill=(64, 28, 24, 240), width=8, joint="curve")
		draw.line([pt(0.458, 0.305), pt(0.542, 0.305)], fill=(152, 84, 74, 145), width=7)

	# --- 7. Battle Scar (face 2: routed cleanly across outer left brow & cheek, skipping eye eyeball!) ---
	if face_idx == 2:
		# Upper brow segment
		draw.line([pt(0.592, 0.678), pt(0.614, 0.602)], fill=(118, 42, 38, 240), width=12, joint="curve")
		draw.line([pt(0.592, 0.678), pt(0.614, 0.602)], fill=(214, 136, 126, 215), width=4, joint="curve")
		# Lower cheek segment (below outer corner of eye)
		draw.line([pt(0.622, 0.542), pt(0.654, 0.422)], fill=(118, 42, 38, 240), width=12, joint="curve")
		draw.line([pt(0.622, 0.542), pt(0.654, 0.422)], fill=(214, 136, 126, 215), width=4, joint="curve")
		for su, sv in ((0.602, 0.642), (0.632, 0.502), (0.644, 0.458)):
			draw.line([pt(su - 0.015, sv - 0.005), pt(su + 0.015, sv + 0.005)], fill=(96, 34, 30, 210), width=4)

	draw.rectangle([0, int(0.86 * W), int(0.14 * W), W], fill=(0, 0, 0, 0))
	out = img.resize((S, S), Image.Resampling.LANCZOS)
	out.save(os.path.join(TEX_DIR, f"T_CharFace_{face_idx}.png"), optimize=True)


def make_outfit_textures():
	"""256x256 Base & Zone atlas per outfit."""
	s = 256
	u, v = _uv_grid(s, s)
	for idx in range(NUM_OUTFITS):
		base = np.zeros((s, s, 3), dtype=np.float32)
		zone = np.zeros((s, s, 3), dtype=np.float32)

		weave_fine = (_noise2d(s, s, 200 + idx * 10, 64) - 0.5) * 0.10
		folds = (_noise2d(s, s, 205 + idx * 10, 12) - 0.5) * 0.13
		thread = 0.03 * np.sin(u * 2.0 * math.pi * 48.0) * np.sin(v * 2.0 * math.pi * 48.0)

		q_tl = (v >= 0.5) & (u < 0.5)
		if idx == 0:
			twill = 0.032 * np.sin((u + v) * 2.0 * math.pi * 44.0)
			val = np.clip(0.89 + weave_fine * 0.8 + folds * 0.75 + twill, 0.68, 1.0)
		elif idx == 1:
			fleece = (_noise2d(s, s, 211, 24) - 0.5) * 0.14
			val = np.clip(0.86 + weave_fine * 1.1 + folds * 1.05 + fleece, 0.60, 1.0)
		elif idx == 2:
			grid = 0.018 * (np.sin(u * 2.0 * math.pi * 56.0) + np.sin(v * 2.0 * math.pi * 56.0))
			val = np.clip(0.87 + weave_fine * 0.85 + folds * 0.85 + grid, 0.64, 1.0)
		elif idx == 3:
			val = np.clip(0.93 + weave_fine * 0.35 + folds * 0.55, 0.76, 1.0)
		else:
			twill = 0.035 * np.sin((u - v) * 2.0 * math.pi * 44.0)
			val = np.clip(0.86 + weave_fine * 0.95 + folds * 0.85 + twill, 0.64, 1.0)
		for c in range(3):
			base[..., c] = np.where(q_tl, val, base[..., c])
		zone[..., 0] = np.where(q_tl, 1.0, zone[..., 0])

		q_tr = (v >= 0.5) & (u >= 0.5)
		val2 = np.clip(0.92 + weave_fine * 0.45 + folds * 0.45 + thread * 0.4, 0.76, 1.0)
		for c in range(3):
			base[..., c] = np.where(q_tr, val2, base[..., c])
		zone[..., 1] = np.where(q_tr, 1.0, zone[..., 1])

		q_bl = (v < 0.5) & (u < 0.5)
		leather = np.clip(0.88 + weave_fine * 1.2 + folds * 0.7, 0.58, 1.0)
		boot_cols = [
			(0.15, 0.13, 0.12),  # 0 sneakers & belt
			(0.18, 0.15, 0.13),  # 1 cargo boots
			(0.13, 0.12, 0.11),  # 2 combat boots & pouches
			(0.12, 0.13, 0.17),  # 3 athletic trainers
			(0.42, 0.24, 0.11),  # 4 tan leather work boots
		]
		for c in range(3):
			base[..., c] = np.where(q_bl, boot_cols[idx][c] * leather, base[..., c])
		zone[..., 2] = np.where(q_bl, 1.0, zone[..., 2])

		q_br = (v < 0.5) & (u >= 0.5)
		trim = np.clip(0.95 + weave_fine * 0.3, 0.82, 1.0)
		trim_cols = [
			(0.80, 0.82, 0.84),  # 0 steel buckle & white sneaker soles
			(0.86, 0.84, 0.80),  # 1 hoodie drawstrings
			(0.34, 0.35, 0.32),  # 2 gunmetal clips
			(0.96, 0.97, 0.99),  # 3 bright white tracksuit racing stripes
			(0.90, 0.72, 0.26),  # 4 brass overalls buckles & buttons
		]
		for c in range(3):
			base[..., c] = np.where(q_br, trim_cols[idx][c] * trim, base[..., c])
		zone[..., 2] = np.where(q_br, 1.0, zone[..., 2])

		_save_img(base, os.path.join(TEX_DIR, f"T_CharOutfit_{idx}_Base.png"), "RGB")
		_save_img(zone, os.path.join(TEX_DIR, f"T_CharOutfit_{idx}_Zone.png"), "RGB")


def make_helmet_textures():
	s = 256
	u, v = _uv_grid(s, s)
	base = np.zeros((s, s, 3), dtype=np.float32)
	zone = np.zeros((s, s, 3), dtype=np.float32)
	grain = (_noise2d(s, s, 301, 48) - 0.5) * 0.08
	scuff = (_noise2d(s, s, 302, 16) - 0.5) * 0.10

	q_tl, q_tr = (v >= 0.5) & (u < 0.5), (v >= 0.5) & (u >= 0.5)
	q_bl, q_br = (v < 0.5) & (u < 0.5), (v < 0.5) & (u >= 0.5)
	val = np.clip(0.93 + grain + scuff * 0.5, 0.76, 1.0)
	for c in range(3):
		base[..., c] = np.where(q_tl, val, base[..., c])
	zone[..., 0] = np.where(q_tl, 1.0, zone[..., 0])

	val2 = np.clip(0.86 + grain * 0.8, 0.72, 1.0)
	for c in range(3):
		base[..., c] = np.where(q_tr, val2, base[..., c])
	zone[..., 1] = np.where(q_tr, 1.0, zone[..., 1])

	for c, col in enumerate((0.11, 0.115, 0.125)):
		base[..., c] = np.where(q_bl, col * (0.9 + grain), base[..., c])
	zone[..., 2] = np.where(q_bl, 1.0, zone[..., 2])

	for c, col in enumerate((0.80, 0.78, 0.72)):
		base[..., c] = np.where(q_br, col * (0.92 + grain), base[..., c])
	zone[..., 2] = np.where(q_br, 1.0, zone[..., 2])

	_save_img(base, os.path.join(TEX_DIR, "T_CharHelmet_Base.png"), "RGB")
	_save_img(zone, os.path.join(TEX_DIR, "T_CharHelmet_Zone.png"), "RGB")


def make_mask_textures():
	from PIL import Image, ImageDraw
	s = 256
	u, v = _uv_grid(s, s)
	zone = np.zeros((s, s, 3), dtype=np.float32)
	zone[..., 2] = 1.0
	_save_img(zone, os.path.join(TEX_DIR, "T_CharMask_Zone.png"), "RGB")

	q_tl, q_tr = (v >= 0.5) & (u < 0.5), (v >= 0.5) & (u >= 0.5)
	q_bl, q_br = (v < 0.5) & (u < 0.5), (v < 0.5) & (u >= 0.5)

	# 1: Balaclava
	knit = 0.04 * np.sin(u * 2.0 * math.pi * 44.0) + (_noise2d(s, s, 401, 40) - 0.5) * 0.05
	m1 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.15, 0.16, 0.18)):
		m1[..., c] = np.where(q_tl, np.clip(col + knit, 0.06, 0.35), m1[..., c])
	mesh_pat = 0.05 * np.sin(u * 2.0 * math.pi * 32.0) * np.sin(v * 2.0 * math.pi * 32.0)
	for c, col in enumerate((0.22, 0.23, 0.25)):
		m1[..., c] = np.where(q_tr, np.clip(col + mesh_pat, 0.08, 0.36), m1[..., c])
	for c, col in enumerate((0.08, 0.085, 0.095)):
		m1[..., c] = np.where(q_bl | q_br, col, m1[..., c])
	_save_img(m1, os.path.join(TEX_DIR, "T_CharMask_1_Base.png"), "RGB")

	# 2: Gas Mask
	grain = (_noise2d(s, s, 402, 32) - 0.5) * 0.05
	m2 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.17, 0.19, 0.17)):
		m2[..., c] = np.where(q_tl, np.clip(col + grain, 0.06, 0.35), m2[..., c])
	glint = np.clip(0.40 + 0.55 * (v - 0.5) * 2.0, 0.25, 1.0)
	for c, col in enumerate((0.18, 0.68, 0.62)):
		m2[..., c] = np.where(q_tr, np.clip(col * glint, 0.08, 0.90), m2[..., c])
	for c, col in enumerate((0.09, 0.095, 0.10)):
		m2[..., c] = np.where(q_bl, col, m2[..., c])
	for c, col in enumerate((0.50, 0.52, 0.48)):
		m2[..., c] = np.where(q_br, np.clip(col + grain, 0.2, 0.72), m2[..., c])
	_save_img(m2, os.path.join(TEX_DIR, "T_CharMask_2_Base.png"), "RGB")

	# 3: Plain White Hockey Mask — matte white shell (TL), dark eye cutouts & round vent holes (BL/BR), zero red marks!
	grain3 = (_noise2d(s, s, 403, 28) - 0.5) * 0.04
	m3 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.94, 0.94, 0.93)):
		m3[..., c] = np.where(q_tl, np.clip(col + grain3, 0.80, 0.98), m3[..., c])
	for c, col in enumerate((0.05, 0.05, 0.06)):
		m3[..., c] = np.where(q_tr | q_bl, col, m3[..., c])
	for c, col in enumerate((0.12, 0.12, 0.13)):
		m3[..., c] = np.where(q_br, col, m3[..., c])
	_save_img(m3, os.path.join(TEX_DIR, "T_CharMask_3_Base.png"), "RGB")

	# 4: Bandana
	img4 = Image.new("RGB", (s, s), (168, 28, 30))
	d4 = ImageDraw.Draw(img4)
	for gy in range(0, s, 28):
		for gx in range(0, s, 28):
			ox = gx + (14 if (gy // 28) % 2 else 0)
			d4.polygon([(ox, gy - 7), (ox + 7, gy), (ox, gy + 7), (ox - 7, gy)], outline=(244, 236, 224), width=2)
			d4.ellipse([ox - 2, gy - 2, ox + 2, gy + 2], fill=(244, 236, 224))
	d4.rectangle([0, s // 2, s, s], fill=(128, 20, 24))
	for y in (s // 2 + 16, s - 20):
		d4.line([(0, y), (s, y)], fill=(242, 234, 220), width=4)
	img4.save(os.path.join(TEX_DIR, "T_CharMask_4_Base.png"), optimize=True)

	# 5: Ski Goggles
	m5 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.12, 0.13, 0.15)):
		m5[..., c] = np.where(q_tl, np.clip(col + grain, 0.05, 0.25), m5[..., c])
	sheen = np.clip(0.55 + 0.45 * np.sin((u + v) * 5.0), 0.35, 1.0)
	lens = [(0.98, 0.48, 0.08), (1.0, 0.80, 0.22)]
	for c in range(3):
		col = lens[0][c] * (1.0 - sheen * 0.5) + lens[1][c] * (sheen * 0.5)
		m5[..., c] = np.where(q_tr, np.clip(col, 0.05, 1.0), m5[..., c])
	for c, col in enumerate((0.10, 0.11, 0.13)):
		m5[..., c] = np.where(q_bl, col, m5[..., c])
	for c, col in enumerate((0.74, 0.76, 0.80)):
		m5[..., c] = np.where(q_br, col, m5[..., c])
	_save_img(m5, os.path.join(TEX_DIR, "T_CharMask_5_Base.png"), "RGB")

	# 6: Cyber Visor — matte dark titanium frame (TL), luminous ice-cyan wraparound visor (TR), black straps (BL), silver trim (BR)
	m6 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.16, 0.18, 0.22)):
		m6[..., c] = np.where(q_tl, np.clip(col + grain, 0.08, 0.30), m6[..., c])
	v_sheen = np.clip(0.55 + 0.45 * np.sin((u * 1.5 + v) * 5.0), 0.35, 1.0)
	for c, col in enumerate((0.12, 0.82, 0.98)):
		m6[..., c] = np.where(q_tr, np.clip(col * v_sheen, 0.10, 1.0), m6[..., c])
	for c, col in enumerate((0.08, 0.09, 0.11)):
		m6[..., c] = np.where(q_bl, col, m6[..., c])
	for c, col in enumerate((0.68, 0.72, 0.78)):
		m6[..., c] = np.where(q_br, np.clip(col + grain, 0.45, 0.85), m6[..., c])
	_save_img(m6, os.path.join(TEX_DIR, "T_CharMask_6_Base.png"), "RGB")

	# 7: Welding Mask — dark charred gunmetal steel shield (TL), rectangular dark green welding glass (TR),
	#    matte black harness straps (BL), brushed steel viewport bezel & rivets (BR)
	weld_grain = (_noise2d(s, s, 407, 48) - 0.5) * 0.06
	weld_scuff = (_noise2d(s, s, 408, 14) - 0.5) * 0.07
	m7 = np.zeros((s, s, 3), dtype=np.float32)
	for c, col in enumerate((0.13, 0.145, 0.16)):
		m7[..., c] = np.where(q_tl, np.clip(col + weld_grain + weld_scuff * 0.6, 0.05, 0.28), m7[..., c])
	# Dark emerald-green welding glass with crisp diagonal reflection sheen so it reads clearly as dark green glass!
	gu = (u - 0.5) * 2.0
	gv = (v - 0.5) * 2.0
	streak = np.exp(-((gu * 0.85 - gv * 0.65 - 0.08) / 0.16) ** 2)
	streak2 = 0.45 * np.exp(-((gu * 0.85 - gv * 0.65 + 0.34) / 0.10) ** 2)
	glass_r = np.clip(0.025 + 0.085 * streak + 0.04 * streak2, 0.01, 0.20)
	glass_g = np.clip(0.18 + 0.38 * streak + 0.18 * streak2, 0.08, 0.68)
	glass_b = np.clip(0.075 + 0.15 * streak + 0.07 * streak2, 0.03, 0.30)
	m7[..., 0] = np.where(q_tr, glass_r, m7[..., 0])
	m7[..., 1] = np.where(q_tr, glass_g, m7[..., 1])
	m7[..., 2] = np.where(q_tr, glass_b, m7[..., 2])
	for c, col in enumerate((0.065, 0.07, 0.078)):
		m7[..., c] = np.where(q_bl, col, m7[..., c])
	for c, col in enumerate((0.36, 0.39, 0.42)):
		m7[..., c] = np.where(q_br, np.clip(col + weld_grain * 0.8, 0.20, 0.58), m7[..., c])
	_save_img(m7, os.path.join(TEX_DIR, "T_CharMask_7_Base.png"), "RGB")


def generate_all_textures():
	os.makedirs(TEX_DIR, exist_ok=True)
	make_skin_shade()
	for i in range(NUM_FACES):
		if i != 3:  # (3 was SMIRK: taken out, user's wish; FCharacterLook::FaceTexture)
			_draw_face(i)
	make_outfit_textures()
	make_helmet_textures()
	make_mask_textures()
	log(f"textures generated in {TEX_DIR}")


# ==============================================================================
# STEP 2: BLENDER PROCEDURAL 3D MESHES (headless Blender)
# ==============================================================================

QUAD_UV = {
	"A": (0.04, 0.54, 0.46, 0.96),
	"B": (0.54, 0.54, 0.96, 0.96),
	"C": (0.04, 0.04, 0.46, 0.46),
	"D": (0.54, 0.04, 0.96, 0.46),
}


class PartBuilder:
	def __init__(self, name, pivot=(0.0, 0.0, 0.0)):
		self.name = name
		self.pivot = Vector(pivot)
		self.bm = bmesh.new()
		self.uv_layer = self.bm.loops.layers.uv.new("UVMap")

	def _map_quad_uv(self, quad, u, v):
		u0, v0, u1, v1 = QUAD_UV[quad]
		return (u0 + (u1 - u0) * max(0.0, min(1.0, u)), v0 + (v1 - v0) * max(0.0, min(1.0, v)))

	def _add_face(self, verts, quad="A", uvs=None, smooth=True):
		try:
			f = self.bm.faces.new(verts)
		except ValueError:
			return None
		f.smooth = smooth
		for i, loop in enumerate(f.loops):
			if uvs is not None:
				loop[self.uv_layer].uv = uvs[i]
			else:
				u = 0.0 if i in (0, 3) else 1.0
				v = 0.0 if i in (0, 1) else 1.0
				loop[self.uv_layer].uv = self._map_quad_uv(quad, u, v)
		return f

	def add_loft(self, rings, quad="A", cap_start=True, cap_end=True, smooth=True, reverse=False):
		n_rings = len(rings)
		n_seg = len(rings[0])
		bverts = [[self.bm.verts.new(Vector(p) - self.pivot) for p in ring] for ring in rings]
		for r in range(n_rings - 1):
			v0, v1 = r / max(1, n_rings - 1), (r + 1) / max(1, n_rings - 1)
			for s in range(n_seg):
				sn = (s + 1) % n_seg
				u0, u1 = s / n_seg, (s + 1) / n_seg
				vs = [bverts[r][s], bverts[r][sn], bverts[r + 1][sn], bverts[r + 1][s]]
				uvs = [self._map_quad_uv(quad, u0, v0), self._map_quad_uv(quad, u1, v0),
					self._map_quad_uv(quad, u1, v1), self._map_quad_uv(quad, u0, v1)]
				if reverse:
					vs.reverse()
					uvs.reverse()
				self._add_face(vs, quad, uvs, smooth=smooth)
		if cap_start:
			ctr = sum((Vector(p) for p in rings[0]), Vector()) / n_seg
			cv = self.bm.verts.new(ctr - self.pivot)
			for s in range(n_seg):
				sn = (s + 1) % n_seg
				vs = [bverts[0][sn], bverts[0][s], cv]
				if reverse:
					vs.reverse()
				self._add_face(vs, quad, [self._map_quad_uv(quad, 0.5, 0.5)] * 3, smooth=smooth)
		if cap_end:
			ctr = sum((Vector(p) for p in rings[-1]), Vector()) / n_seg
			cv = self.bm.verts.new(ctr - self.pivot)
			for s in range(n_seg):
				sn = (s + 1) % n_seg
				vs = [bverts[-1][s], bverts[-1][sn], cv]
				if reverse:
					vs.reverse()
				self._add_face(vs, quad, [self._map_quad_uv(quad, 0.5, 0.5)] * 3, smooth=smooth)

	def add_ellipsoid(self, center, radii, segs=10, rings=6, quad="A", rot=None, smooth=True):
		cx, cy, cz = center
		rx, ry, rz = radii
		rot_m = rot if rot is not None else Matrix.Identity(3)
		ring_pts = []
		for i in range(1, rings):
			phi = math.pi * i / rings
			lz = rz * math.cos(phi)
			sp = math.sin(phi)
			ring = []
			for j in range(segs):
				th = 2.0 * math.pi * j / segs
				p = rot_m @ Vector((rx * sp * math.cos(th), ry * sp * math.sin(th), lz))
				ring.append((cx + p.x, cy + p.y, cz + p.z))
			ring_pts.append(ring)
		if len(ring_pts) >= 2:
			self.add_loft(ring_pts, quad=quad, cap_start=True, cap_end=True, smooth=smooth, reverse=True)

	def add_box(self, center, size, quad="A", rot=None, bevel=0.0, smooth=False):
		sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
		rot_m = rot if rot is not None else Matrix.Identity(3)
		c = Vector(center)
		if bevel > 0.0:
			b = min(bevel, sx * 0.45, sy * 0.45, sz * 0.45)
			rings = []
			for z, shrink in ((-sz, b), (-sz + b, 0.0), (sz - b, 0.0), (sz, b)):
				dx, dy = sx - shrink, sy - shrink
				pts = [
					(dx, -dy + b * 0.5, z), (dx, dy - b * 0.5, z),
					(dx - b * 0.5, dy, z), (-dx + b * 0.5, dy, z),
					(-dx, dy - b * 0.5, z), (-dx, -dy + b * 0.5, z),
					(-dx + b * 0.5, -dy, z), (dx - b * 0.5, -dy, z),
				]
				rings.append([tuple(c + rot_m @ Vector(p)) for p in pts])
			self.add_loft(rings, quad=quad, cap_start=True, cap_end=True, smooth=smooth)
			return
		corners = [
			(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
			(-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz),
		]
		bv = [self.bm.verts.new(c + rot_m @ Vector(p) - self.pivot) for p in corners]
		for fi in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7)):
			self._add_face([bv[k] for k in fi], quad=quad, smooth=smooth)

	def add_cylinder(self, p0, p1, r0, r1=None, segs=10, quad="A", cap0=True, cap1=True, smooth=True):
		if r1 is None:
			r1 = r0
		v0, v1 = Vector(p0), Vector(p1)
		axis = v1 - v0
		if axis.length < 1e-6:
			return
		z = axis.normalized()
		ref = Vector((1, 0, 0)) if abs(z.x) < 0.8 else Vector((0, 1, 0))
		x = z.cross(ref).normalized()
		y = z.cross(x).normalized()
		rings = []
		for pos, rad in ((v0, r0), (v1, r1)):
			rings.append([tuple(pos + x * (rad * math.cos(2 * math.pi * s / segs)) + y * (rad * math.sin(2 * math.pi * s / segs))) for s in range(segs)])
		self.add_loft(rings, quad=quad, cap_start=cap0, cap_end=cap1, smooth=smooth)

	def add_oval_profile(self, slices, segs=14, quad="A", cap_start=True, cap_end=True, smooth=True):
		rings = []
		for sl in slices:
			cx, cy, z, rx, ry = sl[:5]
			rings.append([(cx + rx * math.cos(2 * math.pi * s / segs), cy + ry * math.sin(2 * math.pi * s / segs), z) for s in range(segs)])
		self.add_loft(rings, quad=quad, cap_start=cap_start, cap_end=cap_end, smooth=smooth)

	def scale_about(self, center, factor):
		"""Uniformly scale all vertices around a pivot point (keeps head/mask/helmet clearances exact!)."""
		c = Vector(center)
		for v in self.bm.verts:
			v.co = c + (v.co - c) * factor

	def finish(self, mat_name="M_Char"):
		bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
		mesh = bpy.data.meshes.new(self.name)
		self.bm.to_mesh(mesh)
		self.bm.free()
		if mat_name not in bpy.data.materials:
			m = bpy.data.materials.new(mat_name)
		mesh.materials.append(bpy.data.materials[mat_name])
		obj = bpy.data.objects.new(self.name, mesh)
		bpy.context.scene.collection.objects.link(obj)
		return obj


# ------------------------------------------------------------------ HEAD

def head_surface_point(theta, phi):
	sp, cp = math.sin(phi), math.cos(phi)
	ct, st = math.cos(theta), math.sin(theta)
	rx, ry, rz = 0.102, 0.088, 0.125
	x, y, z = rx * sp * ct, ry * sp * st, HEAD_CENTER_LOCAL_Z + rz * cp
	if cp < -0.10:
		jaw_t = min(1.0, (-cp - 0.10) / 0.85)
		y *= (1.0 - 0.30 * jaw_t * jaw_t)
		if ct > 0.0:
			x *= (1.0 - 0.06 * jaw_t + 0.08 * math.exp(-((cp + 0.82) / 0.25) ** 2) * ct)
		else:
			x *= (1.0 - 0.38 * jaw_t)
	if ct > 0.2:
		for sy in (-0.036, 0.036):
			d_eye = ((y - sy) / 0.028) ** 2 + ((z - 0.168) / 0.022) ** 2
			x -= 0.0055 * math.exp(-d_eye * 1.8) * ct
		d_brow = ((z - 0.194) / 0.016) ** 2 + (y / 0.065) ** 2
		x += 0.0045 * math.exp(-d_brow * 1.5) * ct
		if 0.112 < z < 0.178 and abs(y) < 0.024:
			nz = (z - 0.132) / 0.030
			ny = y / 0.016
			nose_h = math.exp(-(ny * ny) * 1.5) * math.exp(-max(0.0, nz) ** 2 * 1.4)
			if z < 0.132:
				nose_h *= max(0.0, 1.0 - ((0.132 - z) / 0.020) ** 2)
			x += 0.018 * nose_h
	return (x, y, z)


def head_uv(pos):
	x, y, z = pos
	if x <= 0.01:
		return (0.04, 0.04)
	ang = math.atan2(y, x)
	if abs(ang) > math.radians(78.0):
		return (0.04, 0.04)
	u = 0.5 + ang / (1.35 * math.pi)
	v = 0.5 + (z - HEAD_CENTER_LOCAL_Z) / 0.28
	if u < 0.12 or u > 0.88 or v < 0.08 or v > 0.92:
		return (0.04, 0.04)
	return (u, v)


def build_head():
	pb = PartBuilder("SM_Char_Head")
	n_rings, n_segs = 13, 20
	rings = [[head_surface_point(-math.pi + 2.0 * math.pi * j / n_segs, math.pi * i / n_rings) for j in range(n_segs)] for i in range(1, n_rings)]
	bverts = [[pb.bm.verts.new(Vector(p)) for p in r] for r in rings]
	top_v = pb.bm.verts.new(Vector(head_surface_point(0.0, 0.01)))
	bot_v = pb.bm.verts.new(Vector(head_surface_point(0.0, math.pi - 0.01)))
	for r in range(len(rings) - 1):
		for s in range(n_segs):
			sn = (s + 1) % n_segs
			vs = [bverts[r][sn], bverts[r][s], bverts[r + 1][s], bverts[r + 1][sn]]
			uvs = [head_uv(rings[r][sn]), head_uv(rings[r][s]), head_uv(rings[r + 1][s]), head_uv(rings[r + 1][sn])]
			pb._add_face(vs, uvs=uvs, smooth=True)
	for s in range(n_segs):
		sn = (s + 1) % n_segs
		pb._add_face([top_v, bverts[0][s], bverts[0][sn]], uvs=[(0.04, 0.04)] * 3, smooth=True)
		pb._add_face([bot_v, bverts[-1][sn], bverts[-1][s]], uvs=[(0.04, 0.04)] * 3, smooth=True)

	# Scale skull & ears uniformly by HEAD_SCALE around head center for natural heroic proportions
	pb.scale_about((0.0, 0.0, HEAD_CENTER_LOCAL_Z), HEAD_SCALE)

	# Sturdy muscular neck column joining jaw directly down into torso collar (zero giraffe neck!)
	neck_rings = [[(-0.004 + r * math.cos(2 * math.pi * s / 10), r * math.sin(2 * math.pi * s / 10), z) for s in range(10)]
		for z, r in ((-0.060, 0.072), (-0.005, 0.064), (0.068, 0.062))]
	nb = [[pb.bm.verts.new(Vector(p)) for p in r] for r in neck_rings]
	for r in range(len(nb) - 1):
		for s in range(10):
			sn = (s + 1) % 10
			pb._add_face([nb[r][s], nb[r][sn], nb[r + 1][sn], nb[r + 1][s]], uvs=[(0.04, 0.04)] * 4, smooth=True)
	return pb.finish("M_CharFace")


# ------------------------------------------------------------------ 5 OUTFITS (Pelvis, Torso, Arms, Legs)

def build_pelvis(outfit_idx):
	"""Flush tailored trouser waistband & upper hip bridge (pivot at Z_PELVIS = 0.88).
	Matches trouser leg front/back depth cleanly so hips NEVER bulge out like underwear over the trousers!"""
	pb = PartBuilder(f"SM_Char_Pelvis_{outfit_idx}", pivot=(0.0, 0.0, Z_PELVIS))
	baggy = 1.05 if outfit_idx == 1 else (1.02 if outfit_idx in (2, 4) else 1.0)
	# Straight-sided trouser waist block flush with upper thighs (rx <= thigh rx, flat bottom tucked into inseam)
	pb.add_oval_profile([
		(0.00, 0.0, 0.775, 0.076 * baggy, 0.132 * baggy),   # inner crotch bridge flush between trouser legs
		(0.00, 0.0, 0.820, 0.095 * baggy, 0.172 * baggy),   # straight trouser hip cut
		(0.00, 0.0, 0.870, 0.100 * baggy, 0.174 * baggy),   # waist hip line
		(0.00, 0.0, 0.915, 0.102 * baggy, 0.164 * baggy),   # waistband tucked inside shirt hem & belt
	], segs=14, quad="A")
	if outfit_idx == 3:
		# Tracksuit side stripes continuing smoothly across hip waistband
		for side in (-1.0, 1.0):
			for ox in (-0.015, 0.015):
				pb.add_box((ox, side * 0.173, 0.855), (0.013, 0.012, 0.088), quad="D")
	return pb.finish("M_CharPart")


def build_torso(outfit_idx):
	"""Sculpted torso (pivot at waist Z_PELVIS = 0.88) with smooth sloped shoulders & clean waist/belt join!"""
	pb = PartBuilder(f"SM_Char_Torso_{outfit_idx}", pivot=(0.0, 0.0, Z_PELVIS))

	if outfit_idx == 0:
		# 0: T-SHIRT & JEANS — crew-neck tee draping cleanly down over jeans belt!
		pb.add_oval_profile([
			(0.00, 0.0, 0.865, 0.108, 0.176),  # smooth shirt hem meeting belt
			(0.01, 0.0, 1.010, 0.114, 0.166),  # athletic waist
			(0.02, 0.0, 1.200, 0.130, 0.194),  # chest
			(0.01, 0.0, 1.350, 0.132, 0.208),  # upper chest
			(0.00, 0.0, 1.430, 0.106, 0.162),  # smooth trapezius slope
			(0.00, 0.0, 1.472, 0.074, 0.078),  # crew neck collar
		], segs=14, quad="A")
		# Clean continuous leather belt + steel front buckle cinching shirt-to-jeans join!
		pb.add_oval_profile([
			(0.00, 0.0, 0.852, 0.111, 0.179),
			(0.00, 0.0, 0.892, 0.111, 0.179),
		], segs=14, quad="C")
		pb.add_box((0.113, 0.0, 0.872), (0.016, 0.056, 0.044), quad="D", bevel=0.004)

	elif outfit_idx == 1:
		# 1: HOODIE & CARGO — relaxed bulky pullover hoodie draping cleanly past waist, sculpted hood, kangaroo pocket, drawstrings!
		pb.add_oval_profile([
			(0.00, 0.0, 0.822, 0.116, 0.184),  # ribbed waist cuff covering trouser waist cleanly
			(0.01, 0.0, 0.895, 0.132, 0.192),  # boxy lower hoodie
			(0.02, 0.0, 1.080, 0.138, 0.196),  # roomy mid-torso
			(0.02, 0.0, 1.250, 0.142, 0.206),  # chest
			(0.01, 0.0, 1.365, 0.136, 0.214),  # hoodie shoulder slope
			(0.00, 0.0, 1.445, 0.104, 0.158),
			(0.00, 0.0, 1.488, 0.080, 0.086),  # high hood collar rim
		], segs=14, quad="A")
		# Ribbed bottom cuff (darker shade B)
		pb.add_oval_profile([
			(0.00, 0.0, 0.818, 0.119, 0.186),
			(0.00, 0.0, 0.865, 0.123, 0.189),
		], segs=14, quad="B")
		# Front kangaroo hand-warmer pocket (flat crisp front face, zero smooth-normal V-crease!)
		pb.add_box((0.126, 0.0, 0.990), (0.040, 0.228, 0.144), quad="A", bevel=0.008, smooth=False)
		for side in (-1.0, 1.0):
			pb.add_box((0.128, side * 0.114, 0.990), (0.022, 0.014, 0.110), quad="C")
		# Thick sculpted folded HOOD resting behind neck & upper back!
		pb.add_ellipsoid((-0.112, 0.0, 1.415), (0.095, 0.142, 0.086), segs=12, rings=6, quad="A")
		pb.add_ellipsoid((-0.122, 0.0, 1.432), (0.068, 0.112, 0.054), segs=10, rings=5, quad="B")
		# Cream drawstrings hanging down front chest!
		for side in (-1.0, 1.0):
			pb.add_cylinder((0.084, side * 0.032, 1.452), (0.142, side * 0.040, 1.258), 0.007, 0.006, segs=6, quad="D")
			pb.add_ellipsoid((0.142, side * 0.040, 1.252), (0.011, 0.011, 0.014), segs=6, rings=4, quad="D")

	elif outfit_idx == 2:
		# 2: ARMY VEST — military field jacket tucked cleanly into tactical utility belt (zero hem z-fighting!)
		pb.add_oval_profile([
			(0.00, 0.0, 0.878, 0.114, 0.178),  # jacket cleanly meets tactical utility belt
			(0.01, 0.0, 1.040, 0.122, 0.178),
			(0.01, 0.0, 1.240, 0.134, 0.200),
			(0.01, 0.0, 1.360, 0.132, 0.210),
			(0.00, 0.0, 1.435, 0.100, 0.154),
			(0.00, 0.0, 1.488, 0.076, 0.082),
		], segs=14, quad="A")
		# Plate carrier chest & back armor (Zone B = dark tactical complement)
		pb.add_box((0.098, 0.0, 1.195), (0.090, 0.290, 0.345), quad="B", bevel=0.020, smooth=False)
		pb.add_box((-0.098, 0.0, 1.200), (0.086, 0.285, 0.355), quad="B", bevel=0.020, smooth=False)
		for side in (-1.0, 1.0):
			pb.add_box((0.0, side * 0.154, 1.100), (0.210, 0.040, 0.165), quad="B", bevel=0.008)
			pb.add_box((0.0, side * 0.114, 1.400), (0.188, 0.070, 0.046), quad="B", bevel=0.010)
			pb.add_box((0.138, side * 0.102, 1.335), (0.020, 0.034, 0.038), quad="D")
		# 3 front magazine pouches + radio pouch
		for py in (-0.088, 0.0, 0.088):
			pb.add_box((0.152, py, 1.088), (0.052, 0.070, 0.124), quad="C", bevel=0.007)
			pb.add_box((0.162, py, 1.132), (0.044, 0.072, 0.028), quad="B")
		pb.add_box((0.150, 0.072, 1.255), (0.044, 0.084, 0.078), quad="C", bevel=0.007)
		# Tactical waist utility belt cinching the field jacket smoothly all the way round!
		pb.add_oval_profile([
			(0.00, 0.0, 0.870, 0.122, 0.186),
			(0.00, 0.0, 0.922, 0.122, 0.186),
		], segs=14, quad="C")
		pb.add_box((0.124, 0.0, 0.896), (0.022, 0.066, 0.054), quad="D", bevel=0.005)

	elif outfit_idx == 3:
		# 3: TRACKSUIT — sleek athletic zip jacket, popped collar, center white zipper, chest & shoulder stripes!
		pb.add_oval_profile([
			(0.00, 0.0, 0.838, 0.110, 0.178),
			(0.01, 0.0, 1.030, 0.120, 0.174),
			(0.02, 0.0, 1.220, 0.132, 0.198),
			(0.01, 0.0, 1.355, 0.132, 0.208),
			(0.00, 0.0, 1.430, 0.102, 0.158),
		], segs=14, quad="A")
		# High popped stand-up collar
		pb.add_oval_profile([
			(0.00, 0.0, 1.425, 0.084, 0.090),
			(0.00, 0.0, 1.500, 0.082, 0.088),
		], segs=14, quad="A")
		# Crisp white elastic waist trim & center zipper
		pb.add_oval_profile([
			(0.00, 0.0, 0.834, 0.113, 0.181),
			(0.00, 0.0, 0.876, 0.115, 0.182),
		], segs=14, quad="D")
		pb.add_box((0.125, 0.0, 1.150), (0.016, 0.018, 0.560), quad="D")
		pb.add_box((0.133, 0.0, 1.408), (0.016, 0.016, 0.030), quad="C")
		# Crisp white chest racing band & shoulder stripes
		pb.add_oval_profile([
			(0.02, 0.0, 1.225, 0.137, 0.204),
			(0.02, 0.0, 1.270, 0.138, 0.206),
		], segs=14, quad="D")
		for side in (-1.0, 1.0):
			pb.add_box((0.0, side * 0.140, 1.410), (0.064, 0.118, 0.024), quad="D", bevel=0.004)

	else:
		# 4: OVERALLS — work shirt (ColorA) + trousers-coloured waist wrap, chest bib & crossed back straps (ColorB) + brass buckles!
		pb.add_oval_profile([
			(0.00, 0.0, 0.865, 0.106, 0.172),
			(0.01, 0.0, 1.060, 0.120, 0.174),
			(0.01, 0.0, 1.250, 0.130, 0.196),
			(0.01, 0.0, 1.360, 0.128, 0.208),
			(0.00, 0.0, 1.435, 0.098, 0.156),
			(0.00, 0.0, 1.482, 0.074, 0.078),
		], segs=14, quad="A")
		# Overalls waist wrap seamless with trousers (Zone B = Trousers colour!)
		pb.add_oval_profile([
			(0.00, 0.0, 0.835, 0.109, 0.180),
			(0.01, 0.0, 1.005, 0.124, 0.180),
		], segs=14, quad="B")
		pb.add_box((0.104, 0.0, 1.155), (0.070, 0.240, 0.290), quad="B", bevel=0.014, smooth=False)
		pb.add_box((0.142, 0.0, 1.155), (0.022, 0.142, 0.122), quad="B", bevel=0.005)
		pb.add_box((-0.100, 0.0, 1.110), (0.066, 0.250, 0.220), quad="B", bevel=0.012)
		for side in (-1.0, 1.0):
			pb.add_box((0.088, side * 0.096, 1.345), (0.048, 0.052, 0.132), quad="B", bevel=0.007)
			pb.add_box((0.0, side * 0.104, 1.414), (0.198, 0.054, 0.040), quad="B", bevel=0.007)
			rot_back = Matrix.Rotation(side * math.radians(26.0), 3, "X")
			pb.add_box((-0.106, side * 0.045, 1.290), (0.042, 0.050, 0.268), quad="B", rot=rot_back, bevel=0.005)
			pb.add_box((0.136, side * 0.096, 1.292), (0.024, 0.046, 0.040), quad="D", bevel=0.004)
			pb.add_ellipsoid((0.02, side * 0.178, 0.980), (0.014, 0.014, 0.014), segs=8, rings=4, quad="D")

	return pb.finish("M_CharPart")


def build_upper_arm(outfit_idx, side_name, side_sign):
	"""Smooth anatomical deltoid shoulder dome -> elbow (-0.28), curving seamlessly into torso trapezius."""
	pb = PartBuilder(f"SM_Char_UpperArm{side_name}_{outfit_idx}")
	if outfit_idx == 0:
		# T-Shirt: rounded short sleeve cap (-0.145) + muscular bare lower bicep in Skin (Zone B)
		pb.add_oval_profile([
			(0.0, -side_sign * 0.032, 0.056, 0.026, 0.024),
			(0.0, -side_sign * 0.016, 0.038, 0.050, 0.048),
			(0.0, 0.0, 0.004, 0.064, 0.062),
			(0.0, 0.0, -0.142, 0.060, 0.058),
			(0.0, 0.0, -0.152, 0.052, 0.050),
		], segs=12, quad="A")
		pb.add_oval_profile([
			(0.0, 0.0, -0.132, 0.050, 0.048),
			(0.0, 0.0, -0.215, 0.046, 0.045),
			(0.0, 0.0, -0.295, 0.042, 0.041),
		], segs=10, quad="B")
	elif outfit_idx == 1:
		# Hoodie: soft rounded roomy shoulder & sleeve
		pb.add_oval_profile([
			(0.0, -side_sign * 0.032, 0.060, 0.032, 0.030),
			(0.0, -side_sign * 0.016, 0.040, 0.058, 0.054),
			(0.0, 0.0, 0.002, 0.072, 0.068),
			(0.0, 0.0, -0.150, 0.068, 0.065),
			(0.0, 0.0, -0.298, 0.058, 0.056),
		], segs=12, quad="A")
	elif outfit_idx == 2:
		# Army Vest: rounded sleeve + curved tactical shoulder armor pad
		pb.add_oval_profile([
			(0.0, -side_sign * 0.032, 0.058, 0.030, 0.028),
			(0.0, -side_sign * 0.016, 0.038, 0.054, 0.052),
			(0.0, 0.0, 0.002, 0.066, 0.064),
			(0.0, 0.0, -0.150, 0.060, 0.058),
			(0.0, 0.0, -0.298, 0.052, 0.050),
		], segs=12, quad="A")
		pb.add_ellipsoid((0.0, side_sign * 0.042, -0.020), (0.062, 0.034, 0.072), segs=10, rings=6, quad="B")
	elif outfit_idx == 3:
		# Tracksuit: rounded athletic shoulder + crisp white side racing stripes
		pb.add_oval_profile([
			(0.0, -side_sign * 0.032, 0.058, 0.028, 0.026),
			(0.0, -side_sign * 0.016, 0.038, 0.054, 0.050),
			(0.0, 0.0, 0.002, 0.065, 0.062),
			(0.0, 0.0, -0.150, 0.058, 0.056),
			(0.0, 0.0, -0.298, 0.050, 0.048),
		], segs=12, quad="A")
		# Tapered outer racing stripes hugging the sleeve cleanly (no overhang at elbow)
		rot_s = Matrix.Rotation(side_sign * math.radians(-2.8), 3, "X")
		for ox in (-0.014, 0.014):
			pb.add_box((ox, side_sign * 0.055, -0.145), (0.012, 0.012, 0.255), quad="D", rot=rot_s)
	else:
		# Overalls: rounded work shirt shoulder & sleeve
		pb.add_oval_profile([
			(0.0, -side_sign * 0.032, 0.058, 0.028, 0.026),
			(0.0, -side_sign * 0.016, 0.038, 0.054, 0.050),
			(0.0, 0.0, 0.002, 0.065, 0.062),
			(0.0, 0.0, -0.150, 0.058, 0.056),
			(0.0, 0.0, -0.298, 0.050, 0.048),
		], segs=12, quad="A")
	return pb.finish("M_CharPart")


def build_forearm(outfit_idx, side_name, side_sign):
	pb = PartBuilder(f"SM_Char_Forearm{side_name}_{outfit_idx}")
	hand_quad = "B"
	if outfit_idx == 0:
		pb.add_oval_profile([
			(0.0, 0.0, 0.030, 0.042, 0.042),
			(0.0, 0.0, -0.050, 0.046, 0.044),
			(0.0, 0.0, -0.165, 0.037, 0.035),
			(0.0, 0.0, -0.228, 0.033, 0.031),
		], segs=10, quad="B")
		if side_sign > 0:
			pb.add_oval_profile([
				(0.0, 0.0, -0.195, 0.039, 0.037),
				(0.0, 0.0, -0.218, 0.039, 0.037),
			], segs=10, quad="C")
			pb.add_box((0.0, 0.036, -0.206), (0.024, 0.012, 0.024), quad="D")
	elif outfit_idx == 1:
		pb.add_oval_profile([
			(0.0, 0.0, 0.034, 0.056, 0.054),
			(0.0, 0.0, -0.100, 0.054, 0.052),
			(0.0, 0.0, -0.185, 0.046, 0.044),
		], segs=10, quad="A")
		pb.add_oval_profile([
			(0.0, 0.0, -0.180, 0.043, 0.041),
			(0.0, 0.0, -0.232, 0.040, 0.038),
		], segs=10, quad="C")
	elif outfit_idx == 2:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.050, 0.048),
			(0.0, 0.0, -0.120, 0.048, 0.046),
			(0.0, 0.0, -0.218, 0.040, 0.038),
		], segs=10, quad="A")
		pb.add_ellipsoid((-0.036, 0.0, -0.005), (0.030, 0.042, 0.048), segs=8, rings=5, quad="C")
		pb.add_box((0.0, 0.0, -0.244), (0.062, 0.048, 0.052), quad="C", bevel=0.009, smooth=True)
	elif outfit_idx == 3:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.050, 0.048),
			(0.0, 0.0, -0.120, 0.046, 0.044),
			(0.0, 0.0, -0.195, 0.040, 0.038),
		], segs=10, quad="A")
		rot_f = Matrix.Rotation(side_sign * math.radians(-2.6), 3, "X")
		for ox in (-0.012, 0.012):
			pb.add_box((ox, side_sign * 0.041, -0.095), (0.011, 0.011, 0.195), quad="D", rot=rot_f)
		pb.add_oval_profile([
			(0.0, 0.0, -0.192, 0.042, 0.040),
			(0.0, 0.0, -0.232, 0.038, 0.036),
		], segs=10, quad="D")
	else:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.050, 0.048),
			(0.0, 0.0, -0.115, 0.048, 0.046),
			(0.0, 0.0, -0.132, 0.053, 0.051),
		], segs=10, quad="A")
		pb.add_oval_profile([
			(0.0, 0.0, -0.125, 0.040, 0.038),
			(0.0, 0.0, -0.228, 0.033, 0.031),
		], segs=10, quad="B")

	# Closed grip fist centered at Z = -FOREARM_LEN (-0.27)
	pb.add_box((0.004, 0.0, -0.265), (0.066, 0.046, 0.070), quad=hand_quad, bevel=0.013, smooth=True)
	pb.add_ellipsoid((0.018, -side_sign * 0.014, -0.278), (0.030, 0.022, 0.028), segs=8, rings=4, quad=hand_quad)
	pb.add_ellipsoid((0.024, -side_sign * 0.025, -0.246), (0.024, 0.016, 0.016), segs=8, rings=4, quad=hand_quad)
	return pb.finish("M_CharPart")


def build_thigh(outfit_idx, side_name, side_sign):
	"""Clean straight-cut trouser legs starting flush inside waistband (+0.02) -> knee (-0.43)."""
	pb = PartBuilder(f"SM_Char_Thigh{side_name}_{outfit_idx}")
	if outfit_idx == 1:
		pb.add_oval_profile([
			(0.0, -side_sign * 0.006, 0.025, 0.095, 0.088),
			(0.0, 0.0, -0.055, 0.098, 0.092),
			(0.0, 0.0, -0.240, 0.092, 0.088),
			(0.0, 0.0, -0.430, 0.078, 0.076),
		], segs=12, quad="A")
		pb.add_box((0.005, side_sign * 0.090, -0.235), (0.112, 0.040, 0.150), quad="A", bevel=0.010, smooth=True)
		pb.add_box((0.005, side_sign * 0.100, -0.172), (0.115, 0.028, 0.036), quad="B")
	elif outfit_idx == 2:
		pb.add_oval_profile([
			(0.0, -side_sign * 0.006, 0.025, 0.092, 0.085),
			(0.0, 0.0, -0.075, 0.092, 0.086),
			(0.0, 0.0, -0.250, 0.084, 0.080),
			(0.0, 0.0, -0.430, 0.072, 0.068),
		], segs=12, quad="A")
		if side_sign < 0:
			pb.add_oval_profile([
				(0.0, 0.0, -0.175, 0.090, 0.086),
				(0.0, 0.0, -0.205, 0.090, 0.086),
			], segs=12, quad="C")
			pb.add_box((0.0, side_sign * 0.090, -0.195), (0.090, 0.036, 0.122), quad="C", bevel=0.008)
	elif outfit_idx == 3:
		pb.add_oval_profile([
			(0.0, -side_sign * 0.006, 0.025, 0.088, 0.082),
			(0.0, 0.0, -0.075, 0.086, 0.082),
			(0.0, 0.0, -0.250, 0.078, 0.074),
			(0.0, 0.0, -0.430, 0.064, 0.062),
		], segs=12, quad="A")
		rot_t = Matrix.Rotation(side_sign * math.radians(-3.0), 3, "X")
		for ox in (-0.015, 0.015):
			pb.add_box((ox, side_sign * 0.074, -0.205), (0.013, 0.012, 0.405), quad="D", rot=rot_t)
	else:
		pb.add_oval_profile([
			(0.0, -side_sign * 0.006, 0.025, 0.090, 0.084),
			(0.0, 0.0, -0.075, 0.090, 0.084),
			(0.0, 0.0, -0.250, 0.082, 0.078),
			(0.0, 0.0, -0.430, 0.070, 0.068),
		], segs=12, quad="A")
		if outfit_idx == 4 and side_sign > 0:
			pb.add_box((0.0, side_sign * 0.086, -0.185), (0.054, 0.016, 0.020), quad="B")
	return pb.finish("M_CharPart")


def build_shin(outfit_idx, side_name, side_sign):
	pb = PartBuilder(f"SM_Char_Shin{side_name}_{outfit_idx}")
	if outfit_idx == 0:
		pb.add_oval_profile([
			(0.0, 0.0, 0.036, 0.070, 0.068),
			(0.0, 0.0, -0.140, 0.066, 0.064),
			(0.0, 0.0, -0.340, 0.060, 0.058),
		], segs=10, quad="A")
		pb.add_oval_profile([
			(0.0, 0.0, -0.315, 0.065, 0.063),
			(0.0, 0.0, -0.352, 0.065, 0.063),
		], segs=10, quad="B")
		pb.add_oval_profile([
			(0.0, 0.0, -0.345, 0.054, 0.050),
			(0.015, 0.0, -0.405, 0.064, 0.054),
		], segs=10, quad="C")
		pb.add_box((0.050, 0.0, -0.422), (0.218, 0.102, 0.058), quad="C", bevel=0.016, smooth=True)
		pb.add_box((0.052, 0.0, -0.456), (0.226, 0.106, 0.028), quad="D", bevel=0.005)
	elif outfit_idx == 1:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.076, 0.074),
			(0.0, 0.0, -0.160, 0.073, 0.070),
			(0.0, 0.0, -0.285, 0.066, 0.064),
		], segs=10, quad="A")
		pb.add_oval_profile([
			(0.0, 0.0, -0.275, 0.062, 0.058),
			(0.005, 0.0, -0.395, 0.064, 0.056),
		], segs=10, quad="C")
		pb.add_box((0.052, 0.0, -0.422), (0.230, 0.110, 0.064), quad="C", bevel=0.016, smooth=True)
		pb.add_box((0.052, 0.0, -0.456), (0.236, 0.114, 0.028), quad="C", bevel=0.005)
	elif outfit_idx == 2:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.070, 0.068),
			(0.0, 0.0, -0.160, 0.066, 0.064),
			(0.0, 0.0, -0.280, 0.060, 0.058),
		], segs=10, quad="A")
		pb.add_box((0.060, 0.0, -0.015), (0.042, 0.100, 0.114), quad="C", bevel=0.015, smooth=True)
		pb.add_oval_profile([
			(0.0, 0.0, -0.045, 0.074, 0.072),
			(0.0, 0.0, -0.015, 0.074, 0.072),
		], segs=10, quad="C")
		pb.add_oval_profile([
			(0.0, 0.0, -0.268, 0.063, 0.058),
			(0.005, 0.0, -0.398, 0.066, 0.056),
		], segs=10, quad="C")
		pb.add_box((0.054, 0.0, -0.422), (0.234, 0.112, 0.066), quad="C", bevel=0.016, smooth=True)
		pb.add_box((0.054, 0.0, -0.456), (0.240, 0.116, 0.028), quad="C", bevel=0.005)
	elif outfit_idx == 3:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.063, 0.061),
			(0.0, 0.0, -0.170, 0.056, 0.054),
			(0.0, 0.0, -0.355, 0.046, 0.044),
		], segs=10, quad="A")
		rot_sh = Matrix.Rotation(side_sign * math.radians(-2.6), 3, "X")
		for ox in (-0.013, 0.013):
			pb.add_box((ox, side_sign * 0.050, -0.175), (0.012, 0.011, 0.345), quad="D", rot=rot_sh)
		pb.add_oval_profile([
			(0.0, 0.0, -0.345, 0.050, 0.046),
			(0.015, 0.0, -0.405, 0.060, 0.052),
		], segs=10, quad="C")
		pb.add_box((0.052, 0.0, -0.424), (0.222, 0.100, 0.054), quad="C", bevel=0.015, smooth=True)
		pb.add_box((0.054, 0.0, -0.455), (0.230, 0.106, 0.030), quad="D", bevel=0.006)
	else:
		pb.add_oval_profile([
			(0.0, 0.0, 0.032, 0.070, 0.068),
			(0.0, 0.0, -0.170, 0.068, 0.066),
			(0.0, 0.0, -0.310, 0.063, 0.061),
		], segs=10, quad="A")
		pb.add_box((0.056, 0.0, -0.025), (0.022, 0.092, 0.112), quad="A", bevel=0.007)
		pb.add_oval_profile([
			(0.0, 0.0, -0.295, 0.062, 0.058),
			(0.008, 0.0, -0.398, 0.066, 0.056),
		], segs=10, quad="C")
		pb.add_box((0.054, 0.0, -0.422), (0.232, 0.112, 0.066), quad="C", bevel=0.016, smooth=True)
		pb.add_box((0.054, 0.0, -0.456), (0.238, 0.116, 0.028), quad="C", bevel=0.005)
	return pb.finish("M_CharPart")


# ------------------------------------------------------------------ 5 HELMETS (closed watertight manifolds, ~400-650 tris!)

def _shell_dome(pb, rx, ry, rz, z_center, rim_fn, thick=0.015, quad="A", n_rings=6, n_segs=18):
	"""100% closed watertight thick helmet shell (outer dome -> rim lip -> inner liner -> inner crown cap)
	in ONE connected manifold mesh so recalc_face_normals guarantees 100% outward outer faces & zero gaps!"""
	outer_rings = []
	for r in range(n_rings):
		t = (r + 1) / n_rings
		o_ring = []
		for s in range(n_segs):
			th = -math.pi + 2.0 * math.pi * s / n_segs
			rim_z = rim_fn(th)
			phi_rim = math.acos(max(-0.95, min(0.95, (rim_z - z_center) / rz)))
			phi = 0.08 + (phi_rim - 0.08) * t
			sp, cp = math.sin(phi), math.cos(phi)
			o_ring.append((rx * sp * math.cos(th), ry * sp * math.sin(th), z_center + rz * cp))
		outer_rings.append(o_ring)

	rim_inner = []
	inner_up = []
	for s in range(n_segs):
		th = -math.pi + 2.0 * math.pi * s / n_segs
		rim_z = rim_fn(th)
		phi_rim = math.acos(max(-0.95, min(0.95, (rim_z - z_center) / rz)))
		sp, cp = math.sin(phi_rim), math.cos(phi_rim)
		rim_inner.append(((rx - thick) * sp * math.cos(th), (ry - thick) * sp * math.sin(th), z_center + (rz - thick) * cp))
		phi_up = max(0.18, phi_rim * 0.45)
		sp2, cp2 = math.sin(phi_up), math.cos(phi_up)
		inner_up.append(((rx - thick) * sp2 * math.cos(th), (ry - thick) * sp2 * math.sin(th), z_center + (rz - thick) * cp2))

	all_rings = outer_rings + [rim_inner, inner_up]
	n_all = len(all_rings)
	bverts = [[pb.bm.verts.new(Vector(p) - pb.pivot) for p in ring] for ring in all_rings]

	# Side strips: outer rings use `quad` (smooth), bottom rim edge & inner liner use "C" (dark matte lining)
	for r in range(n_all - 1):
		is_outer = r < (n_rings - 1)
		q = quad if is_outer else "C"
		sm = is_outer
		v0, v1 = r / max(1, n_rings - 1), (r + 1) / max(1, n_rings - 1)
		for s in range(n_segs):
			sn = (s + 1) % n_segs
			u0, u1 = s / n_segs, (s + 1) / n_segs
			# Winding: (s -> sn) is +theta, (r -> r+1) is -Z on outer dome -> (+theta) x (-Z) = OUTWARD!
			vs = [bverts[r][s], bverts[r][sn], bverts[r + 1][sn], bverts[r + 1][s]]
			uvs = [pb._map_quad_uv(q, u0, min(1.0, v0)), pb._map_quad_uv(q, u1, min(1.0, v0)),
				pb._map_quad_uv(q, u1, min(1.0, v1)), pb._map_quad_uv(q, u0, min(1.0, v1))]
			pb._add_face(vs, q, uvs, smooth=sm)

	# Outer crown cap (closes top pole cleanly, outward +Z)
	top_ctr = sum((Vector(p) for p in outer_rings[0]), Vector()) / n_segs
	top_ctr.z += 0.004
	cv_top = pb.bm.verts.new(top_ctr - pb.pivot)
	for s in range(n_segs):
		sn = (s + 1) % n_segs
		pb._add_face([bverts[0][sn], bverts[0][s], cv_top], quad, [pb._map_quad_uv(quad, 0.5, 0.5)] * 3, smooth=True)

	# Inner crown cap (closes inner shell completely so the entire helmet dome is a watertight closed solid!)
	in_ctr = sum((Vector(p) for p in inner_up), Vector()) / n_segs
	cv_in = pb.bm.verts.new(in_ctr - pb.pivot)
	for s in range(n_segs):
		sn = (s + 1) % n_segs
		pb._add_face([bverts[-1][s], bverts[-1][sn], cv_in], "C", [pb._map_quad_uv("C", 0.5, 0.5)] * 3, smooth=False)


def build_helmet(idx):
	"""5 distinct open-face helmets (brow Z >= +0.205, inner clearance >= head+18 mm, watertight manifolds)."""
	pb = PartBuilder(f"SM_Char_Helmet_{idx}")

	if idx == 0:
		# 0: COMBAT (M1 / PASGT military steel helmet)
		def rim_combat(th):
			return 0.160 + 0.052 * math.cos(th)
		_shell_dome(pb, 0.138, 0.124, 0.152, 0.152, rim_combat, thick=0.015, quad="A", n_rings=6, n_segs=18)
		# Woven band & side buckle hugging the dome cleanly
		pb.add_oval_profile([
			(-0.004, 0.0, 0.215, 0.132, 0.119),
			(-0.004, 0.0, 0.236, 0.127, 0.114),
		], segs=18, quad="C", cap_start=False, cap_end=False)
		pb.add_box((0.0, 0.119, 0.225), (0.028, 0.014, 0.024), quad="D")
		pb.add_box((0.120, 0.0, 0.218), (0.044, 0.148, 0.014), quad="A", rot=Matrix.Rotation(math.radians(6), 3, "Y"), bevel=0.004)

	elif idx == 1:
		# 1: TACTICAL (FAST high-cut spec-ops helmet, flush side ARC rails, NVG shroud, rear battery pack)
		def rim_tact(th):
			return 0.168 + 0.046 * math.cos(th) + 0.028 * (math.sin(th) ** 4)
		_shell_dome(pb, 0.138, 0.124, 0.152, 0.152, rim_tact, thick=0.015, quad="A", n_rings=6, n_segs=18)
		pb.add_box((0.124, 0.0, 0.242), (0.026, 0.054, 0.050), quad="C", rot=Matrix.Rotation(math.radians(-20), 3, "Y"), bevel=0.004)
		pb.add_box((0.134, 0.0, 0.240), (0.014, 0.028, 0.026), quad="D")
		# Flush side ARC rails tucked firmly against the shell (zero floating!)
		for side in (-1.0, 1.0):
			pb.add_box((0.002, side * 0.115, 0.206), (0.108, 0.018, 0.022), quad="C", bevel=0.004)
			pb.add_box((0.022, side * 0.121, 0.206), (0.024, 0.012, 0.028), quad="D")
		pb.add_box((-0.122, 0.0, 0.188), (0.030, 0.088, 0.050), quad="C", bevel=0.006)
		pb.add_box((0.0, 0.0, 0.303), (0.080, 0.052, 0.010), quad="B")

	elif idx == 2:
		# 2: MOTORCYCLE (Unmistakable glossy 3/4 jet / sport motorcycle helmet: deep cheek wrap, matte-black
		#    rubber face gasket trim, twin racing stripes, flipped-up curved clear/tinted visor shield resting
		#    above the brow on twin side ratchet pivots, and rear aero spoiler!)
		def rim_moto(th):
			c = math.cos(th)
			if c >= 0.32:
				return 0.214
			if c >= -0.22:
				u = (0.32 - c) / 0.54
				return 0.214 - 0.122 * (0.5 - 0.5 * math.cos(math.pi * u))
			return 0.092 + 0.018 * (-c - 0.22)
		_shell_dome(pb, 0.146, 0.133, 0.158, 0.152, rim_moto, thick=0.015, quad="A", n_rings=6, n_segs=20)
		# Bold central racing stripe sweeping cleanly from brow (+32 deg) over crown to back (-78 deg)
		for i in range(6):
			ang = math.radians(32 - i * 22)
			pb.add_box((0.148 * math.sin(ang), 0.0, 0.152 + 0.160 * math.cos(ang)), (0.050, 0.036, 0.008),
				quad="D", rot=Matrix.Rotation(ang, 3, "Y"))
		# Iconic FLIPPED-UP sleek curved sport-motorcycle visor shield hugging the upper brow cleanly!
		# Follows the dome curvature from brow (Z = 0.220) curving up & back to crown (Z = 0.285), 100% clear of all masks!
		visor_rings = []
		for v_elev, r_pad in ((math.radians(30.0), 0.008), (math.radians(46.0), 0.009), (math.radians(62.0), 0.008)):
			ring = []
			for k in range(11):
				t = -1.0 + 2.0 * k / 10.0
				th = t * math.radians(64.0)
				ce = math.cos(v_elev)
				se = math.sin(v_elev)
				vx = (0.146 + r_pad) * ce * math.cos(th)
				vy = (0.133 + r_pad) * math.sqrt(max(0.15, ce * 0.92 + 0.16)) * math.sin(th)
				vz = 0.152 + (0.158 + r_pad) * se
				ring.append((vx, vy, vz))
			for k in range(10, -1, -1):
				t = -1.0 + 2.0 * k / 10.0
				th = t * math.radians(64.0)
				ce = math.cos(v_elev)
				se = math.sin(v_elev)
				vx = (0.146 + r_pad - 0.006) * ce * math.cos(th)
				vy = (0.133 + r_pad - 0.006) * math.sqrt(max(0.15, ce * 0.92 + 0.16)) * math.sin(th)
				vz = 0.152 + (0.158 + r_pad - 0.005) * se
				ring.append((vx, vy, vz))
			visor_rings.append(ring)
		pb.add_loft(visor_rings, quad="C", cap_start=True, cap_end=True, smooth=True)
		# Crisp side ratchet pivot discs & streamlined visor hinge arms hugging the shell!
		for side in (-1.0, 1.0):
			pb.add_cylinder((0.022, side * 0.125, 0.172), (0.022, side * 0.138, 0.172), 0.021, 0.019, segs=10, quad="C")
			pb.add_cylinder((0.022, side * 0.137, 0.172), (0.022, side * 0.141, 0.172), 0.010, 0.010, segs=8, quad="D")
			pb.add_box((0.056, side * 0.127, 0.214), (0.072, 0.010, 0.018), quad="C", rot=Matrix.Rotation(math.radians(-44), 3, "Y"))
		# Rear aerodynamic sport spoiler fin
		pb.add_box((-0.148, 0.0, 0.154), (0.036, 0.118, 0.028), quad="C", rot=Matrix.Rotation(math.radians(-16), 3, "Y"), bevel=0.005)

	elif idx == 3:
		# 3: HARD HAT (Clean industrial construction helmet seated snugly above brows with crown rib & wide sun brim!)
		def rim_hat(th):
			return 0.205 - 0.012 * (1.0 - math.cos(th)) * 0.5
		_shell_dome(pb, 0.138, 0.126, 0.144, 0.152, rim_hat, thick=0.014, quad="A", n_rings=6, n_segs=18)
		# Sleek contoured central crown rib (arched smoothly along dome!)
		for i in range(5):
			ang = math.radians(-36 + i * 18)
			pb.add_box((0.134 * math.sin(ang), 0.0, 0.156 + 0.142 * math.cos(ang)), (0.054, 0.034, 0.022),
				quad="A", rot=Matrix.Rotation(ang, 3, "Y"), bevel=0.006, smooth=True)
		# Crisp side rain gutter + wide curved forward construction sun brim!
		pb.add_oval_profile([
			(0.0, 0.0, 0.199, 0.148, 0.138),
			(0.0, 0.0, 0.211, 0.145, 0.135),
		], segs=18, quad="A")
		pb.add_box((0.144, 0.0, 0.206), (0.096, 0.172, 0.014), quad="A", rot=Matrix.Rotation(math.radians(8), 3, "Y"), bevel=0.005)
		pb.add_box((0.130, 0.0, 0.238), (0.012, 0.048, 0.030), quad="D")

	else:
		# 4: KNIGHT (Medieval open-face sallet/barbute war helm with swept crest, brow arch & attached cheek plates!)
		def rim_knight(th):
			c = math.cos(th)
			if c >= 0.25:
				return 0.214
			if c >= -0.20:
				u = (0.25 - c) / 0.45
				return 0.214 - 0.084 * (0.5 - 0.5 * math.cos(math.pi * u))
			return 0.130 + 0.024 * (-c - 0.20)
		_shell_dome(pb, 0.140, 0.125, 0.154, 0.154, rim_knight, thick=0.014, quad="A", n_rings=6, n_segs=18)
		# Swept medieval crest fin from brow arch (+36 deg) back along crown (-74 deg)
		for i in range(6):
			ang = math.radians(36 - i * 22)
			pb.add_box((0.146 * math.sin(ang), 0.0, 0.156 + 0.162 * math.cos(ang)), (0.050, 0.018, 0.036),
				quad="D", rot=Matrix.Rotation(ang, 3, "Y"), bevel=0.004)
		# Riveted reinforced brow arch
		pb.add_box((0.124, 0.0, 0.220), (0.028, 0.170, 0.020), quad="D", bevel=0.004)
		# Solidly attached open-face riveted cheek guards (joined right up into the helmet rim, |Y| >= 0.106 -> clears all masks!)
		for side in (-1.0, 1.0):
			pb.add_box((0.002, side * 0.115, 0.132), (0.078, 0.018, 0.136), quad="A",
				rot=Matrix.Rotation(side * math.radians(-6), 3, "X"), bevel=0.005)
			for rz in (0.092, 0.155):
				pb.add_ellipsoid((0.016, side * 0.125, rz), (0.007, 0.007, 0.007), segs=6, rings=4, quad="D")
		# Flared gothic neck tail at back
		pb.add_box((-0.144, 0.0, 0.114), (0.072, 0.180, 0.020), quad="A", rot=Matrix.Rotation(math.radians(-30), 3, "Y"), bevel=0.005)

	pb.scale_about((0.0, 0.0, HEAD_CENTER_LOCAL_Z), HEAD_SCALE)
	return pb.finish("M_CharPart")


# ------------------------------------------------------------------ 7 MASKS

def _add_head_strap(pb, z_local, quad="C", width=0.018):
	rings = []
	for dz in (-width * 0.5, width * 0.5):
		ring = []
		for s in range(16):
			th = -math.pi + 2.0 * math.pi * s / 16
			phi = math.acos(max(-0.9, min(0.9, (z_local + dz - HEAD_CENTER_LOCAL_Z) / 0.125)))
			px, py, _ = head_surface_point(th, phi)
			rad = math.hypot(px, py) or 1.0
			scale = (rad + 0.007) / rad
			ring.append((px * scale, py * scale, z_local + dz))
		rings.append(ring)
	pb.add_loft(rings, quad=quad, cap_start=False, cap_end=False, smooth=True)


def build_mask(idx):
	pb = PartBuilder(f"SM_Char_Mask_{idx}")
	if idx == 1:
		# 1: BALACLAVA (smooth snug knit hood with clean eye slit + stitched border + breath mesh)
		n_rings, n_segs = 15, 22
		rings = []
		for i in range(1, n_rings):
			phi = math.pi * i / n_rings
			ring = []
			for j in range(n_segs):
				th = -math.pi + 2.0 * math.pi * j / n_segs
				px, py, pz = head_surface_point(th, phi)
				v = Vector((px, py, pz - HEAD_CENTER_LOCAL_Z))
				if v.length > 1e-5:
					v = v + v.normalized() * 0.0075
				ring.append((v.x, v.y, v.z + HEAD_CENTER_LOCAL_Z))
			rings.append(ring)
		bverts = [[pb.bm.verts.new(Vector(p)) for p in r] for r in rings]
		for r in range(len(rings) - 1):
			for s in range(n_segs):
				sn = (s + 1) % n_segs
				pts = [rings[r][s], rings[r][sn], rings[r + 1][sn], rings[r + 1][s]]
				cx = sum(p[0] for p in pts) * 0.25
				cy = sum(p[1] for p in pts) * 0.25
				cz = sum(p[2] for p in pts) * 0.25
				# Clean horizontal eye window showing both eyes & bridge clearly
				if cx > 0.055 and abs(cy) < 0.064 and 0.148 < cz < 0.188:
					continue
				q = "B" if (cx > 0.075 and abs(cy) < 0.036 and 0.065 < cz < 0.125) else "A"
				# Outward winding: (+theta) x (-Z) = +R
				pb._add_face([bverts[r][s], bverts[r][sn], bverts[r + 1][sn], bverts[r + 1][s]], quad=q, smooth=True)
		# Neck gaiter collar tucked seamlessly into shirt collar
		pb.add_oval_profile([
			(-0.005, 0.0, -0.048, 0.069, 0.067),
			(-0.004, 0.0, 0.045, 0.070, 0.068),
		], segs=12, quad="A")

	elif idx == 2:
		# 2: GAS MASK
		pb.add_oval_profile([
			(0.068, 0.0, 0.028, 0.052, 0.058),
			(0.078, 0.0, 0.088, 0.062, 0.078),
			(0.076, 0.0, 0.155, 0.058, 0.084),
			(0.066, 0.0, 0.194, 0.046, 0.068),
		], segs=12, quad="A")
		pb.add_cylinder((0.092, 0.0, 0.105), (0.146, 0.0, 0.092), 0.037, 0.028, segs=10, quad="A")
		pb.add_cylinder((0.144, 0.0, 0.093), (0.153, 0.0, 0.091), 0.024, 0.023, segs=10, quad="D")
		for side in (-1.0, 1.0):
			p0, p1, p2 = (0.102, side * 0.038, 0.092), (0.132, side * 0.064, 0.068), (0.138, side * 0.070, 0.063)
			pb.add_cylinder(p0, p1, 0.024, 0.028, segs=10, quad="D")
			pb.add_cylinder(p1, p2, 0.029, 0.027, segs=10, quad="C")
			pb.add_cylinder((0.098, side * 0.038, 0.165), (0.125, side * 0.038, 0.165), 0.027, 0.026, segs=10, quad="C")
			pb.add_cylinder((0.122, side * 0.038, 0.165), (0.128, side * 0.038, 0.165), 0.022, 0.021, segs=10, quad="B")
		_add_head_strap(pb, 0.162, "C", 0.020)
		_add_head_strap(pb, 0.082, "C", 0.016)

	elif idx == 3:
		# 3: PLAIN WHITE HOCKEY MASK — smooth contoured pure white shell with oval eye openings & clean round air holes (no red marks!)
		pb.add_oval_profile([
			(0.066, 0.0, 0.026, 0.056, 0.058),
			(0.074, 0.0, 0.085, 0.064, 0.074),
			(0.074, 0.0, 0.145, 0.066, 0.084),
			(0.068, 0.0, 0.196, 0.052, 0.072),
		], segs=16, quad="A")
		# Dark oval eye openings (quad C)
		for side in (-1.0, 1.0):
			pb.add_ellipsoid((0.127, side * 0.036, 0.164), (0.014, 0.023, 0.015), segs=10, rings=4, quad="C")
		# Clean round circular ventilation holes across forehead, cheeks and mouth (no red marks!)
		holes = [
			(0.118, -0.026, 0.189), (0.121, 0.000, 0.191), (0.118, 0.026, 0.189),
			(0.128, -0.048, 0.122), (0.132, -0.030, 0.116), (0.126, -0.046, 0.098),
			(0.128,  0.048, 0.122), (0.132,  0.030, 0.116), (0.126,  0.046, 0.098),
			(0.135, -0.022, 0.082), (0.137, 0.000, 0.082), (0.135, 0.022, 0.082),
			(0.131, -0.018, 0.060), (0.133, 0.000, 0.060), (0.131, 0.018, 0.060),
		]
		for hx, hy, hz in holes:
			pb.add_cylinder((hx - 0.008, hy, hz), (hx + 0.006, hy, hz), 0.0068, 0.0068, segs=8, quad="C")
		_add_head_strap(pb, 0.162, "C", 0.018)
		_add_head_strap(pb, 0.085, "C", 0.015)

	elif idx == 4:
		# 4: BANDANA (crimson paisley outlaw bandana cleanly below eyes!)
		pb.add_oval_profile([
			(0.055, 0.0, 0.008, 0.062, 0.058),
			(0.035, 0.0, 0.052, 0.095, 0.088),
			(0.015, 0.0, 0.104, 0.116, 0.098),
			(0.010, 0.0, 0.140, 0.118, 0.095),  # crisp fold safely below eyes (0.168)
		], segs=14, quad="A")
		pb.add_box((0.104, 0.0, 0.028), (0.032, 0.096, 0.082), quad="A", rot=Matrix.Rotation(math.radians(18), 3, "Y"), bevel=0.012, smooth=True)
		pb.add_ellipsoid((-0.106, 0.0, 0.092), (0.022, 0.026, 0.022), segs=8, rings=4, quad="C")
		for side in (-1.0, 1.0):
			rot_t = Matrix.Rotation(side * math.radians(22), 3, "X") @ Matrix.Rotation(math.radians(-18), 3, "Y")
			pb.add_box((-0.118, side * 0.026, 0.045), (0.012, 0.030, 0.092), quad="A", rot=rot_t, bevel=0.003)

	elif idx == 5:
		# 5: SKI GOGGLES
		pb.add_box((0.104, 0.0, 0.168), (0.054, 0.170, 0.062), quad="A", bevel=0.014, smooth=True)
		pb.add_box((0.122, 0.0, 0.168), (0.028, 0.150, 0.046), quad="B", bevel=0.010, smooth=True)
		pb.add_box((0.120, 0.0, 0.140), (0.030, 0.030, 0.014), quad="A")
		for side in (-1.0, 1.0):
			pb.add_box((0.088, side * 0.085, 0.168), (0.020, 0.014, 0.032), quad="D")
		_add_head_strap(pb, 0.168, "C", 0.028)

	elif idx == 6:
		# 6: CYBER VISOR — sleek armored tactical face frame + luminous cyan panoramic visor + vented chin guard!
		pb.add_box((0.102, 0.0, 0.164), (0.056, 0.174, 0.064), quad="A", bevel=0.014, smooth=True)
		pb.add_box((0.120, 0.0, 0.164), (0.034, 0.162, 0.048), quad="B", bevel=0.010, smooth=True)
		pb.add_oval_profile([
			(0.068, 0.0, 0.028, 0.054, 0.056),
			(0.078, 0.0, 0.078, 0.064, 0.076),
			(0.072, 0.0, 0.124, 0.060, 0.082),
		], segs=12, quad="A")
		pb.add_box((0.134, 0.0, 0.078), (0.022, 0.068, 0.044), quad="D", bevel=0.005)
		pb.add_box((0.140, 0.0, 0.078), (0.012, 0.054, 0.010), quad="C")
		for side in (-1.0, 1.0):
			pb.add_box((0.068, side * 0.088, 0.156), (0.048, 0.018, 0.034), quad="D", bevel=0.004)
		_add_head_strap(pb, 0.162, "C", 0.022)
		_add_head_strap(pb, 0.082, "C", 0.016)

	else:
		# 7: WELDING MASK — dark metal full-face welder's shield with rectangular dark green glass window at eye height!
		# Envelope: top Z <= 0.201 (clears every helmet brow >= 0.205), |Y| <= 0.098 (clears Motorcycle & Knight cheeks >= 0.106),
		# front X = +0.136 (clears nose tip +0.119 by 17 mm), chin bib down to Z = 0.012 covering whole face!
		shield_slices = [
			# (z, x_front, x_back, half_y, flat_front_y)
			(0.012, 0.102, 0.042, 0.068, 0.032),  # angled chin spark bib
			(0.050, 0.126, 0.036, 0.086, 0.046),  # lower jaw guard
			(0.110, 0.136, 0.030, 0.094, 0.056),  # mid-face shield (clears nose comfortably)
			(0.172, 0.135, 0.032, 0.096, 0.058),  # eye-level viewport face
			(0.196, 0.122, 0.044, 0.092, 0.050),  # brow curve safely below every helmet rim!
		]
		# Build a closed curved C-section dark steel shield (front curve + clean side walls + recessed back curve)
		arc_n = 9
		rings = []
		for z, xf, xb, hy, fy in shield_slices:
			ring = []
			# Outer curved front arc from -Y to +Y (flattened slightly across front center for welding shield look)
			for k in range(arc_n):
				t = -1.0 + 2.0 * k / (arc_n - 1)  # -1..+1
				ang = t * math.radians(78.0)
				cy = hy * math.sin(ang)
				cx = xb + (xf - xb) * (math.cos(ang) ** 0.72)
				ring.append((cx, cy, z))
			# Inner back curve returning from +Y to -Y (8 mm thick solid metal wall!)
			thick = 0.009
			for k in range(arc_n - 1, -1, -1):
				t = -1.0 + 2.0 * k / (arc_n - 1)
				ang = t * math.radians(78.0)
				cy = (hy - thick) * math.sin(ang)
				cx = (xb + thick * 0.4) + (xf - xb - thick) * (math.cos(ang) ** 0.72)
				ring.append((cx, cy, z))
			rings.append(ring)
		pb.add_loft(rings, quad="A", cap_start=True, cap_end=True, smooth=False)

		# Brushed steel rectangular viewport bezel frame at eye height (Z = 0.165)
		pb.add_box((0.134, 0.0, 0.165), (0.022, 0.122, 0.046), quad="D", bevel=0.003)
		# Dark recessed rectangular dark-green welding glass filter pane (Quad B -> glossy dark green glass!)
		pb.add_box((0.141, 0.0, 0.165), (0.012, 0.104, 0.032), quad="B")
		# Top & bottom steel horizontal stiffening lips on the viewport frame + 4 corner rivets
		for rz in (0.184, 0.146):
			for ry in (-0.052, 0.052):
				pb.add_ellipsoid((0.144, ry, rz), (0.004, 0.004, 0.004), segs=6, rings=4, quad="D")
		# Subtle angled lower chin crease / spark rib for classic industrial welder profile
		pb.add_box((0.134, 0.0, 0.088), (0.010, 0.072, 0.010), quad="D", bevel=0.002)
		# Side pivot tension knobs + dark matte head-harness straps inside helmet clearance
		for side in (-1.0, 1.0):
			pb.add_cylinder((0.046, side * 0.090, 0.156), (0.046, side * 0.101, 0.156), 0.013, 0.011, segs=8, quad="D")
		_add_head_strap(pb, 0.158, "C", 0.020)
		_add_head_strap(pb, 0.088, "C", 0.016)

	pb.scale_about((0.0, 0.0, HEAD_CENTER_LOCAL_Z), HEAD_SCALE)
	return pb.finish("M_CharPart")


# ------------------------------------------------------------------ EXPORT & BLENDER PREVIEW

def export_glb(obj):
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	path = os.path.join(MESH_DIR, obj.name + ".glb")
	bpy.ops.export_scene.gltf(
		filepath=path,
		export_format="GLB",
		use_selection=True,
		export_yup=True,
		export_apply=True,
		export_materials="PLACEHOLDER",
		export_texcoords=True,
		export_normals=True,
	)


def _tri_count(obj):
	return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def render_preview(objs):
	"""Cycles preview of all 5 outfits/helmets + closeups using our exact Zone shader."""
	scene = bpy.context.scene
	world = bpy.data.worlds.new("PreviewWorld")
	world.use_nodes = True
	bg = world.node_tree.nodes["Background"]
	bg.inputs[0].default_value = (0.14, 0.18, 0.24, 1.0)
	bg.inputs[1].default_value = 0.75
	scene.world = world

	sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
	sun.data.energy = 3.2
	sun.rotation_euler = (math.radians(46), 0, math.radians(-145))
	scene.collection.objects.link(sun)

	scene.render.engine = "CYCLES"
	scene.cycles.device = "CPU"
	scene.cycles.samples = 16
	scene.cycles.use_denoising = False
	scene.render.resolution_x = 1200
	scene.render.resolution_y = 600

	cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
	scene.collection.objects.link(cam)
	scene.camera = cam

	for o in objs.values():
		o.hide_render = True

	def make_zone_mat(name, base_path, zone_path, ca, cb):
		m = bpy.data.materials.new(name)
		m.use_nodes = True
		nt = m.node_tree
		bsdf = nt.nodes["Principled BSDF"]
		bsdf.inputs["Roughness"].default_value = 0.72
		tb = nt.nodes.new("ShaderNodeTexImage")
		tb.image = bpy.data.images.load(base_path)
		tz = nt.nodes.new("ShaderNodeTexImage")
		tz.image = bpy.data.images.load(zone_path)
		tz.image.colorspace_settings.name = "Non-Color"
		sep = nt.nodes.new("ShaderNodeSeparateColor")
		nt.links.new(tz.outputs["Color"], sep.inputs["Color"])
		# Tint = lerp(lerp(white, cb, G), ca, R)
		mix1 = nt.nodes.new("ShaderNodeMix")
		mix1.data_type = "RGBA"
		mix1.inputs["A"].default_value = (1, 1, 1, 1)
		mix1.inputs["B"].default_value = (*cb, 1)
		nt.links.new(sep.outputs["Green"], mix1.inputs["Factor"])
		mix2 = nt.nodes.new("ShaderNodeMix")
		mix2.data_type = "RGBA"
		mix2.inputs["B"].default_value = (*ca, 1)
		nt.links.new(mix1.outputs["Result"], mix2.inputs["A"])
		nt.links.new(sep.outputs["Red"], mix2.inputs["Factor"])
		mul = nt.nodes.new("ShaderNodeMix")
		mul.data_type = "RGBA"
		mul.blend_type = "MULTIPLY"
		mul.inputs["Factor"].default_value = 1.0
		nt.links.new(tb.outputs["Color"], mul.inputs["A"])
		nt.links.new(mix2.outputs["Result"], mul.inputs["B"])
		nt.links.new(mul.outputs["Result"], bsdf.inputs["Base Color"])
		return m

	def make_face_mat(name, face_path, skin):
		m = bpy.data.materials.new(name)
		m.use_nodes = True
		nt = m.node_tree
		bsdf = nt.nodes["Principled BSDF"]
		bsdf.inputs["Roughness"].default_value = 0.62
		tex = nt.nodes.new("ShaderNodeTexImage")
		tex.image = bpy.data.images.load(face_path)
		mix = nt.nodes.new("ShaderNodeMix")
		mix.data_type = "RGBA"
		mix.inputs["A"].default_value = (*skin, 1)
		nt.links.new(tex.outputs["Alpha"], mix.inputs["Factor"])
		nt.links.new(tex.outputs["Color"], mix.inputs["B"])
		nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
		return m

	def place(name, loc, mat=None):
		c = objs[name].copy()
		c.data = objs[name].data.copy()
		c.hide_render = False
		c.location = loc
		if mat:
			c.data.materials[0] = mat
		bpy.context.scene.collection.objects.link(c)

	top_cols = [(0.86, 0.28, 0.08), (0.14, 0.48, 0.28), (0.28, 0.34, 0.20), (0.14, 0.38, 0.86), (0.82, 0.22, 0.22)]
	leg_cols = [(0.14, 0.24, 0.48), (0.48, 0.40, 0.26), (0.24, 0.28, 0.18), (0.14, 0.38, 0.86), (0.16, 0.28, 0.56)]
	helm_cols = [(0.24, 0.34, 0.18), (0.14, 0.16, 0.18), (0.78, 0.14, 0.14), (0.90, 0.72, 0.08), (0.58, 0.62, 0.68)]
	skins = [(0.82, 0.56, 0.40), (0.48, 0.28, 0.18), (0.76, 0.52, 0.36), (0.36, 0.62, 0.24), (0.92, 0.74, 0.60)]
	masks = [0, 5, 2, 3, 4]  # None, Ski Goggles, Gas Mask, Plain White Hockey, Bandana
	for i in range(NUM_OUTFITS):
		y_off = (i - 2.0) * 0.82
		tb = os.path.join(TEX_DIR, f"T_CharOutfit_{i}_Base.png")
		tz = os.path.join(TEX_DIR, f"T_CharOutfit_{i}_Zone.png")
		sec_torso = leg_cols[i] if i == 4 else ((0.14, 0.15, 0.14) if i == 2 else (top_cols[i][0] * 0.6, top_cols[i][1] * 0.6, top_cols[i][2] * 0.6))
		m_torso = make_zone_mat(f"PT_{i}", tb, tz, top_cols[i], sec_torso)
		m_arm = make_zone_mat(f"PA_{i}", tb, tz, top_cols[i], skins[i])
		m_leg = make_zone_mat(f"PL_{i}", tb, tz, leg_cols[i], (0.20, 0.20, 0.22))
		m_face = make_face_mat(f"PF_{i}", os.path.join(TEX_DIR, f"T_CharFace_{i if i != 3 else 0}.png"), skins[i])
		m_helm = make_zone_mat(f"PH_{i}", os.path.join(TEX_DIR, "T_CharHelmet_Base.png"), os.path.join(TEX_DIR, "T_CharHelmet_Zone.png"), helm_cols[i], (0.14, 0.14, 0.16))
		place(f"SM_Char_Pelvis_{i}", (0, y_off, Z_PELVIS), m_leg)
		place(f"SM_Char_Torso_{i}", (0, y_off, Z_PELVIS), m_torso)
		place("SM_Char_Head", (0, y_off, NECK_Z), m_face)
		place(f"SM_Char_Helmet_{i}", (0, y_off, NECK_Z), m_helm)
		if masks[i] > 0:
			m_mask = make_zone_mat(f"PM_{i}", os.path.join(TEX_DIR, f"T_CharMask_{masks[i]}_Base.png"), os.path.join(TEX_DIR, "T_CharMask_Zone.png"), (1, 1, 1), (1, 1, 1))
			place(f"SM_Char_Mask_{masks[i]}", (0, y_off, NECK_Z), m_mask)
		for sn, sg in (("L", 1.0), ("R", -1.0)):
			place(f"SM_Char_UpperArm{sn}_{i}", (0, y_off + sg * SHOULDER_Y, SHOULDER_Z), m_arm)
			place(f"SM_Char_Forearm{sn}_{i}", (0, y_off + sg * SHOULDER_Y, SHOULDER_Z - UPPER_ARM_LEN), m_arm)
			place(f"SM_Char_Thigh{sn}_{i}", (0, y_off + sg * HIP_Y, Z_PELVIS), m_leg)
			place(f"SM_Char_Shin{sn}_{i}", (0, y_off + sg * HIP_Y, Z_PELVIS - THIGH_LEN), m_leg)

	cam.location = (3.7, 0.0, 1.02)
	cam.rotation_euler = (Vector((0.0, 0.0, 0.96)) - cam.location).to_track_quat("-Z", "Y").to_euler()
	cam.data.lens = 36
	scene.render.filepath = os.path.join(OUT, "preview_lineup.png")
	bpy.ops.render.render(write_still=True)
	log("rendered preview_lineup.png")


def build_all_meshes(do_preview=False):
	bpy.ops.wm.read_factory_settings(use_empty=True)
	os.makedirs(MESH_DIR, exist_ok=True)
	objs = {}

	objs["SM_Char_Head"] = build_head()
	for i in range(NUM_OUTFITS):
		objs[f"SM_Char_Pelvis_{i}"] = build_pelvis(i)
		objs[f"SM_Char_Torso_{i}"] = build_torso(i)
		for sn, sg in (("L", 1.0), ("R", -1.0)):
			objs[f"SM_Char_UpperArm{sn}_{i}"] = build_upper_arm(i, sn, sg)
			objs[f"SM_Char_Forearm{sn}_{i}"] = build_forearm(i, sn, sg)
			objs[f"SM_Char_Thigh{sn}_{i}"] = build_thigh(i, sn, sg)
			objs[f"SM_Char_Shin{sn}_{i}"] = build_shin(i, sn, sg)
	for i in range(NUM_HELMETS):
		objs[f"SM_Char_Helmet_{i}"] = build_helmet(i)
	for i in range(1, NUM_MASKS + 1):
		objs[f"SM_Char_Mask_{i}"] = build_mask(i)

	for obj in objs.values():
		export_glb(obj)

	head_t = _tri_count(objs["SM_Char_Head"])
	max_helm = max(_tri_count(objs[f"SM_Char_Helmet_{i}"]) for i in range(NUM_HELMETS))
	max_mask = max(_tri_count(objs[f"SM_Char_Mask_{i}"]) for i in range(1, NUM_MASKS + 1))
	max_outfit = 0
	for i in range(NUM_OUTFITS):
		ot = _tri_count(objs[f"SM_Char_Pelvis_{i}"]) + _tri_count(objs[f"SM_Char_Torso_{i}"])
		for sn in ("L", "R"):
			ot += _tri_count(objs[f"SM_Char_UpperArm{sn}_{i}"])
			ot += _tri_count(objs[f"SM_Char_Forearm{sn}_{i}"])
			ot += _tri_count(objs[f"SM_Char_Thigh{sn}_{i}"])
			ot += _tri_count(objs[f"SM_Char_Shin{sn}_{i}"])
		max_outfit = max(max_outfit, ot)
		log(f"outfit {i}: {ot} tris (with head {head_t} + max helmet {max_helm} + max mask {max_mask} = {ot + head_t + max_helm + max_mask} tris)")
	log(f"exported {len(objs)} meshes (worst-case figure = {max_outfit + head_t + max_helm + max_mask} tris)")
	if do_preview:
		render_preview(objs)
	log("DONE")


if __name__ == "__main__":
	if bpy is None:
		generate_all_textures()
		log("TEXTURES DONE")
	else:
		extra = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
		build_all_meshes(do_preview="--preview" in extra)
