"""Unreal Editor Python (headless, tools/build-castle-extras.sh): T_CastleStairStone + MI_CastleStairStone (the stairs' far side)
and T_Flame + M_Flame (the fire breathers' fire), without rebuilding all the other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	names = ("T_CastleStairStone", "T_Flame")
	bc.import_files([os.path.join(bc.GEN, "Textures", n + ".png") for n in names], bc.TEX_DIR)
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in names}
	for n in names:
		bc.texture_settings(n, tex[n])
		bc.eal.save_loaded_asset(tex[n])
	bc.eal.save_loaded_asset(bc.castle_stair_stone(bc.eal.load_asset(bc.MAT_DIR + "/M_WorldTex"), tex))
	bc.eal.save_loaded_asset(bc.material_flame(tex))
	unreal.log("[import_castle_extras] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
