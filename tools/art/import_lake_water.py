"""Unreal Editor Python (headless, tools/build-lake-water.sh): import T_WaterPhoto and build M_WaterPhoto."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_WaterPhoto.png")], bc.TEX_DIR)
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in ("T_WaterN", "T_Macro", "T_White", "T_WaterPhoto")}
	bc.texture_settings("T_WaterPhoto", tex["T_WaterPhoto"])
	bc.eal.save_loaded_asset(tex["T_WaterPhoto"])
	bc.MPC = bc.eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	bc.eal.save_loaded_asset(bc.material_water(tex, photo=True))
	unreal.log("[import_lake_water] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
