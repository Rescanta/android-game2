"""Unreal Editor Python (headless, tools/build-hut.sh): import the hut on chicken legs made by tools/art/chicken_hut.py
(SourceArt/Generated/Hut) into /Game/Hut: textures, one material instance per material slot (M_MeshTex, the mesh-UV
material from build_content.py) and the 5 meshes (no collision of their own: World/ChickenHut.cpp adds boxes).
World/ChickenHut.cpp loads them by name, so /Game/Hut is in DirectoriesToAlwaysCook (DefaultGame.ini).
"""
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "SourceArt", "Generated", "Hut")
DEST = "/Game/Hut"
TEX_DIR = DEST + "/Textures"
MAT_DIR = DEST + "/Materials"
MESH_DIR = DEST + "/Meshes"
PARENT = "/Game/Lake/Materials/M_MeshTex"

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

# Slot -> (texture, roughness, tint, glow). Glow = self-light x colour (windows, lantern, embers).
MATERIALS = {
	"HutLogs": ("T_HutLogs", 0.85, (1.0, 1.0, 1.0, 1), 0.0),
	"HutLogEnd": ("T_HutLogEnd", 0.85, (1.0, 1.0, 1.0, 1), 0.0),
	"HutPlanks": ("T_HutPlanks", 0.85, (1.0, 1.0, 1.0, 1), 0.0),
	"HutShingles": ("T_HutShingles", 0.8, (1.0, 1.0, 1.0, 1), 0.0),
	"HutBrick": ("T_HutBrick", 0.9, (1.0, 1.0, 1.0, 1), 0.0),
	"HutSkin": ("T_HutSkin", 0.55, (1.0, 0.95, 0.85, 1), 0.06),
	"HutFeather": ("T_HutFeather", 0.9, (1.0, 1.0, 1.0, 1), 0.0),
	"HutClaw": ("T_HutClaw", 0.4, (1.0, 1.0, 1.0, 1), 0.0),
	"HutIron": ("T_HutIron", 0.5, (1.0, 1.0, 1.0, 1), 0.0),
	"HutWindow": ("T_HutWindow", 0.3, (1.0, 1.0, 1.0, 1), 1.6),
	"HutGlow": ("T_HutGlow", 0.3, (1.0, 1.0, 1.0, 1), 4.0),
}


def log(msg):
	unreal.log("[import_hut] " + msg)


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


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)
	tex_dir = os.path.join(SRC, "Textures")
	import_files(sorted(os.path.join(tex_dir, f) for f in os.listdir(tex_dir) if f.endswith(".png")), TEX_DIR)
	parent = eal.load_asset(PARENT)
	if not parent:
		unreal.log_error("[import_hut] no " + PARENT + " (run tools/build-content.sh first)")
		return
	mats = {}
	for slot, (tex, rough, tint, glow) in MATERIALS.items():
		texture = eal.load_asset(TEX_DIR + "/" + tex)
		if not texture:
			unreal.log_error("[import_hut] texture missing: " + tex)
			continue
		name = "MI_" + slot
		mi = asset_tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
		mel = unreal.MaterialEditingLibrary
		mi.set_editor_property("parent", parent)
		mel.set_material_instance_texture_parameter_value(mi, "Tex", texture)
		mel.set_material_instance_scalar_parameter_value(mi, "Tiling", 1.0)
		mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
		mel.set_material_instance_scalar_parameter_value(mi, "Glow", glow)
		mel.set_material_instance_scalar_parameter_value(mi, "Specular", 0.3)
		mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint))
		mel.update_material_instance(mi)
		mats[slot] = mi
	log("materials: %d" % len(mats))

	mesh_dir = os.path.join(SRC, "Meshes")
	files = sorted(os.path.join(mesh_dir, f) for f in os.listdir(mesh_dir) if f.endswith(".glb"))
	paths = import_files(files, MESH_DIR)
	# Interchange puts each file in <name>/StaticMeshes/ (+ placeholder materials); move the meshes to MESH_DIR/<name>.
	for p in paths:
		package = p.split(".")[0]
		name = package.split("/")[-1]
		if isinstance(eal.load_asset(package), unreal.StaticMesh) and package != MESH_DIR + "/" + name:
			eal.rename_asset(package, MESH_DIR + "/" + name)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	replaced = []  # (our material instance, the placeholder material Interchange made for that slot)
	for f in files:
		name = os.path.splitext(os.path.basename(f))[0]
		mesh = eal.load_asset(MESH_DIR + "/" + name)
		if not isinstance(mesh, unreal.StaticMesh):
			unreal.log_error("[import_hut] mesh not imported: " + name)
			continue
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		slots = mesh.get_editor_property("static_materials")
		for sm in slots:
			slot_name = str(sm.get_editor_property("material_slot_name"))
			key = next((k for k in sorted(mats, key=len, reverse=True) if k in slot_name), None)
			if not key:
				unreal.log_error("[import_hut] %s: no material for slot %s" % (name, slot_name))
				continue
			old = sm.get_editor_property("material_interface")
			if old and old != mats[key]:
				replaced.append((mats[key], old))
			sm.set_editor_property("material_interface", mats[key])
		mesh.set_editor_property("static_materials", slots)
		# No collision in the meshes: AChickenHut adds simple boxes / capsules (ChickenHutRules::CollisionBoxes).
		sm_sub.remove_collisions(mesh)
		box = mesh.get_bounding_box()
		log("%s: %d slots, bounds min %s max %s" % (name, len(slots), box.min, box.max))
		eal.save_loaded_asset(mesh)
	# Interchange's placeholder materials (<mesh>/Materials/...): point everything that still uses them (the meshes'
	# import data) at our instances, then drop them with their folders.
	for mi, old in replaced:
		if unreal.EditorAssetLibrary.does_asset_exist(old.get_path_name().split(".")[0]):
			eal.consolidate_assets(mi, [old])
	for f in files:
		name = os.path.splitext(os.path.basename(f))[0]
		eal.save_loaded_asset(eal.load_asset(MESH_DIR + "/" + name))
		sub = MESH_DIR + "/" + name
		if eal.does_directory_exist(sub):
			eal.delete_directory(sub)
	for slot, mi in mats.items():
		eal.save_loaded_asset(mi)
	for a in eal.list_assets(TEX_DIR, recursive=False):
		eal.save_asset(a)
	log("DONE")


main()
unreal.SystemLibrary.quit_editor()
