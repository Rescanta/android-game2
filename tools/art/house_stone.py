"""T_Brick: the walls of the Lake map's house, from the user's own photo of a stone wall (SourceArt/Reference/house_stone.jpg).

A square of the photo is made seamless both ways by a cut that winds through the mortar between the stones (dynamic
programming), so the stones stay whole and sharp where the tiles meet, not faded into each other.
No randomness, system Python (numpy + Pillow). Run by gen_art.py and tools/build-lake-photos.sh.
"""
import os

import numpy as np
from PIL import Image

import old_tree

PHOTO = os.path.join(old_tree.ROOT, "SourceArt", "Reference", "house_stone.jpg")
OUT = os.path.join(old_tree.ROOT, "SourceArt", "Generated", "Textures", "T_Brick.png")
N = 1024
WORK = 0.8  # the photo is worked on at this size
PERIOD = 1024  # pixels of the shrunk photo that make one tile


def stoniness(a):
	"""0 = grey mortar, 1 = stone (red)."""
	red = old_tree.blur(a[..., 0] - a[..., 1:].mean(axis=2), 2)
	return np.clip((red - 0.03) / 0.08, 0, 1)


def cut(cost, start=None):
	"""Cheapest top-to-bottom path (one column per row, moving at most 2 columns a row)."""
	h, w = cost.shape
	total = cost[0].copy()
	if start is not None:
		total[np.arange(w) != start] = 1e9
	back = np.zeros((h, w), np.int32)
	cols = np.arange(w)
	for y in range(1, h):
		best, arg = np.full(w, 1e18), cols.copy()
		for d in (-2, -1, 0, 1, 2):
			moved = np.full(w, 1e18)
			if d < 0:
				moved[-d:] = total[:d]
			elif d > 0:
				moved[:-d] = total[d:]
			else:
				moved[:] = total
			moved += 0.02 * abs(d)
			better = moved < best
			best[better], arg[better] = moved[better], cols[better] + d
		total, back[y] = best + cost[y], arg
	end = int(np.argmin(total)) if start is None else start
	path = np.zeros(h, np.int32)
	path[-1] = end
	for y in range(h - 1, 0, -1):
		path[y - 1] = back[y][path[y]]
	return float(total[end]), path


def wrap_x(a, closed, stoniness=stoniness):
	"""Make a (wider than PERIOD) wrap round left-right; closed = the cut must end where it starts (a already wraps up-down)."""
	best = None
	for x0 in range(0, a.shape[1] - PERIOD - 160 + 1, 8):
		for ov in {160, min(420, a.shape[1] - PERIOD - x0)}:
			left, right = a[:, x0:x0 + ov], a[:, x0 + PERIOD:x0 + PERIOD + ov]
			cost = ((left - right) ** 2).sum(axis=2) * 2 + stoniness(left) + stoniness(right) + 0.02
			cost[:, :8] = cost[:, -8:] = 50
			total, path = cut(cost)
			if closed:
				total, path = min((cut(cost, int(s)) for s in {int(path[0]), int(path[-1]), int(path[len(path) // 2])}), key=lambda q: q[0])
			if best is None or total < best[0]:
				best = (total, x0, ov, path)
	total, x0, ov, path = best
	print(f"[house_stone] cut at {x0}, overlap {ov}, cost {total:.0f}")
	out = a[:, x0:x0 + PERIOD].copy()
	blend = np.clip((np.arange(ov)[None, :] - path[:, None]) / 4 + 0.5, 0, 1)[..., None]  # 4 px soft edge
	out[:, :ov] = a[:, x0 + PERIOD:x0 + PERIOD + ov] * (1 - blend) + a[:, x0:x0 + ov] * blend
	return out


def make_house_stone():
	im = Image.open(PHOTO).convert("RGB")
	im = im.resize((round(im.width * WORK), round(im.height * WORK)), Image.LANCZOS)
	a = np.asarray(im, np.float32) / 255
	# Even out the broad light, or every repeat would show as a blotch.
	pad = 200
	light = old_tree.blur(np.pad(a.mean(axis=2), pad, mode="reflect"), 120)[pad:-pad, pad:-pad]
	a = np.clip(a * ((light.mean() / light) ** 0.8)[..., None], 0, 1)
	a = wrap_x(a, False)
	a = wrap_x(a.transpose(1, 0, 2), True).transpose(1, 0, 2)
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((N, N), Image.LANCZOS).save(OUT)


if __name__ == "__main__":
	make_house_stone()
