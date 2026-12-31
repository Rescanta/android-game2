"""Unreal Editor Python (headless, tools/build-tree-colours.sh): the materials that give each tree its own leaf colour + the pictures deep in the fog."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

eal = unreal.EditorAssetLibrary


def main():
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_TreeClumps.png")], bc.TEX_DIR)
	bc.MPC = eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	tx = {t: eal.load_asset(bc.TEX_DIR + "/" + t) for t in ("T_TreeViews", "T_TreeViewsN", "T_TreeClumps", "T_QT_Leaves", "T_QT_Pine", "T_QT_LeavesTwisted")}
	bc.texture_settings("T_TreeClumps", tx["T_TreeClumps"])
	eal.save_loaded_asset(tx["T_TreeClumps"], only_if_is_dirty=False)
	foliage = bc.tree_materials(tx)
	old_leaves = eal.load_asset("/Game/OldTree/MI_OldLeaves")
	bc.mel.set_material_instance_parent(old_leaves, foliage)
	bc.mel.update_material_instance(old_leaves)
	eal.save_loaded_asset(old_leaves, only_if_is_dirty=False)
	for name in ("M_TreeCard", "M_TreeView", "M_Foliage", "MI_TreeClumps", "MI_QT_Leaves", "MI_QT_Pine", "MI_QT_Blossom"):
		eal.save_asset(bc.MAT_DIR + "/" + name, only_if_is_dirty=False)
	view = eal.load_asset(bc.MAT_DIR + "/M_TreeView")
	for i in range(16):
		mesh = eal.load_asset(bc.MESH_DIR + "/SM_TreeCard_%d" % i)
		if mesh.get_material(0) != view:
			mesh.set_material(0, view)
			eal.save_loaded_asset(mesh, only_if_is_dirty=False)
	unreal.log("[import_tree_colours] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
