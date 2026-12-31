"""Unreal Editor Python (headless, tools/build-tree-views.sh): the trees' far-away pictures, simpler 3D versions and leaf materials."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc
import import_tree_far

eal = unreal.EditorAssetLibrary
OLD = "/Game/OldTree/"


def main():
	# Pictures.
	tex_dir = os.path.join(bc.GEN, "Textures")
	bc.import_files([os.path.join(tex_dir, t + ".png") for t in ("T_TreeViews", "T_TreeViewsN")], bc.TEX_DIR)
	bc.MPC = eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	tx = {t: eal.load_asset(bc.TEX_DIR + "/" + t) for t in ("T_TreeViews", "T_TreeViewsN", "T_TreeClumps", "T_QT_Leaves", "T_QT_Pine", "T_QT_LeavesTwisted")}
	for name, tex in list(tx.items()) + [("T_OldLeaves", eal.load_asset(OLD + "T_OldLeaves"))]:
		bc.texture_settings(name, tex)
		eal.save_loaded_asset(tex, only_if_is_dirty=False)
	foliage = bc.tree_materials(tx)
	old_leaves = eal.load_asset(OLD + "MI_OldLeaves")
	bc.mel.set_material_instance_parent(old_leaves, foliage)
	bc.mel.update_material_instance(old_leaves)
	eal.save_loaded_asset(old_leaves, only_if_is_dirty=False)
	for name in ("M_TreeCard", "M_TreeView", "M_Foliage", "MI_TreeClumps", "MI_QT_Leaves", "MI_QT_Pine", "MI_QT_Blossom"):
		eal.save_asset(bc.MAT_DIR + "/" + name, only_if_is_dirty=False)
	# Picture meshes, over the old ones.
	view = eal.load_asset(bc.MAT_DIR + "/M_TreeView")
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	tmp = "/Game/TreeCardImport"
	for i in range(16):
		name = "SM_TreeCard_%d" % i
		if eal.does_asset_exist(bc.MESH_DIR + "/" + name):
			eal.delete_asset(bc.MESH_DIR + "/" + name)
		for p in bc.import_files([os.path.join(bc.GEN, "Meshes", name + ".gltf")], tmp):
			if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
				eal.rename_asset(p.split(".")[0], bc.MESH_DIR + "/" + name)
		mesh = eal.load_asset(bc.MESH_DIR + "/" + name)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		mesh.set_material(0, view)
		sm_sub.remove_collisions(mesh)
		bc.tree_card_bounds(mesh)
		eal.save_loaded_asset(mesh, only_if_is_dirty=False)
	if eal.does_directory_exist(tmp):
		eal.delete_directory(tmp)
	# Simpler 3D versions.
	for f in sorted(os.listdir(os.path.join(bc.GEN, "TreeLods"))):
		if f.endswith("_LOD1.glb"):
			name = f[:-9]
			bc.tree_lods(eal.load_asset((OLD if name == "SM_OldTree" else bc.MESH_DIR + "/") + name), name)
	if eal.does_asset_exist(bc.TEX_DIR + "/T_TreeCards"):
		eal.delete_asset(bc.TEX_DIR + "/T_TreeCards")
	import_tree_far.run()
	unreal.log("[import_tree_views] DONE")


try:
	main()
except Exception as exc:  # noqa: BLE001 - report and still quit the headless editor
	unreal.log_error("[import_tree_views] FAILED: %r" % exc)
	raise
finally:
	unreal.SystemLibrary.quit_editor()
