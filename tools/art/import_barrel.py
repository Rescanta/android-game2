"""Unreal Editor Python (headless, tools/build-barrel.sh): import the explosive red steel drum made by
tools/art/barrel.py (SourceArt/Generated/Barrel) into /Game/Barrel: SM_Barrel, M_Barrel, T_Barrel, T_Barrel_N.
Loaded by name (/Game/Barrel/SM_Barrel.SM_Barrel), so /Game/Barrel is in DirectoriesToAlwaysCook.
"""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

SRC = os.path.join(bc.GEN, "Barrel")
DEST = "/Game/Barrel"
eal, mel = bc.eal, bc.mel


def material(colour, normal):
	m = bc.new_asset("M_Barrel", DEST, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tex = bc.tex_param(m, "Tex", colour, -700, 0)
	tint = bc.vector(m, "Tint", (0.95, 0.62, 0.55, 1.0), -700, 260)
	col = bc.expr(m, unreal.MaterialExpressionMultiply, -350, 60)
	bc.connect(tex, "RGB", col, "A")
	bc.connect(tint, "", col, "B")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	nrm = bc.tex_param(m, "Normal", normal, -700, 480, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
	mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
	mel.connect_material_property(bc.scalar(m, "Roughness", 0.48, -350, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.connect_material_property(bc.scalar(m, "Specular", 0.50, -350, 400), "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)
	names = ("T_Barrel", "T_Barrel_N")
	bc.import_files([os.path.join(SRC, "Textures", n + ".png") for n in names], DEST)
	tex = {n: eal.load_asset(DEST + "/" + n) for n in names}
	for n, t in tex.items():
		if n.endswith("_N"):
			t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
			t.set_editor_property("srgb", False)
			t.set_editor_property("flip_green_channel", False)
		t.set_editor_property("never_stream", True)
		eal.save_loaded_asset(t)
	mat = material(tex["T_Barrel"], tex["T_Barrel_N"])
	eal.save_loaded_asset(mat)

	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	name = DEST + "/SM_Barrel"
	for p in bc.import_files([os.path.join(SRC, "Meshes", "SM_Barrel.glb")], DEST + "/Import"):
		if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
			eal.rename_asset(p.split(".")[0], name)
	mesh = eal.load_asset(name)
	nanite = mesh.get_editor_property("nanite_settings")
	nanite.set_editor_property("enabled", False)
	mesh.set_editor_property("nanite_settings", nanite)
	sm_sub.remove_collisions(mesh)
	old = mesh.get_material(0)
	mesh.set_material(0, mat)
	if old and "/Import/" in old.get_path_name():
		eal.consolidate_assets(mat, [old])  # Interchange's placeholder
	eal.save_loaded_asset(mesh)
	if eal.does_directory_exist(DEST + "/Import"):
		eal.delete_directory(DEST + "/Import")
	unreal.log("[import_barrel] %s: %d tris, bounds %s" % (name, mesh.get_num_triangles(0), mesh.get_bounding_box()))
	unreal.log("[import_barrel] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
