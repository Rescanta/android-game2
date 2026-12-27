"""Unreal Editor Python (headless, tools/build-lake-castle.sh): import T_LakeCastleStone (the user's mossy
stone wall photo) and build M_LakeCastleStone without rebuilding all the other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_LakeCastleStone.png")], bc.TEX_DIR)
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in ("T_LakeCastleStone", "T_Macro")}
	bc.texture_settings("T_LakeCastleStone", tex["T_LakeCastleStone"])
	bc.eal.save_loaded_asset(tex["T_LakeCastleStone"])
	bc.eal.save_loaded_asset(bc.material_lake_castle_stone(tex))
	bc.baked_materials()  # (their torch-lit versions are children of what was just made anew)
	unreal.log("[import_lake_castle] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
