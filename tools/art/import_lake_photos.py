"""Unreal Editor Python (headless, tools/build-lake-photos.sh): import T_Grass, T_Path, T_LakeSky and T_Brick (the user's photos) and rebuild
the materials that show them (M_Terrain, M_LakeSky, MI_Brick)."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	photos = ("T_Grass", "T_Path", "T_LakeSky", "T_Brick")
	bc.import_files([os.path.join(bc.GEN, "Textures", n + ".png") for n in photos], bc.TEX_DIR)
	tex = {n: bc.eal.load_asset(bc.TEX_DIR + "/" + n) for n in ("T_Gravel", "T_Dirt", "T_Macro", "T_White") + photos}
	for n in photos:
		bc.texture_settings(n, tex[n])
		bc.eal.save_loaded_asset(tex[n])
	bc.MPC = bc.eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	bc.eal.save_loaded_asset(bc.material_terrain(tex))
	bc.eal.save_loaded_asset(bc.material_lake_sky(tex))
	bc.instance("MI_Brick", bc.eal.load_asset(bc.MAT_DIR + "/M_WorldTex"), {"Tex": tex["T_Brick"]},
		{"TileSize": bc.HOUSE_STONE_TILE, "Roughness": 0.9}, {"TintA": (1, 1, 1, 1), "TintB": (1, 1, 1, 1)})
	bc.eal.save_asset(bc.MAT_DIR + "/MI_Brick", False)
	unreal.log("[import_lake_photos] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
