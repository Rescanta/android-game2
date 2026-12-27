"""Unreal Editor Python (headless, tools/build-labyrinth.sh): import T_LabyrinthWall (the user's natural
fieldstone wall photo) and build MI_LabyrinthWall without rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_LabyrinthWall.png")], bc.TEX_DIR)
	tex = {"T_LabyrinthWall": bc.eal.load_asset(bc.TEX_DIR + "/T_LabyrinthWall")}
	bc.texture_settings("T_LabyrinthWall", tex["T_LabyrinthWall"])
	bc.eal.save_loaded_asset(tex["T_LabyrinthWall"])
	bc.eal.save_loaded_asset(bc.labyrinth_wall_stone(bc.eal.load_asset(bc.MAT_DIR + "/M_WorldTex"), tex))
	bc.baked_materials()  # (their torch-lit versions are children of what was just made anew)
	unreal.log("[import_labyrinth] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
