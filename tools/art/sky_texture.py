"""T_LakeSky: the Lake map's sky from the user's own photo (SourceArt/Reference/lake_sky.jpg).

The upper half of the sky unrolled (4096 = once round, 1024 = zenith at the top .. horizon at the bottom): the photo's blue
by height, and its cloud cut out and set round the sky at several sizes, some mirrored. Alpha = where the clouds are, so
M_LakeSky can swap the blue for the evening / night sky and tint the clouds. System Python (numpy + Pillow); run by gen_art.py
and tools/build-lake-photos.sh.
"""
import os

import numpy as np
from PIL import Image

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PHOTO = os.path.join(ROOT, "SourceArt", "Reference", "lake_sky.jpg")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Textures", "T_LakeSky.png")
W, H = 4096, 1024
# (degrees round, degrees up, width in degrees, height squash, mirrored, turned by)
CLOUDS = [(5, 30, 44, 1, False, 0), (62, 17, 22, .8, True, 0), (95, 42, 34, .9, False, 12), (140, 20, 30, .75, True, -6),
	(182, 34, 46, 1, True, 0), (236, 15, 20, .7, False, 0), (262, 40, 30, .9, False, -14), (300, 22, 34, .8, True, 5),
	(338, 12, 16, .7, False, 0), (30, 62, 26, .8, True, 20), (210, 60, 24, .8, False, 170)]


def cut_cloud(photo):
	"""The photo's cloud as RGBA: how much redder than the blue behind it = how solid."""
	c = photo[45:525, 0:830]
	blue = np.array([.115, .34, .60], np.float32)
	behind = np.interp(np.arange(45, 525), [0, 1124], [.10, .20])[:, None]
	a = np.clip((c[..., 0] - behind - .04) / (.52 - behind), 0, 1)
	a[:, :60] *= np.linspace(0, 1, 60) ** .7  # the photo's edge cuts the cloud off
	a = a * a * (3 - 2 * a)
	rgb = np.clip((c - (1 - a[..., None]) * blue) / np.maximum(a[..., None], .15), 0, 1)
	rgb = np.maximum(rgb, .55 * a[..., None])
	return Image.fromarray((np.dstack([rgb, a]) * 255).astype(np.uint8), "RGBA")


def make_sky():
	photo = np.asarray(Image.open(PHOTO).convert("RGB"), np.float32) / 255
	# The photo's empty right half, row by row: its bottom = the horizon, its top = 65 degrees up.
	col = photo[:, 1000:1900].mean(axis=1)
	kernel = np.ones(61) / 61
	col = np.stack([np.convolve(np.pad(col[:, c], 30, mode="edge"), kernel, "valid") for c in range(3)], 1)
	row = np.clip((1 - np.linspace(90, 0, H) / 65) * 1124, 0, 1124)
	blue = np.stack([np.interp(row, np.arange(len(col)), col[:, c]) for c in range(3)], 1)
	sky = np.repeat((blue ** 1.45)[:, None], W, 1)  # deeper: the game's exposure lifts it back to the photo's blue
	mask = np.zeros((H, W), np.float32)
	cloud = cut_cloud(photo)
	px = W / 360
	for yaw, up, width, squash, mirrored, turn in CLOUDS:
		p = cloud.transpose(Image.FLIP_LEFT_RIGHT) if mirrored else cloud
		w, h = int(width * px / np.cos(np.radians(up))), int(width * px * 480 / 830 * squash)
		p = np.asarray(p.rotate(turn, expand=True, resample=Image.BICUBIC).resize((w, h), Image.LANCZOS), np.float32) / 255
		ys = int((90 - up) / 90 * H - h / 2) + np.arange(h)
		ok = (ys >= 0) & (ys < H)
		ix = np.ix_(ys[ok], (int(yaw * px) + np.arange(w)) % W)
		a = p[ok][..., 3]
		sky[ix] = sky[ix] * (1 - a[..., None]) + p[ok][..., :3] * a[..., None]
		mask[ix] = np.maximum(mask[ix], a)
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	Image.fromarray((np.clip(np.dstack([sky, mask]), 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(OUT)


if __name__ == "__main__":
	make_sky()
