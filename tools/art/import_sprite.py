"""Unreal Editor Python (headless, tools/build-sprite.sh): the far-away spear creature's picture (T_SpearSprite) and its material (M_Sprite) without rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_SpearSprite.png")], bc.TEX_DIR)
	tex = bc.eal.load_asset(bc.TEX_DIR + "/T_SpearSprite")
	bc.texture_settings("T_SpearSprite", tex)
	bc.eal.save_loaded_asset(tex)
	bc.MPC = bc.eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	mat = bc.material_sprite({"T_SpearSprite": tex})
	bc.eal.save_loaded_asset(mat)
	unreal.log("[import_sprite] DONE %dx%d" % (tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
