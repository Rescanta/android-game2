"""T_Grass: the ground under the Lake map's grass tufts, from the user's own photo (SourceArt/Reference/lake_grass.jpg), made
seamless both ways (its edges don't quite meet). System Python. Run by gen_art.py and tools/build-lake-photos.sh.
"""
import os

import gen_art


def make_grass():
	os.makedirs(gen_art.TEX, exist_ok=True)
	gen_art._make_seamless_photo(os.path.join(gen_art.ROOT, "SourceArt", "Reference", "lake_grass.jpg"), "T_Grass")


if __name__ == "__main__":
	make_grass()
