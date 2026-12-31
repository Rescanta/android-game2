"""Unreal Editor Python (headless, tools/build-dead-trees.sh): the fog's bare, dead trees (dead_trees.py) into /Game/DeadTree (loaded by
name, so it is in DirectoriesToAlwaysCook)."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc
import dead_trees

SRC = os.path.join(bc.GEN, "DeadTree")
DEST = "/Game/DeadTree"
eal, mel = bc.eal, bc.mel


def meshes_from(name):
	for p in bc.import_files([os.path.join(SRC, name + ".glb")], DEST + "/Import"):
		if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
			return p.split(".")[0]
	raise RuntimeError("not imported: " + name)


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)
	# The living trees' bark, darker.
	bark = bc.asset_tools.create_asset("MI_DeadBark", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
	mel.set_material_instance_parent(bark, eal.load_asset(bc.MAT_DIR + "/MI_QT_Bark"))
	mel.set_material_instance_vector_parameter_value(bark, "Tint", unreal.LinearColor(*dead_trees.TINT, 1.0))
	mel.update_material_instance(bark)
	eal.save_loaded_asset(bark)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	opts = unreal.StaticMeshReductionOptions()
	opts.set_editor_property("auto_compute_lod_screen_size", False)
	opts.set_editor_property("reduction_settings", [unreal.StaticMeshReductionSettings(1.0, 1.0)])
	for n in range(dead_trees.NUM):
		name = "SM_DeadTree_%d" % n
		eal.rename_asset(meshes_from(name), DEST + "/" + name)
		mesh = eal.load_asset(DEST + "/" + name)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		sm_sub.set_lods(mesh, opts)
		for lod in (1, 2):
			if sm_sub.set_lod_from_static_mesh(mesh, lod, eal.load_asset(meshes_from("%s_LOD%d" % (name, lod))), 0, True) < 0:
				raise RuntimeError("no far version of " + name)
			sm_sub.set_lod_material_slot(mesh, 0, lod, 0)
		mesh.set_editor_property("static_materials", list(mesh.get_editor_property("static_materials"))[:1])
		sm_sub.set_lod_screen_sizes(mesh, [1.0, 0.999, 0.4])
		mesh.set_material(0, bark)
		eal.save_loaded_asset(mesh)
		unreal.log("[import_dead_trees] %s: %s triangles" % (name, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]))
	eal.delete_directory(DEST + "/Import")
	unreal.log("[import_dead_trees] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
