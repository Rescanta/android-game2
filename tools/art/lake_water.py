"""T_WaterPhoto: the Lake's water on missions 8-14, from the user's own photo (SourceArt/Reference/lake_water.jpg), made seamless both ways.
System Python. Run by gen_art.py and tools/build-lake-water.sh.
"""
import os

import gen_art


def make_water():
	os.makedirs(gen_art.TEX, exist_ok=True)
	gen_art._make_seamless_photo(os.path.join(gen_art.ROOT, "SourceArt", "Reference", "lake_water.jpg"), "T_WaterPhoto")


if __name__ == "__main__":
	make_water()
