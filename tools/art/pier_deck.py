"""T_PierDeck: the Lake pier's deck, 8 boards with dark gaps between them, drawn as ONE picture (its smaller versions blur the gaps
into the wood far away; real gaps between boards thinner than a pixel made a moire of bent dashes on the phone, which has no
anti-aliasing). U = across the pier (along the boards), V = along it. Seamless in V. System Python; run by gen_art.py and tools/build-pier.sh.
"""
import numpy as np

import gen_art
from gen_art import N, fnoise, mix, save_rgb

BOARDS = 8  # FLakeTerrain::PierBoardsPerPicture
GAP = 1.0 / 6.0  # of a board's pitch: 4 of 24 cm


def make_pier_deck():
	rng = np.random.default_rng(1812)
	yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
	pitch = N / BOARDS
	board = (yy // pitch).astype(int) % BOARDS
	ly = (yy % pitch) / pitch  # 0..1 over one board and its gap (half a gap at each end)
	tone = rng.random(BOARDS)[board]
	# Every board gets its own piece of grain, running along it.
	stretch = np.roll(fnoise(rng, beta=2.0), 37, axis=1)
	shift = rng.random(BOARDS)[board] * 40.0
	grain = 0.5 + 0.5 * np.sin(ly * 26.0 + stretch * 22.0 + shift)
	col = mix([0.30, 0.22, 0.14], [0.48, 0.37, 0.25], 0.5 * tone[..., None] + 0.3 * grain[..., None])
	col *= (0.85 + 0.3 * fnoise(rng, beta=0.6))[..., None]
	edge = np.minimum(ly, 1.0 - ly) - GAP * 0.5  # > 0 on the wood
	wood = np.clip(edge / 0.02, 0.0, 1.0)
	worn = 0.75 + 0.25 * np.clip(edge / 0.08, 0.0, 1.0)  # rounded, darker edges
	col = col * (worn * wood)[..., None] + np.array([0.055, 0.042, 0.032]) * (1.0 - wood)[..., None]
	save_rgb("T_PierDeck", col)


if __name__ == "__main__":
	import os
	os.makedirs(gen_art.TEX, exist_ok=True)
	make_pier_deck()
