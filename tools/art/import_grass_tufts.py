"""Unreal Editor Python (headless, tools/build-grass-tufts.sh): the simple far tufts (SM_GrassTuftFar_<n>) without rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc


def main():
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	for i in range(3):
		name = "SM_GrassTuftFar_%d" % i
		dest = bc.MESH_DIR + "/" + name
		if bc.eal.does_asset_exist(dest):
			bc.eal.delete_asset(dest)
		tmp = "/Game/GrassTuftTmp"
		for p in bc.import_files([os.path.join(bc.GEN, "Meshes", name + ".gltf")], tmp):
			package = p.split(".")[0]
			if isinstance(bc.eal.load_asset(package), unreal.StaticMesh):
				bc.eal.rename_asset(package, dest)
		bc.eal.delete_directory(tmp)
		mesh = bc.eal.load_asset(dest)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		mesh.set_material(0, bc.eal.load_asset(bc.MAT_DIR + "/M_Grass"))
		bc.eal.save_loaded_asset(mesh)
		unreal.log("[import_grass_tufts] %s: %d triangles, bounds %s" % (name, mesh.get_num_triangles(0), mesh.get_bounding_box()))
	unreal.log("[import_grass_tufts] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
