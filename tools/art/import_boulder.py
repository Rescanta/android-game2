"""Unreal Editor Python (headless, tools/build-boulder.sh): import the mossy boulders made by tools/art/boulder.py
(SourceArt/Generated/Boulder) into /Game/Boulder: colour + normal pictures, M_Boulder, an instance and a mesh for each (no collision
of their own: ALakeWorld gives every stone an invisible box). Loaded by name, so /Game/Boulder is in DirectoriesToAlwaysCook.
"""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

SRC = os.path.join(bc.GEN, "Boulder")
DEST = "/Game/Boulder"
eal, mel = bc.eal, bc.mel


def material(colour, normal):
	m = bc.new_asset("M_Boulder", DEST, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tex = bc.tex_param(m, "Tex", colour, -700, 0)
	tint = bc.vector(m, "Tint", (1.0, 1.0, 1.0, 1.0), -700, 260)
	col = bc.expr(m, unreal.MaterialExpressionMultiply, -350, 60)
	bc.connect(tex, "RGB", col, "A")
	bc.connect(tint, "", col, "B")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	nrm = bc.tex_param(m, "Normal", normal, -700, 480, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
	mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
	mel.connect_material_property(bc.scalar(m, "Roughness", 0.92, -350, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.connect_material_property(bc.scalar(m, "Specular", 0.2, -350, 400), "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)
	names = ["T_Boulder_%d%s" % (i, s) for i in range(2) for s in ("", "_N")]
	bc.import_files([os.path.join(SRC, "Textures", n + ".png") for n in names], DEST)
	tex = {n: eal.load_asset(DEST + "/" + n) for n in names}
	for n, t in tex.items():
		if n.endswith("_N"):
			t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
			t.set_editor_property("srgb", False)
			t.set_editor_property("flip_green_channel", False)
		t.set_editor_property("never_stream", True)  # else the phone shows a blurred small version
		eal.save_loaded_asset(t)
	parent = material(tex["T_Boulder_0"], tex["T_Boulder_0_N"])
	eal.save_loaded_asset(parent)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	for i in range(2):
		mi = bc.asset_tools.create_asset("MI_Boulder_%d" % i, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
		mi.set_editor_property("parent", parent)
		mel.set_material_instance_texture_parameter_value(mi, "Tex", tex["T_Boulder_%d" % i])
		mel.set_material_instance_texture_parameter_value(mi, "Normal", tex["T_Boulder_%d_N" % i])
		mel.update_material_instance(mi)
		eal.save_loaded_asset(mi)
		name = DEST + "/SM_Boulder_%d" % i
		for p in bc.import_files([os.path.join(SRC, "Meshes", "SM_Boulder_%d.glb" % i)], DEST + "/Import"):
			if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
				eal.rename_asset(p.split(".")[0], name)
		mesh = eal.load_asset(name)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		old = mesh.get_material(0)
		mesh.set_material(0, mi)
		if old and "/Import/" in old.get_path_name():
			eal.consolidate_assets(mi, [old])  # Interchange's placeholder
		eal.save_loaded_asset(mesh)
		unreal.log("[import_boulder] %s: %s" % (name, mesh.get_bounding_box()))
	if eal.does_directory_exist(DEST + "/Import"):
		eal.delete_directory(DEST + "/Import")
	unreal.log("[import_boulder] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
