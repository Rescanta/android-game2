"""The bare trees standing deep in the Lake's fog (user's wish: real 3D trees only in the first row): one picture of each tree of
dead_trees.py, side by side in T_DeadTreeViews, each on an upright card (SM_DeadTreeCard_<n>, true size, foot at 0) that
M_DeadTreeView turns to the camera, so it never looks squashed from the side.
  python3 dead_tree_pictures.py     (after T_QT_Bark.png exists: tools/build-dead-trees.sh)
"""
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dead_trees
import gen_art

W, H, FINE = 256, 256, 4  # pixels per tree; drawn this many times finer


def draw(verts, faces, half, low, high, bark):
	"""Seen from the side (along y), the nearest surface wins; the bark alone (its Tint and the light come in the game)."""
	w, h = W * FINE, H * FINE
	out, depth = np.zeros((h, w, 4), np.float32), np.full((h, w), np.inf)
	V = np.asarray(verts, float)
	P = np.stack([(V[:, 0] + half) / (2 * half) * w, (high - V[:, 2]) / (high - low) * h, V[:, 1]], -1)
	for idx, uv in faces:
		for k in range(1, len(idx) - 1):
			p, t = P[[idx[0], idx[k], idx[k + 1]]], np.asarray([uv[0], uv[k], uv[k + 1]])
			(x0, y0), (x1, y1) = np.floor(p[:, :2].min(0)).astype(int), np.ceil(p[:, :2].max(0)).astype(int) + 1
			x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, w), min(y1, h)
			area = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[2, 0] - p[0, 0]) * (p[1, 1] - p[0, 1])
			if x0 >= x1 or y0 >= y1 or abs(area) < 1e-9:
				continue
			X, Y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
			a = ((p[1, 0] - X) * (p[2, 1] - Y) - (p[2, 0] - X) * (p[1, 1] - Y)) / area
			b = ((p[2, 0] - X) * (p[0, 1] - Y) - (p[0, 0] - X) * (p[2, 1] - Y)) / area
			c = 1 - a - b
			z = a * p[0, 2] + b * p[1, 2] + c * p[2, 2]
			D, O = depth[y0:y1, x0:x1], out[y0:y1, x0:x1]
			on = (a >= 0) & (b >= 0) & (c >= 0) & (z < D)
			s = a[..., None] * t[0] + b[..., None] * t[1] + c[..., None] * t[2]
			i, j = (s[..., 1] * bark.shape[0]).astype(int) % bark.shape[0], (s[..., 0] * bark.shape[1]).astype(int) % bark.shape[1]
			D[on] = z[on]
			O[on, :3] = bark[i, j][on]
			O[on, 3] = 255
	cover = out[..., 3:] / 255
	small = lambda x: x.reshape(H, FINE, W, FINE, -1).mean((1, 3))
	k = small(cover)
	mean = bark.mean((0, 1))
	rgb = np.where(k > 0, small(out[..., :3] * cover) / np.maximum(k, 1e-4), mean)
	return np.concatenate([rgb, np.clip(k * 1.6, 0, 1) * 255], -1)  # (thin branches count a little more, or they break up)


def main():
	bark = np.asarray(Image.open(os.path.join(gen_art.TEX, "T_QT_Bark.png")).convert("RGB"), np.float32)
	cells = []
	for n in range(dead_trees.NUM):
		verts, faces = dead_trees.build(n)
		V = np.asarray(verts, float)
		half, low, high = np.abs(V[:, 0]).max() * 1.03, -0.3, V[:, 2].max() * 1.02
		cells.append(draw(verts, faces, half, low, high, bark))
		m = gen_art.MeshBuilder()
		u0, u1 = n / dead_trees.NUM, (n + 1) / dead_trees.NUM
		m.add([np.array([x, 0.0, z]) for z in (low, high) for x in (-half, half)], [(0, 1, 2), (1, 3, 2)], [(u0, 1), (u1, 1), (u0, 0), (u1, 0)])
		m.write("SM_DeadTreeCard_%d" % n)
	Image.fromarray(np.clip(np.concatenate(cells, 1), 0, 255).astype(np.uint8), "RGBA").save(os.path.join(gen_art.TEX, "T_DeadTreeViews.png"))
	print("[dead_trees] %d pictures" % len(cells))


if __name__ == "__main__":
	main()
