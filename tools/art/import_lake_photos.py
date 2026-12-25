"""Unreal Editor Python (headless, tools/build-lake-photos.sh): import T_Path and T_LakeSky (the user's photos) and rebuild
the two materials that show them (M_Terrain, M_LakeSky)."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	photos = ("T_Path", "T_LakeSky")
	bc.import_files([os.path.join(bc.GEN, "Textures", n + ".png") for n in photos], bc.TEX_DIR)
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in ("T_Grass", "T_Gravel", "T_Dirt", "T_Macro", "T_White") + photos}
	for n in photos:
		bc.texture_settings(n, tex[n])
		bc.eal.save_loaded_asset(tex[n])
	bc.MPC = bc.eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	bc.eal.save_loaded_asset(bc.material_terrain(tex))
	bc.eal.save_loaded_asset(bc.material_lake_sky(tex))
	unreal.log("[import_lake_photos] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
