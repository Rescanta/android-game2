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


def picture_material(tex):
	"""M_DeadTreeView: the picture of a bare tree, turned to the camera round its foot (like M_TreeView, but one view of each is enough)."""
	m = bc.new_asset("M_DeadTreeView", DEST, unreal.Material, unreal.MaterialFactoryNew())
	for k, v in (("fully_rough", True), ("blend_mode", unreal.BlendMode.BLEND_MASKED), ("used_with_instanced_static_meshes", True), ("two_sided", True),
			("tangent_space_normal", False), ("opacity_mask_clip_value", bc.LEAF_CUT["T_DeadTreeViews"]), ("num_customized_u_vs", 2)):
		m.set_editor_property(k, v)
	F2, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT2, unreal.CustomMaterialOutputType.CMOT_FLOAT3
	wp = bc.expr(m, unreal.MaterialExpressionWorldPosition, -1700, 0)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	cam = bc.expr(m, unreal.MaterialExpressionCameraPositionWS, -1700, 100)
	loc = bc.expr(m, unreal.MaterialExpressionPreSkinnedPosition, -1700, 200)
	axis = bc.instance_axis(m, -1700, 300)
	to_cam = bc.custom(m, "float2 D = C.xy - (P.xy - A.xy * L.x);\nreturn D / max(length(D), 1.0);", ["P", "C", "L", "A"], F2, -1400, 100)
	for e, pin in ((wp, "P"), (cam, "C"), (loc, "L"), (axis, "A")):
		bc.connect(e, "", to_cam, pin)
	move = bc.custom(m, "return float3(float2(D.y, -D.x) * L.x * length(A.xy) - A.xy * L.x, 0);", ["D", "L", "A"], F3, -1000, 500)
	for e, pin in ((to_cam, "D"), (loc, "L"), (axis, "A")):
		bc.connect(e, "", move, pin)
	P = unreal.MaterialProperty
	mel.connect_material_property(move, "", P.MP_WORLD_POSITION_OFFSET)
	mel.connect_material_property(bc.expr(m, unreal.MaterialExpressionTextureCoordinate, -1000, 200), "", P.MP_CUSTOMIZED_U_VS0)
	mel.connect_material_property(to_cam, "", P.MP_CUSTOMIZED_U_VS1)
	pic = bc.tex_param(m, "Tex", tex, -700, -400)
	mel.connect_material_property(pic, "A", P.MP_OPACITY_MASK)
	col = bc.custom(m, "return T * C.rgb;", ["T", "C"], F3, -300, -350)
	bc.connect(pic, "RGB", col, "T")
	bc.connect(bc.vector(m, "Tint", (*dead_trees.TINT, 1), -700, -150), "", col, "C")
	mel.connect_material_property(col, "", P.MP_BASE_COLOR)
	n = bc.custom(m, "return normalize(float3(D, 0.4)) * F;", ["D", "F"], F3, -300, -100)
	bc.connect(bc.expr(m, unreal.MaterialExpressionTextureCoordinate, -700, 0, coordinate_index=1), "", n, "D")
	bc.connect(bc.expr(m, unreal.MaterialExpressionTwoSidedSign, -700, 100), "", n, "F")
	mel.connect_material_property(n, "", P.MP_NORMAL)
	mel.connect_material_property(bc.expr(m, unreal.MaterialExpressionConstant, -300, 100, r=0.8), "", P.MP_ROUGHNESS)
	mel.connect_material_property(bc.expr(m, unreal.MaterialExpressionConstant, -300, 150, r=0.0), "", P.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def pictures(sm_sub):
	"""The second row: SM_DeadTreeCard_<n> + T_DeadTreeViews (dead_tree_pictures.py)."""
	bc.import_files([os.path.join(bc.GEN, "Textures", "T_DeadTreeViews.png")], DEST)
	tex = eal.load_asset(DEST + "/T_DeadTreeViews")
	bc.texture_settings("T_DeadTreeViews", tex)
	eal.save_loaded_asset(tex, only_if_is_dirty=False)
	mat = picture_material(tex)
	eal.save_loaded_asset(mat, only_if_is_dirty=False)
	for n in range(dead_trees.NUM):
		name = "SM_DeadTreeCard_%d" % n
		for p in bc.import_files([os.path.join(bc.GEN, "Meshes", name + ".gltf")], DEST + "/Import"):
			if isinstance(eal.load_asset(p.split(".")[0]), unreal.StaticMesh):
				eal.rename_asset(p.split(".")[0], DEST + "/" + name)
		mesh = eal.load_asset(DEST + "/" + name)
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		bc.tree_card_bounds(mesh)
		mesh.set_material(0, mat)
		eal.save_loaded_asset(mesh, only_if_is_dirty=False)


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
		if sm_sub.set_lod_from_static_mesh(mesh, 1, eal.load_asset(meshes_from(name + "_LOD1")), 0, True) < 0:
			raise RuntimeError("no far version of " + name)
		sm_sub.set_lod_material_slot(mesh, 0, 1, 0)
		mesh.set_editor_property("static_materials", list(mesh.get_editor_property("static_materials"))[:1])
		sm_sub.set_lod_screen_sizes(mesh, [1.0, 0.4])
		mesh.set_material(0, bark)
		eal.save_loaded_asset(mesh)
		unreal.log("[import_dead_trees] %s: %s triangles" % (name, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]))
	pictures(sm_sub)
	eal.delete_directory(DEST + "/Import")
	unreal.log("[import_dead_trees] DONE")


try:
	main()
finally:
	unreal.SystemLibrary.quit_editor()
