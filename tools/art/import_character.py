"""Unreal Editor Python (headless, tools/build-character.sh): import the modular multiplayer character
made by tools/art/character.py (SourceArt/Generated/Character) into /Game/Character:
  /Game/Character/Textures/T_Char*
  /Game/Character/Materials/M_CharPart, M_CharFace
  /Game/Character/Meshes/SM_Char_*
Loaded by name in Player/CharacterFigure.cpp, so /Game/Character is in DirectoriesToAlwaysCook (DefaultGame.ini).
"""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

SRC = os.path.join(bc.GEN, "Character")
DEST = "/Game/Character"
TEX_DIR = DEST + "/Textures"
MAT_DIR = DEST + "/Materials"
MESH_DIR = DEST + "/Meshes"
eal, mel = bc.eal, bc.mel


def log(msg):
	unreal.log("[import_character] " + msg)


def make_char_part_material(default_base, default_zone):
	m = bc.new_asset("M_CharPart", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	base = bc.tex_param(m, "BaseTex", default_base, -900, 0)
	zone = bc.tex_param(m, "ZoneTex", default_zone, -900, 260, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	ca = bc.vector(m, "ColorA", (0.25, 0.45, 0.75, 1.0), -900, 520)
	cb = bc.vector(m, "ColorB", (0.85, 0.65, 0.52, 1.0), -900, 720)
	cc = bc.vector(m, "AccentColor", (1.0, 1.0, 1.0, 1.0), -900, 920)

	# Standard mobile-safe UE graph: BaseTex.RGB * (ColorA*Zone.R + ColorB*Zone.G + AccentColor*Zone.B)
	mul_a = bc.expr(m, unreal.MaterialExpressionMultiply, -600, 320)
	bc.connect(ca, "", mul_a, "A")
	bc.connect(zone, "R", mul_a, "B")

	mul_b = bc.expr(m, unreal.MaterialExpressionMultiply, -600, 520)
	bc.connect(cb, "", mul_b, "A")
	bc.connect(zone, "G", mul_b, "B")

	mul_c = bc.expr(m, unreal.MaterialExpressionMultiply, -600, 720)
	bc.connect(cc, "", mul_c, "A")
	bc.connect(zone, "B", mul_c, "B")

	add_ab = bc.expr(m, unreal.MaterialExpressionAdd, -420, 400)
	bc.connect(mul_a, "", add_ab, "A")
	bc.connect(mul_b, "", add_ab, "B")

	tint = bc.expr(m, unreal.MaterialExpressionAdd, -280, 480)
	bc.connect(add_ab, "", tint, "A")
	bc.connect(mul_c, "", tint, "B")

	col = bc.expr(m, unreal.MaterialExpressionMultiply, -140, 180)
	bc.connect(base, "RGB", col, "A")
	bc.connect(tint, "", col, "B")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)

	glow = bc.scalar(m, "Glow", 0.18, -280, 680)
	gmul = bc.expr(m, unreal.MaterialExpressionMultiply, -40, 360)
	bc.connect(col, "", gmul, "A")
	bc.connect(glow, "", gmul, "B")
	mel.connect_material_property(gmul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

	mel.connect_material_property(bc.scalar(m, "Roughness", 0.78, -280, 780), "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.connect_material_property(bc.scalar(m, "Metallic", 0.0, -280, 880), "", unreal.MaterialProperty.MP_METALLIC)
	mel.connect_material_property(bc.scalar(m, "Specular", 0.35, -280, 980), "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def make_char_face_material(default_shade, default_face):
	m = bc.new_asset("M_CharFace", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	shade = bc.tex_param(m, "SkinShadeTex", default_shade, -800, 0)
	face = bc.tex_param(m, "FaceTex", default_face, -800, 280)
	skin = bc.vector(m, "SkinColor", (0.78, 0.52, 0.38, 1.0), -800, 560)

	# Standard mobile-safe UE graph: lerp(SkinColor * SkinShadeTex.RGB, FaceTex.RGB, FaceTex.A)
	base_skin = bc.expr(m, unreal.MaterialExpressionMultiply, -480, 120)
	bc.connect(skin, "", base_skin, "A")
	bc.connect(shade, "RGB", base_skin, "B")

	blend = bc.expr(m, unreal.MaterialExpressionLinearInterpolate, -260, 200)
	bc.connect(base_skin, "", blend, "A")
	bc.connect(face, "RGB", blend, "B")
	bc.connect(face, "A", blend, "Alpha")
	mel.connect_material_property(blend, "", unreal.MaterialProperty.MP_BASE_COLOR)

	glow = bc.scalar(m, "Glow", 0.18, -420, 440)
	gmul = bc.expr(m, unreal.MaterialExpressionMultiply, -80, 340)
	bc.connect(blend, "", gmul, "A")
	bc.connect(glow, "", gmul, "B")
	mel.connect_material_property(gmul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

	mel.connect_material_property(bc.scalar(m, "Roughness", 0.62, -420, 560), "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.connect_material_property(bc.scalar(m, "Specular", 0.35, -420, 660), "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def main():
	if eal.does_directory_exist(DEST):
		eal.delete_directory(DEST)

	# 1. Textures
	tex_src = os.path.join(SRC, "Textures")
	tex_files = sorted(os.path.join(tex_src, f) for f in os.listdir(tex_src) if f.endswith(".png"))
	bc.import_files(tex_files, TEX_DIR)
	tex = {}
	for f in tex_files:
		name = os.path.splitext(os.path.basename(f))[0]
		t = eal.load_asset(TEX_DIR + "/" + name)
		if not t:
			unreal.log_error("[import_character] missing texture: " + name)
			continue
		if name.endswith("_Zone"):
			t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
			t.set_editor_property("srgb", False)
		else:
			t.set_editor_property("srgb", True)
		t.set_editor_property("never_stream", True)
		eal.save_loaded_asset(t)
		tex[name] = t
	log("textures: %d" % len(tex))

	# 2. Master materials
	m_part = make_char_part_material(tex["T_CharOutfit_0_Base"], tex["T_CharOutfit_0_Zone"])
	m_face = make_char_face_material(tex["T_CharSkinShade"], tex["T_CharFace_0"])
	eal.save_loaded_asset(m_part)
	eal.save_loaded_asset(m_face)

	# 3. Static meshes
	mesh_src = os.path.join(SRC, "Meshes")
	glb_files = sorted(os.path.join(mesh_src, f) for f in os.listdir(mesh_src) if f.endswith(".glb"))
	paths = bc.import_files(glb_files, DEST + "/Import")
	for p in paths:
		pkg = p.split(".")[0]
		asset_name = pkg.split("/")[-1]
		if isinstance(eal.load_asset(pkg), unreal.StaticMesh):
			eal.rename_asset(pkg, MESH_DIR + "/" + asset_name)

	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	placeholders = []
	total_meshes = 0
	for f in glb_files:
		name = os.path.splitext(os.path.basename(f))[0]
		mesh = eal.load_asset(MESH_DIR + "/" + name)
		if not isinstance(mesh, unreal.StaticMesh):
			unreal.log_error("[import_character] missing mesh: " + name)
			continue
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		target_mat = m_face if name == "SM_Char_Head" else m_part
		slots = mesh.get_editor_property("static_materials")
		for sm in slots:
			old = sm.get_editor_property("material_interface")
			if old and old != target_mat and "/Import/" in old.get_path_name():
				placeholders.append((target_mat, old))
			sm.set_editor_property("material_interface", target_mat)
		mesh.set_editor_property("static_materials", slots)
		eal.save_loaded_asset(mesh)
		total_meshes += 1
		if name in ("SM_Char_Head", "SM_Char_Torso_0", "SM_Char_Torso_2", "SM_Char_Helmet_0", "SM_Char_Mask_2"):
			log("%s: %d tris, bounds %s" % (name, mesh.get_num_triangles(0), mesh.get_bounding_box()))

	for mat, old in placeholders:
		old_pkg = old.get_path_name().split(".")[0]
		if eal.does_asset_exist(old_pkg):
			eal.consolidate_assets(mat, [old])
	for f in glb_files:
		name = os.path.splitext(os.path.basename(f))[0]
		if mesh := eal.load_asset(MESH_DIR + "/" + name):
			eal.save_loaded_asset(mesh)
	if eal.does_directory_exist(DEST + "/Import"):
		eal.delete_directory(DEST + "/Import")
	log("meshes: %d" % total_meshes)
	log("DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
