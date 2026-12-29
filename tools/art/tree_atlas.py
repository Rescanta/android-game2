"""Pack the 8 rendered tree-clump pictures (tree_clumps.py, 2:1) into one texture: T_TreeClumps, 2 x 4 cells. Transparent pixels
get the colour of the nearest tree pixel, so the edges don't turn dark in the smaller mip levels.
  python3 tree_atlas.py CLUMP_DIR OUT.png
"""
import sys

import numpy as np
from PIL import Image, ImageFilter

card_dir, out = sys.argv[1:3]
cells = [Image.open("%s/clump_%d.png" % (card_dir, i)).convert("RGBA") for i in range(8)]
cols = 2
cw, ch = cells[0].width, cells[0].height
atlas = Image.new("RGBA", (cw * cols, ch * ((len(cells) + cols - 1) // cols)), (0, 0, 0, 0))
for i, im in enumerate(cells):
	atlas.paste(im, ((i % cols) * cw, (i // cols) * ch))
a = np.asarray(atlas).astype(np.float32)
rgb, alpha = a[..., :3], a[..., 3:] / 255.0
# Bleed colour outwards: repeatedly blur premultiplied colour and coverage, fill only the empty pixels.
fill_rgb, fill_a = rgb * alpha, alpha.copy()
for radius in (2, 4, 8, 16, 32):
	pr = np.asarray(Image.fromarray(np.clip(fill_rgb, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius))).astype(np.float32)
	pa = np.asarray(Image.fromarray((fill_a[..., 0] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius))).astype(np.float32)[..., None] / 255.0
	bled = pr / np.maximum(pa, 1e-3)
	empty = fill_a < 0.01
	fill_rgb = np.where(empty, bled * np.minimum(pa * 50, 1), fill_rgb)
	fill_a = np.where(empty & (pa > 0.001), np.minimum(pa * 50, 1), fill_a)
out_rgb = np.where(alpha > 0.01, rgb, fill_rgb / np.maximum(fill_a, 1e-3))
res = np.concatenate([np.clip(out_rgb, 0, 255), a[..., 3:]], axis=-1).astype(np.uint8)
Image.fromarray(res, "RGBA").save(out)
print("[tree_atlas] wrote " + out)
