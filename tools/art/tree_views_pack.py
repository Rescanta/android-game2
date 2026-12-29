"""Pack the pictures of tree_views.py: T_TreeViews (colour, alpha = shape) and T_TreeViewsN (direction, alpha = leaves), 16 x 8
cells: tree t, view v is column (t % 4) * 4 + v % 4, row (t // 4) * 2 + v // 4. And one upright picture mesh per tree
(SM_TreeCard_<t>, true size in metres, foot at 0, UVs of its view 0; M_TreeView turns it to the camera and picks the view).
  python3 tree_views_pack.py VIEW_DIR
"""
import json
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_art

COLS, ROWS, VIEWS = 16, 8, 8


def bleed(rgb, alpha):
	"""Empty pixels take the colour of the nearest tree pixels, so the edges stay right in the smaller mips."""
	cover = (alpha > 0.01).astype(np.float32)
	fill = rgb * cover
	for _ in range(24):  # one pixel further each time
		near, count = np.zeros_like(fill), np.zeros_like(cover)
		for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
			near += np.roll(fill * cover, (dx, dy), (0, 1))
			count += np.roll(cover, (dx, dy), (0, 1))
		new = (cover == 0) & (count > 0)
		fill = np.where(new, near / np.maximum(count, 1), fill)
		cover = np.where(new, 1.0, cover)
	mean = (rgb * alpha).sum((0, 1)) / alpha.sum()
	return np.where(cover > 0, fill, mean)


def linear(x):
	"""Blender wrote every number sRGB-encoded: undo that (the colours are the textures' own numbers then, sRGB already)."""
	x = x / 255.0
	return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4) * 255.0


def main():
	src = sys.argv[1]
	sizes = json.load(open(os.path.join(src, "sizes.json")))
	load = lambda t, v, k: np.asarray(Image.open(os.path.join(src, "view_%d_%d_%s.png" % (t, v, k))).convert("RGBA")).astype(np.float32)
	cell = load(0, 0, "c").shape[0]
	col = np.zeros((ROWS * cell, COLS * cell, 4), np.float32)
	nrm = np.zeros((ROWS * cell, COLS * cell, 4), np.float32)
	for t in range(len(sizes)):
		for v in range(VIEWS):
			x, y = ((t % 4) * 4 + v % 4) * cell, ((t // 4) * 2 + v // 4) * cell
			c, n, m = load(t, v, "c"), load(t, v, "n"), load(t, v, "m")
			a = c[..., 3:] / 255.0
			col[y:y + cell, x:x + cell] = np.concatenate([bleed(linear(c[..., :3]), a), c[..., 3:]], -1)
			nrm[y:y + cell, x:x + cell] = bleed(linear(np.concatenate([n[..., :3], m[..., :1]], -1)), a)
	tex = gen_art.TEX
	nrm = nrm.reshape(ROWS * cell // 2, 2, COLS * cell // 2, 2, 4).mean((1, 3))  # half the size is plenty for the light
	for x, name in ((col, "T_TreeViews"), (nrm, "T_TreeViewsN")):
		Image.fromarray(np.clip(x + 0.5, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(tex, name + ".png"))
	for t, (half, low, height) in enumerate(sizes):
		u, w = (t % 4) * 4 / COLS, (t // 4) * 2 / ROWS
		m = gen_art.MeshBuilder()
		p = [np.array([x, 0.0, z]) for z in (low, low + height) for x in (-half, half)]
		m.add(p, [(0, 1, 2), (1, 3, 2)], [(u, w + 1 / ROWS), (u + 1 / COLS, w + 1 / ROWS), (u, w), (u + 1 / COLS, w)])
		m.write("SM_TreeCard_%d" % t)
	print("[tree_views_pack] %d trees x %d views, %d px each" % (len(sizes), VIEWS, cell))


main()
