"""T_Flame: 32 looping frames (8 x 4, 128 x 256 each) of a real simulated flame for the fire breathers (UFlameJetComponent).

Source: "Flame03" of Unity Labs' free VFX image sequences (CC0, Houdini simulation), 40 of its frames in one sheet:
SourceArt/ThirdParty/unity_vfx/flame03_frames.png. System Python (numpy + Pillow). Run by gen_art.py and tools/build-castle-extras.sh.
"""
import os

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SHEET = os.path.join(ROOT, "SourceArt", "ThirdParty", "unity_vfx", "flame03_frames.png")
OUT = os.path.join(ROOT, "SourceArt", "Generated", "Textures", "T_Flame.png")
W, H, COLS = 128, 240, 8
FRAMES, TOTAL = 32, 40


def make_flame():
	s = np.asarray(Image.open(SHEET).convert("RGB"), np.float32) / 255
	f = [s[(i // COLS) * H:(i // COLS + 1) * H, (i % COLS) * W:(i % COLS + 1) * W] for i in range(TOTAL)]
	# The last frames fade into the ones just before the first, so the loop has no jump.
	extra = TOTAL - FRAMES
	loop = f[extra:]
	for k in range(extra):
		t = (k + 1) / (extra + 1)
		i = FRAMES - extra + k
		loop[i] = loop[i] * (1 - t) + f[k] * t
	# Nothing may touch a cell's edge (it would show as a line).
	x = np.linspace(0, 1, W)
	y = np.linspace(0, 1, 256)
	soft = lambda v, e: np.clip(np.minimum(v, 1 - v) / e, 0, 1)
	edge = soft(x, 0.06)[None, :] * np.clip(y / 0.05, 0, 1)[:, None] 
	# The burner's flat bottom becomes a soft round one.
	edge = edge * np.clip((1 - y[:, None] - 0.01 - 0.9 * (x[None, :] - 0.5) ** 2) / 0.13, 0, 1) ** 1.5
	out = np.zeros((256 * 4, W * 8, 4), np.float32)
	for i, a in enumerate(loop):
		im = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((W, 256), Image.BICUBIC)
		c = np.asarray(im, np.float32) / 255 * edge[..., None]
		cell = out[(i // 8) * 256:(i // 8 + 1) * 256, (i % 8) * W:(i % 8 + 1) * W]
		cell[..., :3] = c
		cell[..., 3] = np.clip(c[..., 0] * 1.05, 0, 1)
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	# (Fully clear pixels keep their black colour: the material adds the colour, it doesn't multiply it by alpha.)
	Image.fromarray((out * 255 + 0.5).astype(np.uint8), "RGBA").save(OUT)


if __name__ == "__main__":
	make_flame()
