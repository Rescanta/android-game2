"""Unreal Editor Python (headless, tools/build-grass-card.sh): the flat 2D grass (T_GrassCard's settings, M_GrassFar) without rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in ("T_GrassCard", "T_White")}
	bc.texture_settings("T_GrassCard", tex["T_GrassCard"])
	bc.eal.save_loaded_asset(tex["T_GrassCard"])
	bc.TEXTURES.update(tex)
	bc.MPC = bc.eal.load_asset(bc.MAT_DIR + "/MPC_Lake") # (the light of the sun stages)
	bc.eal.save_loaded_asset(bc.material_grass_far(tex))
	unreal.log("[import_grass_card] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
