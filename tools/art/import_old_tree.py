"""Unreal Editor Python (headless, tools/build-old-tree.sh): import the OLD TREE made by tools/art/old_tree.py
(SourceArt/Generated/OldTree) into /Game/OldTree, and put the photo bark on every other tree in /Game/Lake: T_QT_Bark, the far-away pictures
(T_TreeCards, T_TreeClumps) and the old tree's own card (SM_TreeCard_15). build_content.py does the /Game/Lake part too.
"""
import os

import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import photo_bark

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "SourceArt", "Generated", "OldTree")
DEST = "/Game/OldTree"
LAKE = "/Game/Lake/Materials/"
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_files(files, dest):
	tasks = []
	for f in files:
		t = unreal.AssetImportTask()
		t.set_editor_property("filename", f)
		t.set_editor_property("destination_path", dest)
		t.set_editor_property("automated", True)
		t.set_editor_property("replace_existing", True)
		t.set_editor_property("save", False)
		tasks.append(t)
	asset_tools.import_asset_tasks(tasks)
	out = []
	for t in tasks:
		out += list(t.get_editor_property("imported_object_paths") or [])
	return out


def material(name, parent, tex, tint, scalars):
	mi = asset_tools.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
	mi.set_editor_property("parent", eal.load_asset(LAKE + parent))
	mel.set_material_instance_texture_parameter_value(mi, "Tex", eal.load_asset(DEST + "/" + tex))
	mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint))
	for k, v in scalars.items():
		mel.set_material_instance_scalar_parameter_value(mi, k, v)
	mel.update_material_instance(mi)
	eal.save_loaded_asset(mi)


def bark_everywhere():
	gen = os.path.join(ROOT, "SourceArt", "Generated")
	tex = "/Game/Lake/Textures"
	names = ("T_QT_Bark", "T_TreeCards", "T_TreeClumps")
	import_files([os.path.join(gen, "Textures", t + ".png") for t in names], tex)  # over the old ones: settings stay
	for t in names:
		eal.save_asset(tex + "/" + t, only_if_is_dirty=False)
	for name in ("MI_QT_Bark", "MI_QT_BarkTwisted"):
		mi = eal.load_asset(LAKE + name)
		mel.set_material_instance_texture_parameter_value(mi, "Tex", eal.load_asset(tex + "/T_QT_Bark"))
		mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*photo_bark.TINT, 1))
		mel.update_material_instance(mi)
		eal.save_loaded_asset(mi)
	if eal.does_asset_exist(tex + "/T_QT_BarkTwisted"):
		eal.delete_asset(tex + "/T_QT_BarkTwisted")
	name = "/Game/Lake/Meshes/SM_TreeCard_15"
	if eal.does_asset_exist(name):
		eal.delete_asset(name)
	for p in import_files([os.path.join(gen, "Meshes", "SM_TreeCard_15.gltf")], DEST + "/Card"):
		if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
			eal.rename_asset(p.split(".")[0], name)
	card = eal.load_asset(name)
	nanite = card.get_editor_property("nanite_settings")
	nanite.set_editor_property("enabled", False)
	card.set_editor_property("nanite_settings", nanite)
	old, new = card.get_material(0), eal.load_asset(LAKE + "M_TreeCard")
	card.set_material(0, new)
	if old and "/Card/" in old.get_path_name():
		eal.consolidate_assets(new, [old])
	unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(card)
	eal.save_loaded_asset(card)
	if eal.does_directory_exist(DEST + "/Card"):
		eal.delete_directory(DEST + "/Card")


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)
	import_files([os.path.join(SRC, "Textures", t + ".png") for t in ("T_OldBark", "T_OldLeaves")], DEST)
	for t in ("T_OldBark", "T_OldLeaves"):
		eal.save_asset(DEST + "/" + t)
	material("MI_OldBark", "M_MeshTex", "T_OldBark", (*photo_bark.TINT, 1), {"Tiling": 1.0, "Roughness": 0.95, "Specular": 0.1})
	material("MI_OldLeaves", "M_Foliage", "T_OldLeaves", (1.0, 1.0, 1.0, 1), {})
	name = DEST + "/SM_OldTree"
	for p in import_files([os.path.join(SRC, "Meshes", "SM_OldTree.gltf")], DEST + "/Import"):
		package = p.split(".")[0]
		if isinstance(eal.load_asset(package), unreal.StaticMesh):
			eal.rename_asset(package, name)
	mesh = eal.load_asset(name)
	nanite = mesh.get_editor_property("nanite_settings")
	nanite.set_editor_property("enabled", False)
	mesh.set_editor_property("nanite_settings", nanite)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	sm_sub.remove_collisions(mesh)
	slots = mesh.get_editor_property("static_materials")
	for i, mi in enumerate(("MI_OldBark", "MI_OldLeaves")):
		old, new = mesh.get_material(i), eal.load_asset(DEST + "/" + mi)
		mesh.set_material(i, new)
		if old and "/Import/" in old.get_path_name():
			eal.consolidate_assets(new, [old])  # Interchange's placeholder: nothing may keep pointing at it
	opts = unreal.StaticMeshReductionOptions()
	opts.set_editor_property("auto_compute_lod_screen_size", False)
	levels = []
	for pct, screen in ((1.0, 1.0), (0.5, 0.6), (0.25, 0.25)):
		r = unreal.StaticMeshReductionSettings()
		r.set_editor_property("percent_triangles", pct)
		r.set_editor_property("screen_size", screen)
		levels.append(r)
	opts.set_editor_property("reduction_settings", levels)
	sm_sub.set_lods(mesh, opts)
	eal.save_loaded_asset(mesh)
	if eal.does_directory_exist(DEST + "/Import"):
		eal.delete_directory(DEST + "/Import")
	bark_everywhere()
	unreal.log("[import_old_tree] DONE %d slots, bounds %s" % (len(slots), mesh.get_bounding_box()))


main()
unreal.SystemLibrary.quit_editor()
