"""Unreal Editor Python (headless, tools/build-tree-far.sh, and at the end of import_tree_views.py): the Lake's simple far trees (tree_far.py)."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

eal = unreal.EditorAssetLibrary


def run():
	names = [t for _, t, _ in bc.FAR_LEAVES]
	bc.import_files([os.path.join(bc.GEN, "Textures", t + ".png") for t in names], bc.TEX_DIR)
	bc.MPC = eal.load_asset(bc.MAT_DIR + "/MPC_Lake")
	tx = {t: eal.load_asset(bc.TEX_DIR + "/" + t) for t in names + ["T_QT_Leaves"]}
	for t in names:
		bc.texture_settings(t, tx[t])
		eal.save_loaded_asset(tx[t], only_if_is_dirty=False)
	far = bc.material_foliage(tx, "M_FoliageFar", True)
	eal.save_loaded_asset(far, only_if_is_dirty=False)
	for mi, tex, tint in bc.FAR_LEAVES:
		bc.instance(mi, far, {"Tex": tx[tex]}, vectors={"Tint": (*tint, 1)})
		eal.save_asset(bc.MAT_DIR + "/" + mi, only_if_is_dirty=False)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	tmp = "/Game/TreeFarImport"
	for f in sorted(os.listdir(os.path.join(bc.GEN, "Meshes"))):
		name = os.path.splitext(f)[0]
		if not name.startswith("SM_TreeFar_"):
			continue
		if eal.does_asset_exist(bc.MESH_DIR + "/" + name):
			eal.delete_asset(bc.MESH_DIR + "/" + name)
		for p in bc.import_files([os.path.join(bc.GEN, "Meshes", f)], tmp):
			if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
				eal.rename_asset(p.split(".")[0], bc.MESH_DIR + "/" + name)
		mesh = eal.load_asset(bc.MESH_DIR + "/" + name)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		leaves = int(name.split("_")[-1]) // 5
		mesh.set_material(0, eal.load_asset(bc.MAT_DIR + "/MI_QT_Bark"))
		mesh.set_material(1, eal.load_asset(bc.MAT_DIR + "/" + bc.FAR_LEAVES[leaves][0]))
		eal.save_loaded_asset(mesh, only_if_is_dirty=False)
		unreal.log("[import_tree_far] %s: %d triangles" % (name, mesh.get_num_triangles(0)))
	if eal.does_directory_exist(tmp):
		eal.delete_directory(tmp)
	unreal.log("[import_tree_far] DONE")


if __name__ == "__main__":
	try:
		run()
	finally:
		unreal.SystemLibrary.quit_editor()
