#!/usr/bin/env python3
"""T_LakeCastleStone: seamless tileable mossy old stone wall from the user's photo
(SourceArt/Reference/lake_castle_wall.jpg, 2000x1125).

Uses gentle low-frequency illumination flattening and periodic dynamic-programming minimum-error
boundary seams (Image Quilting) to build a seamless 2048x1024 (2:1) texture that keeps nearly the
whole photo intact (rough pale limestone blocks, moss pads, ivy vines and ferns) with minimal tiling
repetition across large 3+ storey castle walls.

Seeded/deterministic, system Python (numpy + Pillow). Run by gen_art.py and tools/build-lake-castle.sh.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PHOTO = os.path.join(ROOT, "SourceArt", "Reference", "lake_castle_wall.jpg")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Textures", "T_LakeCastleStone.png")
OUT_W, OUT_H = 2048, 1024


def _min_seam_vertical(err, periodic=False):
	"""Dynamic-programming minimum-error vertical seam through err (H, W)."""
	h, w = err.shape
	dp = np.empty_like(err)
	back = np.empty((h, w), dtype=np.int32)

	def run_dp(start_row):
		dp[0] = start_row
		for y in range(1, h):
			prev = dp[y - 1]
			left = np.empty(w, dtype=np.float32)
			left[0] = 1e30
			left[1:] = prev[:-1]
			right = np.empty(w, dtype=np.float32)
			right[-1] = 1e30
			right[:-1] = prev[1:]
			best = prev.copy()
			idx = np.arange(w, dtype=np.int32)
			m_l = left < best
			best = np.where(m_l, left, best)
			idx = np.where(m_l, idx - 1, idx)
			m_r = right < best
			best = np.where(m_r, right, best)
			idx = np.where(m_r, np.arange(w, dtype=np.int32) + 1, idx)
			dp[y] = err[y] + best
			back[y] = idx

	if not periodic:
		run_dp(err[0])
		col = int(np.argmin(dp[-1]))
	else:
		best_cost = 1e30
		best_c = w // 2
		for c in range(0, w, 8):
			s = np.full(w, 1e30, dtype=np.float32)
			s[c] = err[0, c]
			run_dp(s)
			cost = float(dp[-1, c])
			if cost < best_cost:
				best_cost = cost
				best_c = c
		s = np.full(w, 1e30, dtype=np.float32)
		s[best_c] = err[0, best_c]
		run_dp(s)
		col = best_c

	seam = np.empty(h, dtype=np.int32)
	seam[-1] = col
	for y in range(h - 1, 0, -1):
		col = int(back[y, col])
		seam[y - 1] = col
	return seam


def _blend_vertical_seam(a, b, seam, feather=4.0):
	"""Blend two (H, ov, 3) strips across seam with small Gaussian feather."""
	h, ov = a.shape[:2]
	xs = np.arange(ov, dtype=np.int32)[None, :]
	mask = (xs >= seam[:, None]).astype(np.float32)
	if feather > 0:
		m_img = Image.fromarray((mask * 255.0 + 0.5).astype(np.uint8), "L")
		m_img = m_img.filter(ImageFilter.GaussianBlur(radius=feather))
		mask = np.asarray(m_img, dtype=np.float32) / 255.0
	return a * (1.0 - mask[..., None]) + b * mask[..., None]


def make_wall(preview_out=None):
	if not os.path.exists(PHOTO):
		print("no lake castle wall photo at", PHOTO)
		return
	src = Image.open(PHOTO).convert("RGB")
	rgb = np.asarray(src, dtype=np.float32) / 255.0
	sh, sw = rgb.shape[:2]

	# Gentle low-frequency brightness flattening so large walls don't show repeating light/dark bands,
	# while preserving the vivid contrast between pale limestone blocks and dark moss/ivy crevices.
	lum = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
	lum_small = Image.fromarray(np.clip(lum * 255.0, 0, 255).astype(np.uint8), "L").resize((12, 8), Image.BILINEAR)
	lum_blur = np.asarray(lum_small.resize((sw, sh), Image.BICUBIC), dtype=np.float32) / 255.0
	gain = np.clip((float(lum.mean()) / np.maximum(lum_blur, 0.08)) ** 0.55, 0.88, 1.14)
	rgb = np.clip(rgb * gain[..., None], 0.0, 1.0)

	# Photo is 2000 x 1125 (~1.78:1). Use a 1680 x 925 tile (~1.82:1) with generous overlap strips
	# (320 px horizontal, 200 px vertical) so DP finds natural stone-mortar & ivy crevices for the seam.
	ov_y = min(200, sh // 5)
	tile_h = sh - ov_y  # 925
	ov_x = min(320, sw // 6)
	tile_w = sw - ov_x  # 1680
	crop = rgb[:tile_h + ov_y, :tile_w + ov_x]

	# Horizontal wrap: right_ov blends into left_ov along minimum-error vertical seam.
	left_ov = crop[:, :ov_x]
	right_ov = crop[:, tile_w:tile_w + ov_x]
	err_h = np.sum((left_ov - right_ov) ** 2, axis=2)
	seam_h = _min_seam_vertical(err_h, periodic=False)
	horiz = crop[:, :tile_w].copy()
	horiz[:, :ov_x] = _blend_vertical_seam(right_ov, left_ov, seam_h, feather=4.5)

	# Vertical wrap (periodic so x=0 and x=tile_w-1 meet cleanly with no kink).
	top_ov = horiz[:ov_y, :]
	bot_ov = horiz[tile_h:tile_h + ov_y, :]
	err_v = np.sum((top_ov - bot_ov) ** 2, axis=2).T
	seam_v = _min_seam_vertical(err_v, periodic=True)
	seamless = horiz[:tile_h, :].copy()
	blended_v = _blend_vertical_seam(
		np.transpose(bot_ov, (1, 0, 2)),
		np.transpose(top_ov, (1, 0, 2)),
		seam_v, feather=4.5)
	seamless[:ov_y, :] = np.transpose(blended_v, (1, 0, 2))

	out = Image.fromarray((np.clip(seamless, 0, 1) * 255.0 + 0.5).astype(np.uint8), "RGB")
	out = out.resize((OUT_W, OUT_H), Image.LANCZOS)
	out = out.filter(ImageFilter.UnsharpMask(radius=1.0, percent=55, threshold=2))
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	out.save(OUT)
	print(f"[lake_castle_wall] wrote {OUT} ({OUT_W}x{OUT_H}, src tile {tile_w}x{tile_h})")

	if preview_out:
		os.makedirs(os.path.dirname(preview_out), exist_ok=True)
		tile_arr = np.asarray(out)
		tiled = np.tile(tile_arr, (2, 2, 1))
		Image.fromarray(tiled).resize((1600, 800), Image.LANCZOS).save(preview_out)
		print(f"[lake_castle_wall] wrote 2x2 preview {preview_out}")


if __name__ == "__main__":
	preview = sys.argv[1] if len(sys.argv) > 1 else None
	make_wall(preview)
