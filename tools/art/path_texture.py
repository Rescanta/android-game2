"""T_Path: the ground of the Lake map's footpaths, from the user's own photo (SourceArt/Reference/path_ground.jpg).

The photo looks along the ground at a slant, so it is first laid flat (stones as if seen from straight above, near and far
ones the same scale), its light evened out, then pieces of it are quilted into a square that is seamless both ways.
Seeded, system Python (numpy + Pillow). Run by gen_art.py and tools/build-path.sh.
"""
import os

import numpy as np
from PIL import Image

import old_tree

PHOTO = os.path.join(old_tree.ROOT, "SourceArt", "Reference", "path_ground.jpg")
OUT = os.path.join(old_tree.ROOT, "SourceArt", "Generated", "Textures", "T_Path.png")
N = 1024
FOCAL, SIN, COS = 1428.0, 0.8829, 0.4695  # a phone held looking 62 degrees down, 70 degrees wide
TOP = 400  # above this row the photo is out of focus


def lay_flat(px_per_h):
	"""The photo's ground as a flat picture; px_per_h = pixels per camera height."""
	im = Image.open(PHOTO).convert("RGB")
	w, h = im.size

	def ahead(row):
		v = (row - h / 2) / FOCAL
		return (COS - v * SIN) / (SIN + v * COS)

	near, far = ahead(h - 1), ahead(TOP)
	half = w / 2 / FOCAL / (SIN + (h / 2) / FOCAL * COS)  # half width of the nearest row
	ow, oh = int(2 * half * px_per_h), int((far - near) * px_per_h)

	def photo_at(x, y):
		gx, gy = x / px_per_h - half, far - y / px_per_h
		z = gy * COS + SIN
		return w / 2 + FOCAL * gx / z, h / 2 + FOCAL * (COS - gy * SIN) / z

	# PIL wants the 8 numbers of the projection from the flat picture into the photo.
	rows, rhs = [], []
	for x, y in ((0, 0), (ow, 0), (ow, oh), (0, oh)):
		u, v = photo_at(x, y)
		rows += [[x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -v * x, -v * y]]
		rhs += [u, v]
	flat = im.transform((ow, oh), Image.PERSPECTIVE, np.linalg.solve(np.array(rows), np.array(rhs)).tolist(), Image.BICUBIC)
	return np.asarray(flat, np.float32) / 255


def make_path():
	rng = np.random.default_rng(11)
	a = lay_flat(900)
	# Even out the broad light and colour, or every repeat would show as a blotch.
	pad = 200
	for c in range(3):
		low = old_tree.blur(np.pad(a[..., c], pad, mode="reflect"), 90)[pad:-pad, pad:-pad]
		a[..., c] = np.clip(a[..., c] * (a[..., c].mean() / low) ** 0.85, 0, 1)
	canvas, filled = np.zeros((N, N, 3), np.float32), np.zeros((N, N), np.float32)
	size, step, used = 352, N // 4, []
	for r in range(4):
		for c in range(4):
			y, x = r * step, c * step + (r % 2) * step // 2
			ys, xs = np.ix_((y + np.arange(size)) % N, (x + np.arange(size)) % N)
			old, was = canvas[ys, xs], filled[ys, xs]
			tried = []
			for _ in range(300):
				gx, gy = rng.integers(0, a.shape[1] - size + 1), rng.integers(0, a.shape[0] - size + 1)
				p = a[gy:gy + size, gx:gx + size]
				flip = rng.random() < 0.5
				p = p[:, ::-1] if flip else p
				near = min((max(abs(gx - q[0]), abs(gy - q[1])) / 150 for q in used), default=9)
				e = (((old - p)[::4, ::4] ** 2).sum(axis=2) * was[::4, ::4]).sum() + 1
				tried.append((e * (1 + 2 * max(0, 1 - near)), gx, gy, p))
			best = min(tried, key=lambda q: q[0])
			used.append(best[1:3])
			old_tree.paste(canvas, filled, best[3], x, y, size - step)
	assert filled.min() > 0
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	Image.fromarray((np.clip(canvas, 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT)


if __name__ == "__main__":
	make_path()
