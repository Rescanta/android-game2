"""Pack the rendered tree pictures (tree_cards.py) into one atlas texture: T_TreeCards (4 x 4 cells, row by row:
5 pines, 5 leafy trees, 5 pink blossom (twisted) trees, the old tree). Transparent pixels get the colour of the nearest tree pixel, so the edges don't turn dark
in the smaller mip levels.
  python3 tree_atlas.py CARD_DIR OUT.png
With --clumps it packs the 8 tree-clump pictures (tree_clumps.py, 2:1) instead: T_TreeClumps, 2 x 4 cells.
  python3 tree_atlas.py --clumps CLUMP_DIR OUT.png
"""
import sys

import numpy as np
from PIL import Image, ImageFilter

clumps = sys.argv[1] == "--clumps"
card_dir, out = sys.argv[1 + clumps], sys.argv[2 + clumps]
if clumps:
	cells = [Image.open("%s/clump_%d.png" % (card_dir, i)).convert("RGBA") for i in range(8)]
	cols = 2
else:
	cells = [Image.open("%s/card_%d.png" % (card_dir, i)).convert("RGBA") for i in range(16)]
	cols = 4
cw, ch = cells[0].width, cells[0].height
atlas = Image.new("RGBA", (cw * cols, ch * ((len(cells) + cols - 1) // cols)), (0, 0, 0, 0))
for i, im in enumerate(cells):
	if i >= 5 and not clumps:  # (the clump renders are brightened in Blender)
		# The leafy and blossom renders come out darker than those trees look in game (dense self-shadowed leaves).
		# Only the leaves (colourful pixels), not the pale bark.
		px = np.asarray(im).astype(np.float32)
		sat = px[..., :3].max(-1) - px[..., :3].min(-1)
		# (The photo bark is brown: leave red > green > blue pixels alone; blossom has blue > green.)
		sat[(px[..., 0] > px[..., 1]) & (px[..., 1] >= px[..., 2])] = 0
		k = 1.0 + (0.8 if 10 <= i < 15 else 0.5) * np.clip((sat - 20.0) / 40.0, 0, 1)
		px[..., :3] = np.clip(px[..., :3] * k[..., None], 0, 255)
		im = Image.fromarray(px.astype(np.uint8), "RGBA")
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
