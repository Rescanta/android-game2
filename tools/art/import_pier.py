"""Unreal Editor Python (headless, tools/build-pier.sh): import T_PierDeck and build MI_PierDeck without rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_PierDeck.png")], bc.TEX_DIR)
	tex = {"T_PierDeck": bc.eal.load_asset(bc.TEX_DIR + "/T_PierDeck")}
	bc.texture_settings("T_PierDeck", tex["T_PierDeck"])
	bc.eal.save_loaded_asset(tex["T_PierDeck"])
	bc.eal.save_loaded_asset(bc.pier_deck(bc.eal.load_asset(bc.MAT_DIR + "/M_MeshTex"), tex))
	unreal.log("[import_pier] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
