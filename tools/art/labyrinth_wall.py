"""T_LabyrinthWall: the Labyrinth mode's stone walls, from the user's natural fieldstone wall photo
(SourceArt/Reference/labyrinth_wall.jpg). Made seamless like the house wall and castle stair stone
(house_stone.py: DP cut winds through the mortar so stones stay whole and sharp across tile seams).
System Python (numpy + Pillow). Run by gen_art.py and tools/build-labyrinth.sh.
"""
import os

import numpy as np
from PIL import Image

import house_stone
import old_tree

PHOTO = os.path.join(old_tree.ROOT, "SourceArt", "Reference", "labyrinth_wall.jpg")
OUT = os.path.join(old_tree.ROOT, "SourceArt", "Generated", "Textures", "T_LabyrinthWall.png")
N = 1024


def make_labyrinth_wall():
	im = Image.open(PHOTO).convert("RGB")
	h = house_stone.PERIOD + 200
	im = im.resize((round(im.width * h / im.height), h), Image.LANCZOS)
	a = np.asarray(im, np.float32) / 255.0
	# Even out broad lighting across the photo so tall 5m labyrinth walls don't band.
	pad = 200
	light = old_tree.blur(np.pad(a.mean(axis=2), pad, mode="reflect"), 120)[pad:-pad, pad:-pad]
	a = np.clip(a * ((light.mean() / np.maximum(light, 0.05)) ** 0.75)[..., None], 0.0, 1.0)
	flat = lambda p: np.zeros(p.shape[:2], np.float32)  # neutral grey-brown stones & mortar: match colour directly
	a = house_stone.wrap_x(a, False, flat)
	a = house_stone.wrap_x(a.transpose(1, 0, 2), True, flat).transpose(1, 0, 2)
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	Image.fromarray((np.clip(a, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)).resize((N, N), Image.LANCZOS).save(OUT)
	print(f"[labyrinth_wall] wrote {OUT} ({N}x{N})")


if __name__ == "__main__":
	make_labyrinth_wall()
