"""T_CastleRailStone: the castle stairs' handrails and their side away from the courtyard, from the user's photo of a stone wall
(SourceArt/Reference/castle_handrail.jpg). Made seamless like the house's wall (house_stone.py: the cut winds between the stones).
System Python (numpy + Pillow). Run by gen_art.py and tools/build-castle-extras.sh.
"""
import os

import numpy as np
from PIL import Image

import house_stone
import old_tree

PHOTO = os.path.join(old_tree.ROOT, "SourceArt", "Reference", "castle_handrail.jpg")
OUT = os.path.join(old_tree.ROOT, "SourceArt", "Generated", "Textures", "T_CastleRailStone.png")
N = 1024


def make_stair_stone():
	im = Image.open(PHOTO).convert("RGB")
	h = house_stone.PERIOD + 200  # the tile is most of the photo's height
	im = im.resize((round(im.width * h / im.height), h), Image.LANCZOS)
	a = np.asarray(im, np.float32) / 255
	pad = 200
	light = old_tree.blur(np.pad(a.mean(axis=2), pad, mode="reflect"), 120)[pad:-pad, pad:-pad]
	a = np.clip(a * ((light.mean() / light) ** 0.8)[..., None], 0, 1)
	flat = lambda p: np.zeros(p.shape[:2], np.float32)  # this mortar has the stones' colours: only the match counts
	a = house_stone.wrap_x(a, False, flat)
	a = house_stone.wrap_x(a.transpose(1, 0, 2), True, flat).transpose(1, 0, 2)
	os.makedirs(os.path.dirname(OUT), exist_ok=True)
	Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((N, N), Image.LANCZOS).save(OUT)


if __name__ == "__main__":
	make_stair_stone()
