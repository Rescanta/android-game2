"""Unreal Editor Python: import the generated art, build materials, create the Lake map.

Run headless via tools/build-content.sh (never opens a window). Idempotent: re-running replaces assets.
"""
import os

import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import photo_bark

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GEN = os.path.join(ROOT, "SourceArt", "Generated")
TEX_DIR = "/Game/Lake/Textures"
MESH_DIR = "/Game/Lake/Meshes"
MAT_DIR = "/Game/Lake/Materials"
MAP_PATH = "/Game/Maps/Lake"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
	unreal.log("[build_content] " + msg)


# ---------------------------------------------------------------- import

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


# Pictures cut out by their alpha -> the clip value of their material (M_Foliage, M_TreeView).
LEAF_CUT = {"T_QT_Leaves": 0.45, "T_QT_Pine": 0.45, "T_QT_LeavesTwisted": 0.45, "T_OldLeaves": 0.45, "T_TreeViews": 0.4,
	"T_FarPine": 0.45, "T_FarLeaves": 0.45, "T_FarBlossom": 0.45, "T_FarOldLeaves": 0.45}


def texture_settings(name, tex):
	if name == "T_WaterN":
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
		tex.set_editor_property("srgb", False)
	if name in ("T_Macro", "T_White"):
		tex.set_editor_property("srgb", False)
	if name.startswith("T_Face"):
		# Keep the creature's eyes and teeth crisp at a distance (smaller mips are sharpened, not just blurred).
		tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN6)
	if name in ("T_CastleStone", "T_CastleCobble", "T_CastleSteps", "T_CastleGrass", "T_Grass", "T_Path", "T_Brick", "T_LakeCastleStone", "T_CastleRailStone", "T_LabyrinthWall"):
		# Keep the photo textures at full 1024px resolution on mobile (sg.TextureQuality=0 otherwise drops
		# streamed textures by 2.5 mips down to 128-256px) and sharpen mips so stones stay crisp at distance.
		tex.set_editor_property("never_stream", True)
		tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN4)
	if name == "T_WaterPhoto":
		tex.set_editor_property("never_stream", True)
	if name == "T_GrassCard":
		# Not repeated: the dark roots showed as dotted lines along the tops of the pictures.
		tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
	if name in LEAF_CUT:
		# Leaves cut out by alpha: without this the smaller mips lose their thin parts and trees get bare with distance.
		tex.set_editor_property("do_scale_mips_for_alpha_coverage", True)
		tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, LEAF_CUT[name]))
	if name == "T_FarPine":
		tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
	if name == "T_TreeViewsN":
		tex.set_editor_property("srgb", False)
	if name.startswith("T_TreeViews"):
		tex.set_editor_property("never_stream", True)
	if name == "T_Flame":
		tex.set_editor_property("never_stream", True)
	if name == "T_LakeSky":
		# Always seen full size, smooth blue: no smaller versions, no blocky compression.
		tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
		tex.set_editor_property("never_stream", True)
		tex.set_editor_property("compression_quality", unreal.TextureCompressionQuality.TCQ_HIGHEST)


HOUSE_STONE_TILE = 32.0  # cm of wall per picture: the longest stones 6 cm (user's wish)


def import_textures():
	folder = os.path.join(GEN, "Textures")
	files = sorted(os.path.join(folder, f) for f in os.listdir(folder) if f.endswith(".png"))
	import_files(files, TEX_DIR)
	textures = {}
	for f in files:
		name = os.path.splitext(os.path.basename(f))[0]
		tex = eal.load_asset(TEX_DIR + "/" + name)
		if not tex:
			unreal.log_error("texture not imported: " + name)
			continue
		texture_settings(name, tex)
		textures[name] = tex
	log("textures: %d" % len(textures))
	return textures


def tree_lods(mesh, name):
	"""Simpler versions of a tree further away: tools/art/tree_lods.py (every leaf stays, only the bark gets simpler)."""
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	opts = unreal.StaticMeshReductionOptions()
	opts.set_editor_property("auto_compute_lod_screen_size", False)
	opts.set_editor_property("reduction_settings", [unreal.StaticMeshReductionSettings(1.0, 1.0)])
	sm_sub.set_lods(mesh, opts)
	tmp = "/Game/TreeLodImport"
	screens = [1.0]
	mesh.set_editor_property("static_materials", list(mesh.get_editor_property("static_materials"))[:2])  # 0 bark, 1 leaves
	for lod, screen in ((1, 0.45), (2, 0.22)):
		for p in import_files([os.path.join(GEN, "TreeLods", "%s_LOD%d.glb" % (name, lod))], tmp):
			part = eal.load_asset(p.split(".")[0])
			if isinstance(part, unreal.StaticMesh):
				if sm_sub.set_lod_from_static_mesh(mesh, lod, part, 0, True) < 0:
					raise RuntimeError("no LOD %d for %s" % (lod, name))
				screens.append(screen)
				# The import brings slots of its own: back to the tree's two.
				slots = mesh.get_editor_property("static_materials")
				for section in range(sm_sub.get_number_materials(part)):
					slot = slots[sm_sub.get_lod_material_slot(mesh, lod, section)]
					names = [str(slot.get_editor_property(p)) for p in ("material_slot_name", "imported_material_slot_name")]
					sm_sub.set_lod_material_slot(mesh, 1 if any("Lea" in n for n in names) else 0, lod, section)
	if len(screens) != 3:
		raise RuntimeError("tree LODs not imported: " + name)
	mesh.set_editor_property("static_materials", list(mesh.get_editor_property("static_materials"))[:2])
	sm_sub.set_lod_screen_sizes(mesh, screens)
	log("%s: %s triangles" % (name, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]))
	eal.save_loaded_asset(mesh)
	eal.delete_directory(tmp)


def tree_card_bounds(mesh):
	"""M_TreeView turns the flat picture to the camera: its bounds must hold it whichever way it stands."""
	half = mesh.get_bounding_box().max.x
	for side in ("positive_bounds_extension", "negative_bounds_extension"):
		mesh.set_editor_property(side, unreal.Vector(0, half, 0))


def import_meshes():
	folder = os.path.join(GEN, "Meshes")
	files = sorted(os.path.join(folder, f) for f in os.listdir(folder) if f.endswith(".gltf"))
	if eal.does_directory_exist(MESH_DIR):
		eal.delete_directory(MESH_DIR)
	paths = import_files(files, MESH_DIR)
	# Interchange puts each file in <name>/StaticMeshes/; move them to MESH_DIR/<name>.
	for p in paths:
		package = p.split(".")[0]
		name = package.split("/")[-1]
		dest = MESH_DIR + "/" + name
		if package != dest and isinstance(eal.load_asset(package), unreal.StaticMesh):
			eal.rename_asset(package, dest)
	for f in files:
		sub = MESH_DIR + "/" + os.path.splitext(os.path.basename(f))[0]
		if eal.does_directory_exist(sub):
			eal.delete_directory(sub)
	sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
	meshes = {}
	for f in files:
		name = os.path.splitext(os.path.basename(f))[0]
		mesh = eal.load_asset(MESH_DIR + "/" + name)
		if not isinstance(mesh, unreal.StaticMesh):
			unreal.log_error("mesh not imported: " + name)
			continue
		# Mobile: no Nanite. Collision only where gameplay needs it.
		nanite = mesh.get_editor_property("nanite_settings")
		nanite.set_editor_property("enabled", False)
		mesh.set_editor_property("nanite_settings", nanite)
		sm_sub.remove_collisions(mesh)
		if name in ("SM_Trunk", "SM_CastleColumn", "SM_CastleCrenel", "SM_CastleBrazier"):
			sm_sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
		elif name.startswith("SM_Rock"):
			sm_sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP18)
		if name.startswith("SM_QT_"):
			tree_lods(mesh, name)
		if name.startswith("SM_TreeCard_"):
			tree_card_bounds(mesh)
		meshes[name] = mesh
	# Interchange may create placeholder materials for the glTF files; they are unused (components override).
	log("meshes: %d" % len(meshes))
	return meshes


# ---------------------------------------------------------------- materials

# Self-light of the creature's materials (x their colour), see build_materials.
CREATURE_GLOW = 0.2

def new_asset(name, folder, cls, factory):
	path = folder + "/" + name
	if eal.does_asset_exist(path):
		eal.delete_asset(path)
	return asset_tools.create_asset(name, folder, cls, factory)


def expr(mat, cls, x, y, **props):
	e = mel.create_material_expression(mat, cls, x, y)
	for k, v in props.items():
		e.set_editor_property(k, v)
	return e


def scalar(mat, name, value, x, y):
	return expr(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(mat, name, color, x, y):
	return expr(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*color))


def tex_param(mat, name, texture, x, y, sampler=None):
	e = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=texture)
	if sampler is not None:
		e.set_editor_property("sampler_type", sampler)
	return e


def connect(a, a_out, b, b_in):
	mel.connect_material_expressions(a, a_out, b, b_in)


def custom(mat, code, inputs, out_type, x, y):
	e = expr(mat, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out_type)
	ins = []
	for n in inputs:
		ci = unreal.CustomInput()
		ci.set_editor_property("input_name", n)
		ins.append(ci)
	e.set_editor_property("inputs", ins)
	return e


# ---------------------------------------------------------------- shared lake parameters (MPC_Lake)
#
# Set from C++ (ALakeWorld::SetSunStage, AFireplace, AFPSCharacter::UpdateTorch):
#   Unlit       brightness of everything unlit (grass, fog, tree pictures): 1 by day, dark at night
#   Night       0 / 1
#   ShadowRect  drawn-shadow picture placement: (min x, min y, 1 / width, 1 / height) in world cm
#   FireA/B     a night fire: (x, y, z, radius) cm; FireAPower / FireBPower its flickering brightness (0 = out)
#   TorchPos    the player's torch: (x, y, z, range) cm; TorchDir (direction, cos of the cone); TorchPower 0 / 1
MPC = None
MPC_SCALARS = [("Unlit", 1.0), ("Night", 0.0), ("FireAPower", 0.0), ("FireBPower", 0.0), ("TorchPower", 0.0)]
MPC_VECTORS = [("ShadowRect", (0, 0, 0, 0)), ("FireA", (0, 0, -1.0e6, 1)), ("FireB", (0, 0, -1.0e6, 1)),
	("TorchPos", (0, 0, -1.0e6, 1)), ("TorchDir", (0, 0, -1, 1))]


def make_mpc():
	global MPC
	path = MAT_DIR + "/MPC_Lake"
	mpc = eal.load_asset(path) if eal.does_asset_exist(path) else None
	if not mpc:
		mpc = asset_tools.create_asset("MPC_Lake", MAT_DIR, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
	have_s = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("scalar_parameters")}
	have_v = {str(p.get_editor_property("parameter_name")): p for p in mpc.get_editor_property("vector_parameters")}
	scalars = []
	for name, value in MPC_SCALARS:
		p = have_s.get(name) or unreal.CollectionScalarParameter()
		p.set_editor_property("parameter_name", name)
		p.set_editor_property("default_value", value)
		scalars.append(p)
	vectors = []
	for name, value in MPC_VECTORS:
		p = have_v.get(name) or unreal.CollectionVectorParameter()
		p.set_editor_property("parameter_name", name)
		p.set_editor_property("default_value", unreal.LinearColor(*value))
		vectors.append(p)
	mpc.set_editor_property("scalar_parameters", scalars)
	mpc.set_editor_property("vector_parameters", vectors)
	eal.save_loaded_asset(mpc)
	MPC = mpc
	log("MPC_Lake: %d scalars, %d vectors" % (len(scalars), len(vectors)))
	return mpc


def mpc_param(mat, name, x, y):
	return expr(mat, unreal.MaterialExpressionCollectionParameter, x, y, collection=MPC, parameter_name=name)


def drawn_shadow(mat, textures, x, y, exclude_wpo=False):
	"""The drawn shadows (C++ paints them per sun stage into ShadowTex): 1 = lit .. darker = in shadow, at this
	pixel's world position. Returns the texture sample (use output "R")."""
	wp = expr(mat, unreal.MaterialExpressionWorldPosition, x - 400, y)
	if exclude_wpo:
		wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	rect = mpc_param(mat, "ShadowRect", x - 400, y + 120)
	uv = custom(mat, "return (W.xy - R.xy) * R.zw;", ["W", "R"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, x - 200, y)
	connect(wp, "", uv, "W")
	connect(rect, "", uv, "R")
	tex = tex_param(mat, "ShadowTex", textures["T_White"], x, y, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(uv, "", tex, "UVs")
	return tex


LAKE_LIGHT_HLSL = """if (N <= 0.0) { return U * S; }
float da = saturate(1.0 - distance(P, FA.xyz) / max(FA.w, 1.0));
float fa = FAP * da * da * da;
float db = saturate(1.0 - distance(P, FB.xyz) / max(FB.w, 1.0));
float fb = FBP * db * db * db;
float3 v = P - TP.xyz;
float d = max(length(v), 1.0);
float cone = smoothstep(TD.w, lerp(TD.w, 1.0, 0.4), dot(v / d, TD.xyz));
float dt = saturate(1.0 - d / max(TP.w, 1.0));
float torch = TPW * cone * dt * sqrt(dt);
return U * S + (fa + fb) * float3(1.0, 0.5, 0.18) * 1.4 * S + torch * float3(1.0, 0.95, 0.85) * 1.8;"""


def lake_light(mat, color, color_out, shadow, x, y):
	"""Unlit materials: colour x (sun-stage brightness x drawn shadow + at night the fires' and the torch's glow),
	into emissive. shadow = a drawn_shadow() sample, or None (no shadows: tree pictures)."""
	names = ["P", "S", "U", "N", "FA", "FB", "FAP", "FBP", "TP", "TD", "TPW"]
	light = custom(mat, LAKE_LIGHT_HLSL, names, unreal.CustomMaterialOutputType.CMOT_FLOAT3, x, y)
	wp = expr(mat, unreal.MaterialExpressionWorldPosition, x - 300, y - 100)
	connect(wp, "", light, "P")
	if shadow is not None:
		connect(shadow, "R", light, "S")
	else:
		connect(expr(mat, unreal.MaterialExpressionConstant, x - 300, y - 50, r=1.0), "", light, "S")
	for i, (pin, pname) in enumerate([("U", "Unlit"), ("N", "Night"), ("FA", "FireA"), ("FB", "FireB"), ("FAP", "FireAPower"),
			("FBP", "FireBPower"), ("TP", "TorchPos"), ("TD", "TorchDir"), ("TPW", "TorchPower")]):
		connect(mpc_param(mat, pname, x - 300, y + i * 60), "", light, pin)
	out = expr(mat, unreal.MaterialExpressionMultiply, x + 250, y)
	connect(color, color_out, out, "A")
	connect(light, "", out, "B")
	mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	return out


def lake_light_vertex(mat, color, color_out, shadow, x, y):
	"""Same as lake_light(), evaluated per-vertex via VertexInterpolator so grass blades skip
	the ShadowTex fetch and 11-parameter lighting math in the pixel shader."""
	names = ["P", "S", "U", "N", "FA", "FB", "FAP", "FBP", "TP", "TD", "TPW"]
	light = custom(mat, LAKE_LIGHT_HLSL, names, unreal.CustomMaterialOutputType.CMOT_FLOAT3, x, y)
	wp = expr(mat, unreal.MaterialExpressionWorldPosition, x - 300, y - 100)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	connect(wp, "", light, "P")
	if shadow is not None:
		connect(shadow, "R", light, "S")
	else:
		connect(expr(mat, unreal.MaterialExpressionConstant, x - 300, y - 50, r=1.0), "", light, "S")
	for i, (pin, pname) in enumerate([("U", "Unlit"), ("N", "Night"), ("FA", "FireA"), ("FB", "FireB"), ("FAP", "FireAPower"),
			("FBP", "FireBPower"), ("TP", "TorchPos"), ("TD", "TorchDir"), ("TPW", "TorchPower")]):
		connect(mpc_param(mat, pname, x - 300, y + i * 60), "", light, pin)
	vi = expr(mat, unreal.MaterialExpressionVertexInterpolator, x + 220, y)
	connect(light, "", vi, "VS")
	out = expr(mat, unreal.MaterialExpressionMultiply, x + 420, y)
	connect(color, color_out, out, "A")
	connect(vi, "", out, "B")
	mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	return out


def unlit_dim(mat, color, color_out, x, y):
	"""Unlit materials that just go dark at night (fog, far creature pictures): colour x Unlit, into emissive."""
	out = expr(mat, unreal.MaterialExpressionMultiply, x, y)
	connect(color, color_out, out, "A")
	connect(mpc_param(mat, "Unlit", x - 250, y + 80), "", out, "B")
	mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	return out


def material_world_tex(textures):
	"""Opaque lit, texture box-projected in world space (no stretching on scaled boxes / instances).
	Base colour = Tex * lerp(TintA, TintB, PerInstanceRandom)."""
	m = new_asset("M_WorldTex", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_instanced_static_meshes", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1400, 0)
	nrm = expr(m, unreal.MaterialExpressionVertexNormalWS, -1400, 150)
	size = scalar(m, "TileSize", 100.0, -1400, 300)
	uv = custom(m, "float3 n = abs(N);\n"
		"float2 uv = (n.z >= n.x && n.z >= n.y) ? P.xy : ((n.x >= n.y) ? P.yz : P.xz);\n"
		"uv.y = -uv.y;\nreturn uv / S;",
		["P", "N", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1100, 100)
	connect(wp, "", uv, "P")
	connect(nrm, "", uv, "N")
	connect(size, "", uv, "S")
	tex = tex_param(m, "Tex", textures["T_Plaster"], -800, 0)
	connect(uv, "", tex, "UVs")
	ta = vector(m, "TintA", (1, 1, 1, 1), -800, 300)
	tb = vector(m, "TintB", (1, 1, 1, 1), -800, 450)
	rnd = expr(m, unreal.MaterialExpressionPerInstanceRandom, -800, 600)
	lerp = expr(m, unreal.MaterialExpressionLinearInterpolate, -500, 350)
	connect(ta, "", lerp, "A")
	connect(tb, "", lerp, "B")
	connect(rnd, "", lerp, "Alpha")
	mul = expr(m, unreal.MaterialExpressionMultiply, -300, 100)
	connect(tex, "RGB", mul, "A")
	connect(lerp, "", mul, "B")
	mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = scalar(m, "Roughness", 0.85, -300, 400)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	metal = scalar(m, "Metallic", 0.0, -300, 500)
	mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
	mel.recompile_material(m)
	return m


def material_fog_sheet():
	"""Fog round the map: see-through sheets standing one behind the other (C++ BuildForest). UNLIT, one flat
	colour (the hazy sky at the horizon), how much each part hides = vertex colour alpha (fades out at the top).
	The thin first sheets stand inside the walkable area: within a few metres of the camera a sheet fades away, so
	walking through one never shows an edge and looking back at the lake from the boundary isn't hazed."""
	m = new_asset("M_FogSheet", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("two_sided", True)
	color = vector(m, "FogColor", (0.16, 0.18, 0.2, 1), -500, 0)
	unlit_dim(m, color, "", -250, 0)
	vc = expr(m, unreal.MaterialExpressionVertexColor, -500, 200)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -500, 350)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -500, 450)
	near = custom(m, "return A * saturate((distance(W, C) - 100.0) / 300.0);", ["A", "W", "C"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT1, -250, 250)
	connect(vc, "A", near, "A")
	connect(wp, "", near, "W")
	connect(cam, "", near, "C")
	mel.connect_material_property(near, "", unreal.MaterialProperty.MP_OPACITY)
	mel.recompile_material(m)
	return m


def material_tree_card(textures):
	"""Pictures of tree clumps deep in the fog (T_TreeClumps): alpha-masked,
	UNLIT (the picture already has its light), x Bright x vertex colour (per-tree brightness; white on the meshes)."""
	m = new_asset("M_TreeCard", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("opacity_mask_clip_value", 0.4)
	tex = tex_param(m, "Tex", textures["T_TreeClumps"], -900, 0)
	bright = scalar(m, "Bright", 0.25, -900, 250)
	vc = expr(m, unreal.MaterialExpressionVertexColor, -900, 400)
	mul = custom(m, "return T * B * V;", ["T", "B", "V"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 100)
	connect(tex, "RGB", mul, "T")
	connect(bright, "", mul, "B")
	connect(vc, "RGB", mul, "V")
	lake_light(m, mul, "", None, -250, 400)
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	mel.recompile_material(m)
	return m


def leaf_colour(m, x, y):
	"""This tree's own leaf colour (World/TreeColours.h): per-instance custom data, 0 = as the texture is. Read in the vertex shader."""
	data = expr(m, unreal.MaterialExpressionPerInstanceCustomData3Vector, x, y, data_index=0, const_default_value=unreal.LinearColor(0, 0, 0, 0))
	vi = expr(m, unreal.MaterialExpressionVertexInterpolator, x + 200, y)
	connect(data, "", vi, "VS")
	return vi


def material_tree_view(textures):
	"""The far-away picture of a tree (SM_TreeCard_<n>, tools/art/tree_views.py): the vertex shader turns it to the camera and
	takes the one of the 8 views that is seen from there; lit by the sun like the model (T_TreeViewsN = which way each spot
	faces), so nobody sees the switch between the two."""
	m = new_asset("M_TreeView", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("tangent_space_normal", False)
	m.set_editor_property("opacity_mask_clip_value", LEAF_CUT["T_TreeViews"])
	m.set_editor_property("num_customized_u_vs", 2)
	F1, F2, F3 = (getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % i) for i in (1, 2, 3))
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1700, 0)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1700, 100)
	loc = expr(m, unreal.MaterialExpressionPreSkinnedPosition, -1700, 200)
	axis = instance_axis(m, -1700, 300)
	# Unit vector along the ground from the tree's foot to the camera.
	to_cam = custom(m, "float2 D = C.xy - (P.xy - A.xy * L.x);\nreturn D / max(length(D), 1.0);", ["P", "C", "L", "A"], F2, -1400, 100)
	for e, pin in ((wp, "P"), (cam, "C"), (loc, "L"), (axis, "A")):
		connect(e, "", to_cam, pin)
	move = custom(m, "return float3(float2(D.y, -D.x) * L.x * length(A.xy) - A.xy * L.x, 0);", ["D", "L", "A"], F3, -1000, 500)
	for e, pin in ((to_cam, "D"), (loc, "L"), (axis, "A")):
		connect(e, "", move, pin)
	mel.connect_material_property(move, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1400, 300)
	uv = custom(m, "float2 X = normalize(A.xy);\n"
		"float V = fmod(floor(atan2(dot(D, float2(-X.y, X.x)), dot(D, X)) / 6.2831853 * 8.0 + 8.5), 8.0);\n"
		"return UV + float2(fmod(V, 4.0) / 16.0, floor(V / 4.0) / 8.0);", ["D", "A", "UV"], F2, -1000, 200)
	for e, pin in ((to_cam, "D"), (axis, "A"), (tc, "UV")):
		connect(e, "", uv, pin)
	mel.connect_material_property(uv, "", unreal.MaterialProperty.MP_CUSTOMIZED_U_VS0)
	turn = custom(m, "return normalize(A.xy);", ["A"], F2, -1000, 350)
	connect(axis, "", turn, "A")
	mel.connect_material_property(turn, "", unreal.MaterialProperty.MP_CUSTOMIZED_U_VS1)
	# Pixels.
	tc0 = expr(m, unreal.MaterialExpressionTextureCoordinate, -900, -300)
	tc1 = expr(m, unreal.MaterialExpressionTextureCoordinate, -900, -200, coordinate_index=1)
	tex = tex_param(m, "Tex", textures["T_TreeViews"], -700, -400)
	nrm = tex_param(m, "NormalTex", textures["T_TreeViewsN"], -700, -150, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(tc0, "", tex, "UVs")
	connect(tc0, "", nrm, "UVs")
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	# Leaves (green or pink; the bark is neither) take the tree's own colour, like M_Foliage does.
	col = custom(m, "float Leaf = saturate(max(T.g - T.r, T.b - T.g) / max(max(T.r, max(T.g, T.b)), 0.001) * 5.0) * step(0.0001, dot(I, 1));\n"
		"return lerp(T, dot(T, float3(0.3, 0.59, 0.11)) * I, Leaf) * lerp(1.0, " + TREE_SHADE + ", S);", ["T", "S", "X", "I"], F3, -300, -350)
	connect(leaf_colour(m, -700, -600), "", col, "I")
	connect(tex, "RGB", col, "T")
	connect(nrm, "A", col, "S")
	connect(tc1, "", col, "X")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	side = expr(m, unreal.MaterialExpressionTwoSidedSign, -700, 100)
	n = custom(m, "float3 N = T * 2.0 - 1.0;\n"
		"return normalize(float3(X * N.x + float2(-X.y, X.x) * N.y, N.z)) * F;", ["T", "X", "F"], F3, -300, -100)
	connect(nrm, "RGB", n, "T")
	connect(tc1, "", n, "X")
	connect(side, "", n, "F")
	mel.connect_material_property(n, "", unreal.MaterialProperty.MP_NORMAL)
	mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -300, 100, r=0.8), "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -300, 150, r=0.0), "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


# Trees of a kind are a little lighter or darker, by the way each is turned (X): so its model and its picture agree.
TREE_SHADE = "(0.85 + 0.3 * abs(atan2(X.y, X.x)) / 3.14159265)"


def instance_axis(mat, x, y):
	"""The X axis of this instance (or component) in the world, as long as it is scaled. Vertex shader only."""
	one = expr(mat, unreal.MaterialExpressionConstant3Vector, x - 200, y, constant=unreal.LinearColor(1, 0, 0, 0))
	t = expr(mat, unreal.MaterialExpressionTransform, x, y, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
		transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
	connect(one, "", t, "")
	return t


def material_face(textures):
	"""The creature's face: the user's picture on a mask, alpha-tested (cut-out background)."""
	m = new_asset("M_Face", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("opacity_mask_clip_value", 0.5)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -900, 0)
	tex = tex_param(m, "Tex", textures["T_Face"], -700, 0)
	connect(tc, "", tex, "UVs")
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	# Punchier than the picture (more saturation and contrast) so eyes, brows and teeth read from far away.
	sat = scalar(m, "Saturation", 1.1, -700, 250)
	con = scalar(m, "Contrast", 1.25, -700, 350)
	bright = scalar(m, "Brightness", 1.0, -700, 450)
	col = custom(m, "float L = dot(C, float3(0.3, 0.59, 0.11));\n"
		"float3 S = lerp(L.xxx, C, Sat);\n"
		"return saturate((S - 0.45) * Con + 0.45) * Bright;",
		["C", "Sat", "Con", "Bright"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -450, 150)
	connect(tex, "RGB", col, "C")
	connect(sat, "", col, "Sat")
	connect(con, "", col, "Con")
	connect(bright, "", col, "Bright")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	# Strong self-light: the face stays bright and readable whatever the sun does (even facing away from it).
	glow = expr(m, unreal.MaterialExpressionMultiply, -200, 250)
	k = scalar(m, "Glow", 0.25, -450, 350)
	connect(col, "", glow, "A")
	connect(k, "", glow, "B")
	mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -400, 450, r=0.6)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.recompile_material(m)
	return m


def material_grass():
	"""Grass tufts round the player (UGrassRingComponent): UNLIT (no sun/sky lighting: the colour is exactly what is
	set here, and cheaper on the phone), dark at the root -> light tips (height from UV V = -z metres). World position
	offset does two things in the vertex shader (no CPU cost):
	 - wind: blades sway with travelling gusts, more at the tip (height squared), roots stay put,
	 - fade: tufts sink into the ground between FadeStart and FadeEnd from the patch centre (FadeCenter), so the edge
	   of the grass patch melts away instead of popping. C++ sets these to match the patch."""
	m = new_asset("M_Grass", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("two_sided", True)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
	h = custom(m, "return saturate(-UV.y / 0.45);", ["UV"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -900, 0)
	connect(tc, "", h, "UV")
	# Tips match the sunlit meadow ground (T_Grass), so the edge of the patch blends into the terrain.
	root = vector(m, "Root", (0.012, 0.04, 0.005, 1), -900, 200)
	tip = vector(m, "Tip", (0.045, 0.13, 0.018, 1), -900, 350)
	lerp = expr(m, unreal.MaterialExpressionLinearInterpolate, -600, 200)
	connect(root, "", lerp, "A")
	connect(tip, "", lerp, "B")
	connect(h, "", lerp, "Alpha")
	rnd = expr(m, unreal.MaterialExpressionPerInstanceRandom, -900, 550)
	# Per-tuft brightness and a slight yellow/blue-green shift, so the carpet isn't one flat green.
	var = custom(m, "return float3(0.78 + 0.44 * R, 0.8 + 0.4 * R, 0.7 + 0.5 * frac(R * 7.31));", ["R"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 500)
	connect(rnd, "", var, "R")
	mul = expr(m, unreal.MaterialExpressionMultiply, -350, 300)
	connect(lerp, "", mul, "A")
	connect(var, "", mul, "B")
	lake_light_vertex(m, mul, "", drawn_shadow(m, TEXTURES, -400, -500, exclude_wpo=True), -100, -300)
	# The patch centre (camera, or where the sniper scope points), set by UGrassRingComponent.
	cam = vector(m, "FadeCenter", (0, 0, 0, 0), -1100, 900)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 1000)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	t = expr(m, unreal.MaterialExpressionTime, -1100, 1100)
	fs = scalar(m, "FadeStart", 1300.0, -1100, 1200)
	fe = scalar(m, "FadeEnd", 1800.0, -1100, 1300)
	sink = scalar(m, "Sink", 70.0, -1100, 1400)
	wind = scalar(m, "Wind", 14.0, -1100, 1500)
	off = custom(m, """float d = length(Cam.xy - Pos.xy);
float f = saturate((d - FadeStart) / max(FadeEnd - FadeStart, 1.0));
float k = H * H;
float ph = dot(Pos.xy, float2(0.0045, 0.0021));
float gust = 0.55 + 0.45 * sin(T * 0.9 - ph * 0.6);
float sway = (sin(T * 2.3 - ph) * 0.6 + sin(T * 3.7 - ph * 1.7 + 1.3) * 0.25 + 0.45) * gust;
float2 dir = float2(0.8, 0.6);
return float3(dir * sway * Wind * k, -f * Sink - k * Wind * 0.25 * sway * gust);""",
		["Cam", "Pos", "T", "H", "FadeStart", "FadeEnd", "Sink", "Wind"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 1000)
	connect(cam, "", off, "Cam")
	connect(wp, "", off, "Pos")
	connect(t, "", off, "T")
	connect(h, "", off, "H")
	connect(fs, "", off, "FadeStart")
	connect(fe, "", off, "FadeEnd")
	connect(sink, "", off, "Sink")
	connect(wind, "", off, "Wind")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def material_grass_far(textures):
	"""Flat 2D grass in the wide ring past the dense tufts (SM_GrassCard, UGrassRingComponent in Far mode):
	alpha-masked blade picture, UNLIT, coloured like M_Grass (dark root -> light tip by UV V, per-clump
	variation), gentle wind. World position offset sinks the cards into the ground near the camera (where the dense
	3D grass is: InStart..InEnd fades them in) and at the outer edge (FadeStart..FadeEnd), so neither edge pops."""
	m = new_asset("M_GrassFar", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	m.set_editor_property("opacity_mask_clip_value", 0.4)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
	tex = tex_param(m, "Tex", textures["T_GrassCard"], -900, -200)
	connect(tc, "", tex, "UVs")
	root = vector(m, "Root", (0.012, 0.04, 0.005, 1), -900, 100)
	tip = vector(m, "Tip", (0.045, 0.13, 0.018, 1), -900, 250)
	rnd = expr(m, unreal.MaterialExpressionPerInstanceRandom, -900, 400)
	col = custom(m, """float h = saturate(1.0 - UV.y);
float3 c = lerp(Root.rgb, Tip.rgb, h) * (0.55 + 0.6 * T.r);
return c * float3(0.8 + 0.4 * R, 0.82 + 0.36 * R, 0.72 + 0.5 * frac(R * 7.31));""",
		["UV", "Root", "Tip", "T", "R"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -550, 100)
	connect(tc, "", col, "UV")
	connect(root, "", col, "Root")
	connect(tip, "", col, "Tip")
	connect(tex, "RGB", col, "T")
	connect(rnd, "", col, "R")
	lake_light_vertex(m, col, "", drawn_shadow(m, textures, -500, -600, exclude_wpo=True), -200, -400)
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	cam = vector(m, "FadeCenter", (0, 0, 0, 0), -1200, 700)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1200, 800)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	t = expr(m, unreal.MaterialExpressionTime, -1200, 900)
	ins = scalar(m, "InStart", 1300.0, -1200, 1000)
	ine = scalar(m, "InEnd", 1750.0, -1200, 1100)
	fs = scalar(m, "FadeStart", 3900.0, -1200, 1200)
	fe = scalar(m, "FadeEnd", 4450.0, -1200, 1300)
	off = custom(m, """float d = length(Cam.xy - Pos.xy);
float fin = 1.0 - saturate((d - InStart) / max(InEnd - InStart, 1.0));
float fout = saturate((d - FadeStart) / max(FadeEnd - FadeStart, 1.0));
float h = saturate(1.0 - UV.y);
float ph = dot(Pos.xy, float2(0.0045, 0.0021));
float sway = (sin(T * 2.3 - ph) * 0.6 + sin(T * 3.7 - ph * 1.7 + 1.3) * 0.25) * h * h * 8.0;
return float3(sway * 0.8, sway * 0.6, -max(fin, fout) * 115.0);""",
		["Cam", "Pos", "T", "UV", "InStart", "InEnd", "FadeStart", "FadeEnd"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -800, 900)
	connect(cam, "", off, "Cam")
	connect(wp, "", off, "Pos")
	connect(t, "", off, "T")
	connect(tc, "", off, "UV")
	connect(ins, "", off, "InStart")
	connect(ine, "", off, "InEnd")
	connect(fs, "", off, "FadeStart")
	connect(fe, "", off, "FadeEnd")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def material_foliage(textures, name="M_Foliage", one_light=False):
	"""Leaves of the downloaded trees: alpha-masked leaf cards, two-sided, Tex x Tint, with a gentle flutter in the
	wind (vertex shader, travelling phase so neighbouring leaves don't move in step)."""
	m = new_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	m.set_editor_property("opacity_mask_clip_value", 0.45)
	tex = tex_param(m, "Tex", textures["T_QT_Leaves"], -900, 0)
	tint = vector(m, "Tint", (1, 1, 1, 1), -900, 250)
	shade = custom(m, "float2 X = normalize(A.xy);\nreturn float2(" + TREE_SHADE + ", 0);", ["A"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1100, 400)
	connect(instance_axis(m, -1300, 400), "", shade, "A")
	m.set_editor_property("num_customized_u_vs", 2)
	mel.connect_material_property(expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 300), "", unreal.MaterialProperty.MP_CUSTOMIZED_U_VS0)
	mel.connect_material_property(shade, "", unreal.MaterialProperty.MP_CUSTOMIZED_U_VS1)
	var = custom(m, "return T.rgb * R.x;", ["T", "R"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 300)
	connect(tint, "", var, "T")
	connect(expr(m, unreal.MaterialExpressionTextureCoordinate, -900, 400, coordinate_index=1), "", var, "R")
	# The tree's own leaf colour: from its instance, or as a parameter (a falling tree is no instance).
	mul = custom(m, "float3 C = T * V; float3 K = I + P.rgb;\nreturn dot(K, 1) > 0.0001 ? dot(C, float3(0.3, 0.59, 0.11)) * K : C;",
		["T", "V", "I", "P"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 100)
	connect(tex, "RGB", mul, "T")
	connect(var, "", mul, "V")
	connect(leaf_colour(m, -900, 500), "", mul, "I")
	connect(vector(m, "Recolour", (0, 0, 0, 0), -600, 500), "", mul, "P")
	mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	rough = expr(m, unreal.MaterialExpressionConstant, -350, 300, r=0.8)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	if one_light:
		# The simple far trees' bunches: the same light on both sides of a card (the engine turns the normal round on the back; this
		# turns it round once more), or half of the crossed cards were dark.
		up = custom(m, "return float3(0, 0, S);", ["S"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 700)
		connect(expr(m, unreal.MaterialExpressionTwoSidedSign, -600, 800), "", up, "S")
		mel.connect_material_property(up, "", unreal.MaterialProperty.MP_NORMAL)
	# No specular: leaf cards seen edge-on picked up a white sky sheen.
	spec = expr(m, unreal.MaterialExpressionConstant, -350, 400, r=0.0)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -900, 600)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	t = expr(m, unreal.MaterialExpressionTime, -900, 700)
	off = custom(m, """float ph = dot(P.xyz, float3(0.011, 0.007, 0.013));
float s = sin(T * 2.1 + ph) * 0.6 + sin(T * 3.3 + ph * 1.7) * 0.4;
return float3(s * 4.0, s * 3.0, s * 1.5);""", ["P", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 650)
	connect(wp, "", off, "P")
	connect(t, "", off, "T")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def material_mesh_tex(textures):
	"""Opaque lit using the mesh UVs (for moving things: creature, gun, spears; also instanced castle spires/finials)."""
	m = new_asset("M_MeshTex", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tiling = scalar(m, "Tiling", 1.0, -1100, 100)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
	uvmul = expr(m, unreal.MaterialExpressionMultiply, -900, 50)
	connect(tc, "", uvmul, "A")
	connect(tiling, "", uvmul, "B")
	tex = tex_param(m, "Tex", textures["T_Plaster"], -700, 0)
	connect(uvmul, "", tex, "UVs")
	tint = vector(m, "Tint", (1, 1, 1, 1), -700, 300)
	mul = expr(m, unreal.MaterialExpressionMultiply, -400, 100)
	connect(tex, "RGB", mul, "A")
	connect(tint, "", mul, "B")
	mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
	# Self-light (0 = none): the creature uses it to stay bright and readable whatever the sun does.
	glow = scalar(m, "Glow", 0.0, -400, 220)
	gmul = expr(m, unreal.MaterialExpressionMultiply, -200, 180)
	connect(mul, "", gmul, "A")
	connect(glow, "", gmul, "B")
	mel.connect_material_property(gmul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	rough = scalar(m, "Roughness", 0.7, -400, 350)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	metal = scalar(m, "Metallic", 0.0, -400, 450)
	mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
	spec = scalar(m, "Specular", 0.5, -400, 550)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_terrain(textures):
	"""Vertex colour blend: R = gravel/sand, B = dirt, G = the Lake's footpaths (T_Path, the user's photo; read only where
	there is a path, so the rest of the ground costs no more); grass elsewhere. Macro variation breaks up tiling."""
	m = new_asset("M_Terrain", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1600, 0)
	xy = expr(m, unreal.MaterialExpressionComponentMask, -1400, 0, r=True, g=True, b=False, a=False)
	connect(wp, "", xy, "")
	def uv_div(cm, y):
		d = expr(m, unreal.MaterialExpressionDivide, -1200, y)
		c = expr(m, unreal.MaterialExpressionConstant, -1400, y + 80, r=cm)
		connect(xy, "", d, "A")
		connect(c, "", d, "B")
		return d
	uv_dirt = uv_div(250.0, 0)
	uv_fine = uv_div(140.0, 250)
	uv_macro = uv_div(4000.0, 500)
	grass = tex_param(m, "Grass", textures["T_Grass"], -900, -200)
	gravel = tex_param(m, "Gravel", textures["T_Gravel"], -900, 100)
	dirt = tex_param(m, "Dirt", textures["T_Dirt"], -900, 400)
	macro = tex_param(m, "Macro", textures["T_Macro"], -900, 700, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	# cm of ground per grass picture; Castle Defence (its own grass photo) sets its own.
	uv_grass = expr(m, unreal.MaterialExpressionDivide, -1200, -200)
	connect(xy, "", uv_grass, "A")
	connect(scalar(m, "GrassTile", 170.0, -1400, -200), "", uv_grass, "B")
	connect(uv_grass, "", grass, "UVs")
	connect(uv_fine, "", gravel, "UVs")
	connect(uv_dirt, "", dirt, "UVs")
	connect(uv_macro, "", macro, "UVs")
	raw = expr(m, unreal.MaterialExpressionVertexColor, -900, 1000)
	# On the Lake (FLakeTerrain::GrassMaxGravel / GrassMaxDirt, set by ALakeWorld) nothing but the grass photo shows up to these
	# weights: that is where the grass tufts grow. Per pixel: the ground's ~1 m grid can't follow the footpaths' edges. 0 = plain blend.
	vc = custom(m, """float r = saturate((W.r - MaxR) / (1.0 - MaxR));
float b = saturate((W.b - MaxB) / (1.0 - MaxB));
float g = W.g;
if (MaxB > 0.0)
{
	// Metres inside the bare strip of the nearest footpath, as FLakeTerrain::PathEdgeMetres; its edge is 0.3 m wide.
	float e = Half - abs((A - 0.5) * Metres);
	float2 d = XY * 0.01 - L0.xy;
	float y = dot(d, L0.zw);
	e = max(e, min(min(S0.x - abs(d.x * L0.w - d.y * L0.z), y - S0.y), S0.z - y));
	d = XY * 0.01 - L1.xy;
	y = dot(d, L1.zw);
	e = max(e, min(min(S1.x - abs(d.x * L1.w - d.y * L1.z), y - S1.y), S1.z - y));
	g = saturate(0.5 + e * 3.3);
}
return float3(r, g, b);""", ["W", "MaxR", "MaxB", "A", "Metres", "Half", "XY", "L0", "S0", "L1", "S1"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 1000)
	connect(raw, "", vc, "W")
	connect(raw, "A", vc, "A")
	connect(xy, "", vc, "XY")
	for i, (pin, name) in enumerate((("MaxR", "GrassMaxGravel"), ("MaxB", "GrassMaxDirt"), ("Metres", "PathAlphaMetres"), ("Half", "PathHalf"))):
		connect(scalar(m, name, 0.0, -1100, 1100 + 80 * i), "", vc, pin)
	for i, (pin, name) in enumerate((("L0", "Strip0Line"), ("S0", "Strip0Size"), ("L1", "Strip1Line"), ("S1", "Strip1Size"))):
		p = vector(m, name, (0, 0, 0, 0), -1100, 1500 + 200 * i)
		connect(p, "RGBA" if name.endswith("Line") else "", vc, pin)
	def weight(channel, y):
		c = expr(m, unreal.MaterialExpressionComponentMask, -600, y, r=channel == "R", g=channel == "G", b=channel == "B", a=False)
		connect(vc, "", c, "")
		return c
	l1 = expr(m, unreal.MaterialExpressionLinearInterpolate, -500, 0)
	# The sun is strong: untinted, the grass photo washes out to pale straw. Castle Defence sets its own tint too.
	grass_tint = expr(m, unreal.MaterialExpressionMultiply, -650, -150)
	connect(grass, "RGB", grass_tint, "A")
	# Far off, where there are no more tufts (20 -> 45 m), it takes on their green, or the meadow would turn dull olive there.
	by_distance = custom(m, "return lerp(Near.rgb, Far.rgb, saturate((D - 2000.0) / 2500.0));", ["Near", "Far", "D"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -750, -400)
	connect(vector(m, "GrassTint", (0.10, 0.20, 0.07, 1), -1000, -500), "", by_distance, "Near")
	connect(vector(m, "GrassTintFar", (0.10, 0.36, 0.06, 1), -1000, -300), "", by_distance, "Far")
	connect(expr(m, unreal.MaterialExpressionPixelDepth, -1000, -150), "", by_distance, "D")
	connect(by_distance, "", grass_tint, "B")
	connect(grass_tint, "", l1, "A")
	connect(gravel, "RGB", l1, "B")
	connect(weight("R", 1000), "", l1, "Alpha")
	l2 = expr(m, unreal.MaterialExpressionLinearInterpolate, -300, 200)
	connect(l1, "", l2, "A")
	connect(dirt, "RGB", l2, "B")
	connect(weight("B", 1080), "", l2, "Alpha")
	path_tex = expr(m, unreal.MaterialExpressionTextureObjectParameter, -900, 1250, parameter_name="Path", texture=textures["T_Path"])
	path = custom(m, """float2 dx = ddx(UV), dy = ddy(UV);
if (W < 0.004) { return Ground; }
return lerp(Ground, Texture2DSampleGrad(Path, PathSampler, UV, dx, dy).rgb * float3(0.055, 0.045, 0.04), W);""",
		["Ground", "Path", "UV", "W"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -200, 200)
	connect(l2, "", path, "Ground")
	connect(path_tex, "", path, "Path")
	connect(uv_div(300.0, 1400), "", path, "UV")
	connect(weight("G", 1160), "", path, "W")
	# Macro: multiply by 0.75..1.25
	mscale = expr(m, unreal.MaterialExpressionMultiply, -500, 700)
	half = expr(m, unreal.MaterialExpressionConstant, -700, 800, r=0.5)
	connect(macro, "R", mscale, "A")
	connect(half, "", mscale, "B")
	madd = expr(m, unreal.MaterialExpressionAdd, -350, 700)
	base = expr(m, unreal.MaterialExpressionConstant, -500, 850, r=0.75)
	connect(mscale, "", madd, "A")
	connect(base, "", madd, "B")
	final = expr(m, unreal.MaterialExpressionMultiply, -100, 300)
	connect(path, "", final, "A")
	connect(madd, "", final, "B")
	# Drawn shadows of trees / the house / rocks (the sun casts none from them).
	shade = expr(m, unreal.MaterialExpressionMultiply, 100, 300)
	connect(final, "", shade, "A")
	connect(drawn_shadow(m, textures, -100, 1300), "R", shade, "B")
	mel.connect_material_property(shade, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -100, 500, r=0.92)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	# Low specular: otherwise the sky's reflection washes the grass out to a pale mint at low angles.
	spec = expr(m, unreal.MaterialExpressionConstant, -100, 600, r=0.12)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_water(textures, photo=False):
	"""Opaque lake surface (a translucent plane over half the screen cost too much on the phone's GPU), made to look
	clear and deep anyway. The water mesh (ALakeWorld::BuildWater) carries the depth in vertex colour R
	(0 at the shore line .. 1 deep):
	 - colour: sandy, see-through-looking shallows -> turquoise -> deep blue-green,
	 - a soft animated foam line along the shore, broken up by the wave texture,
	 - two panning wave normal layers (calmer in the shallows) for sun glints,
	 - low specular, so the sky reflection doesn't wash it out (the engine's fresnel still brightens the far water).
	photo: M_WaterPhoto, the Lake's water on missions 8-14 (user's wish): the user's photo right up to the foam instead of the colours by depth."""
	m = new_asset("M_WaterPhoto" if photo else "M_Water", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1600, 0)
	xy = expr(m, unreal.MaterialExpressionComponentMask, -1400, 0, r=True, g=True, b=False, a=False)
	connect(wp, "", xy, "")
	layers = []
	for i, (scale, sx, sy) in enumerate([(900.0, 0.012, 0.007), (1500.0, -0.008, 0.01)]):
		d = expr(m, unreal.MaterialExpressionDivide, -1200, i * 300)
		c = expr(m, unreal.MaterialExpressionConstant, -1400, i * 300 + 100, r=scale)
		connect(xy, "", d, "A")
		connect(c, "", d, "B")
		p = expr(m, unreal.MaterialExpressionPanner, -1000, i * 300, speed_x=sx, speed_y=sy)
		connect(d, "", p, "Coordinate")
		t = tex_param(m, "Normal%d" % i, textures["T_WaterN"], -750, i * 300, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
		connect(p, "", t, "UVs")
		layers.append(t)
	vc = expr(m, unreal.MaterialExpressionVertexColor, -750, 1000)
	time = expr(m, unreal.MaterialExpressionTime, -750, 1100)
	# Normal: waves calmer in the shallows.
	nrm = custom(m, "float k = lerp(0.12, 0.45, saturate(D * 3.0)); return normalize(float3((A.xy + B.xy) * k, 1.0));",
		["A", "B", "D"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 100)
	connect(layers[0], "RGB", nrm, "A")
	connect(layers[1], "RGB", nrm, "B")
	connect(vc, "R", nrm, "D")
	mel.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
	shallow = vector(m, "Shallow", (0.09, 0.15, 0.10, 1), -750, 1300)
	mid = vector(m, "Mid", (0.015, 0.12, 0.12, 1), -750, 1400)
	deep = vector(m, "Deep", (0.006, 0.035, 0.065, 1), -750, 1500)
	# Foam mask (0..1) from depth + a wobble in time + the first wave layer breaking it up (reused to save a 3rd texture fetch).
	foam = custom(m, """if (D > 0.09) { return 0.0; }
float wob = 0.012 * sin(T * 1.3 + N.x * 6.0) + 0.01 * N.y;
float band = 1.0 - smoothstep(0.0, 0.025, D + wob);
float edge = 1.0 - smoothstep(0.025, 0.06, D + wob * 2.0);
float breakup = saturate(N.x * 2.5 + 0.55);
return saturate(band * 0.85 + edge * breakup * 0.45);""",
		["D", "T", "N"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -400, 1000)
	connect(vc, "R", foam, "D")
	connect(time, "", foam, "T")
	connect(layers[0], "RGB", foam, "N")
	col = custom(m, """float3 c = lerp(Shallow.rgb, Mid.rgb, smoothstep(0.0, 0.25, D));
c = lerp(c, Deep.rgb, smoothstep(0.3, 1.0, D));
return lerp(c, float3(0.85, 0.9, 0.9), F);""",
		["D", "F", "Shallow", "Mid", "Deep"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -150, 1100)
	connect(vc, "R", col, "D")
	connect(foam, "", col, "F")
	connect(shallow, "", col, "Shallow")
	connect(mid, "", col, "Mid")
	connect(deep, "", col, "Deep")
	if photo:
		# It drifts slowly and wobbles with the waves; a turned, bigger copy in big soft patches hides the repeats. x 0.36: as dark as
		# the photo itself once the game's sun is on it.
		F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
		taps = []
		for i, code in enumerate(["return P.xy / 900.0 + T * float2(0.008, 0.005) + N.xy * 0.02;",
				"return float2(P.x * 0.8 - P.y * 0.6, P.x * 0.6 + P.y * 0.8) / 1300.0 + T * float2(-0.005, 0.006) + N.xy * 0.02;"]):
			uv = custom(m, code, ["P", "T", "N"], F2, -1200, 2200 + i * 300)
			connect(wp, "", uv, "P")
			connect(time, "", uv, "T")
			connect(layers[0], "RGB", uv, "N")
			t = tex_param(m, "Photo%d" % i, textures["T_WaterPhoto"], -900, 2200 + i * 300)
			connect(uv, "", t, "UVs")
			taps.append(t)
		uvm = custom(m, "return P.xy / 6000.0;", ["P"], F2, -1200, 2900)
		connect(wp, "", uvm, "P")
		macro = tex_param(m, "Macro", textures["T_Macro"], -900, 2900, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
		connect(uvm, "", macro, "UVs")
		col = custom(m, "return lerp(0.36 * lerp(A, B, smoothstep(0.4, 0.6, K)), float3(0.85, 0.9, 0.9), F);",
			["A", "B", "K", "F"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 2300)
		connect(taps[0], "RGB", col, "A")
		connect(taps[1], "RGB", col, "B")
		connect(macro, "R", col, "K")
		connect(foam, "", col, "F")
	shade = expr(m, unreal.MaterialExpressionMultiply, 100, 1100)
	connect(col, "", shade, "A")
	connect(drawn_shadow(m, textures, -150, 1800), "R", shade, "B")
	mel.connect_material_property(shade, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = custom(m, "return lerp(0.04, 0.7, F);", ["F"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -150, 1450)
	connect(foam, "", rough, "F")
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	# Low specular: the sky reflection (sky light) washed everything out to white-blue; this keeps the water's own
	# colours, with sun glints still on the waves.
	spec = expr(m, unreal.MaterialExpressionConstant, -150, 1550, r=0.22)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_emissive():
	m = new_asset("M_Emissive", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	color = vector(m, "Color", (8.0, 5.0, 1.5, 1.0), -400, 0)
	mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.recompile_material(m)
	return m


def material_flame(textures):
	"""The fire breathers' flames (UFlameJetComponent): T_Flame's frames, UV0 = this frame, UV1 = the next one, vertex colour
	R = how far between the two, G = how hot (yellow .. dark red), A = strength. The fire's light is added, and it hides a
	little of what is behind (additive alone vanished against the bright sky)."""
	m = new_asset("M_Flame", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
	m.set_editor_property("two_sided", True)
	vc = expr(m, unreal.MaterialExpressionVertexColor, -900, 400)
	taps = []
	for i in (0, 1):
		tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, i * 200, coordinate_index=i)
		t = tex_param(m, "Tex" if i == 0 else "TexNext", textures["T_Flame"], -900, i * 200)
		connect(tc, "", t, "UVs")
		taps.append(t)
	gain = scalar(m, "Gain", 1.45, -900, 600)
	col = custom(m, "float3 C = lerp(A, B, K); C *= lerp(float3(0.8, 0.2, 0.05), float3(1.0, 0.68, 0.3), Hot); return C * S * Gain;",
		["A", "B", "K", "Hot", "S", "Gain"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -450, 0)
	alpha = custom(m, "return saturate(lerp(A, B, K) * S) * 0.72;", ["A", "B", "K", "S"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT1, -450, 300)
	connect(taps[0], "RGB", col, "A")
	connect(taps[1], "RGB", col, "B")
	connect(taps[0], "A", alpha, "A")
	connect(taps[1], "A", alpha, "B")
	for c in (col, alpha):
		connect(vc, "R", c, "K")
		connect(vc, "A", c, "S")
	connect(vc, "G", col, "Hot")
	connect(gain, "", col, "Gain")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
	mel.recompile_material(m)
	return m


def add_baked_light(mat):
	"""The torch light worked out beforehand (World/BakedLight.h), for materials worn by rooms: static switch BakedLight (off; on in
	the "_Baked" instances) adds base colour x that light to the glow. One 3D texture read per pixel; where to read is worked out per
	corner of the mesh (full precision, cheaper). C++ sets the parameters (FBakedLight::Apply)."""
	if "BakedLight" in [str(n) for n in mel.get_static_switch_parameter_names(mat)]:
		return
	base = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
	base_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_BASE_COLOR)
	glow = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	glow_out = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	if glow is None:
		glow, glow_out = expr(mat, unreal.MaterialExpressionConstant3Vector, 0, 900), ""
	wp = expr(mat, unreal.MaterialExpressionWorldPosition, -1400, 1000)
	nrm = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1400, 1120)
	corner = vector(mat, "BakedCorner", (0, 0, 0, 30), -1400, 1240)
	axes = vector(mat, "BakedAxes", (0.001, 0, 0, 0.001), -1400, 1400)
	scale = vector(mat, "BakedScale", (0.001, 1, 0, 0), -1400, 1560)
	uvw = custom(mat, "float3 L = P + N * C.w - C.xyz; return float3(dot(L.xy, A.xy), dot(L.xy, A.zw), L.z * S.x);",
		["P", "N", "C", "A", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -1050, 1050)
	time = expr(mat, unreal.MaterialExpressionTime, -1400, 1720)
	# The fires' unrest: the light of a place breathes a little, each place in its own time.
	unrest = custom(mat, "float a = dot(P.xy, float2(0.0043, 0.0031)) + P.z * 0.002; return 1.0 + 0.035 * sin(T * 6.3 + a) + 0.025 * sin(T * 13.7 + a * 2.1);",
		["P", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -1050, 1300)
	for pin, node, out in (("P", wp, ""), ("N", nrm, ""), ("C", corner, "RGBA"), ("A", axes, "RGBA"), ("S", scale, "RGBA")):
		connect(node, out, uvw, pin)
	connect(wp, "", unrest, "P")
	connect(time, "", unrest, "T")
	uvw_ps = expr(mat, unreal.MaterialExpressionVertexInterpolator, -800, 1050)
	connect(uvw, "", uvw_ps, "")
	unrest_ps = expr(mat, unreal.MaterialExpressionVertexInterpolator, -800, 1300)
	connect(unrest, "", unrest_ps, "")
	default = eal.load_asset("/Engine/EngineResources/DefaultVolumeTexture")
	tex = expr(mat, unreal.MaterialExpressionTextureSampleParameterVolume, -600, 1050, parameter_name="BakedTex", texture=default)
	tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if default.get_editor_property("srgb")
		else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(uvw_ps, "", tex, "UVs")
	color = vector(mat, "BakedColor", (1.0, 0.66, 0.34, 1), -600, 1350)
	light = custom(mat, "float3 F = (T.rgb * 2.0 - 1.0) * 2.0;\n"
		"return Base * C.rgb * (T.a * T.a * S.y * max(0.0, 1.0 + dot(F, N)) * Unrest) + Glow;",
		["T", "N", "S", "C", "Unrest", "Base", "Glow"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -250, 1050)
	for pin, node, out in (("T", tex, "RGBA"), ("N", nrm, ""), ("S", scale, "RGBA"), ("C", color, "RGBA"), ("Unrest", unrest_ps, ""),
			("Base", base, base_out), ("Glow", glow, glow_out)):
		connect(node, out, light, pin)
	switch = expr(mat, unreal.MaterialExpressionStaticSwitchParameter, 100, 950, parameter_name="BakedLight", default_value=False)
	connect(light, "", switch, "True")
	connect(glow, glow_out, switch, "False")
	mel.connect_material_property(switch, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.recompile_material(mat)


# What the rooms lit by baked torch light wear (ALakeWorld::Torchlit / Shade look for "<name>_Baked").
BAKED_PARENTS = ["M_WorldTex", "M_LakeCastleStone", "M_CastleBanner", "M_CastleSteps"]
BAKED = ["M_LakeCastleStone", "MI_CastleStone", "MI_CastleStoneTrim", "MI_CastleStoneDark", "MI_CastleCobbleStone", "MI_CastleRailStone",
	"MI_CastleSteps", "MI_CastleWood", "MI_CastleIronMetal", "MI_CastleGoldMetal", "MI_CastleBannerRed", "MI_CastleBannerBlue",
	"MI_LabyrinthWall", "MI_Metal", "MI_Rock", "MI_Concrete", "MI_Wood"]


def baked_materials():
	"""Adds the baked light to the room materials and makes their "_Baked" children (the same but for the switch)."""
	have = lambda name: eal.does_asset_exist(MAT_DIR + "/" + name)
	for name in filter(have, BAKED_PARENTS):
		mat = eal.load_asset(MAT_DIR + "/" + name)
		add_baked_light(mat)
		eal.save_loaded_asset(mat)
	for name in filter(have, BAKED):
		mi = instance(name + "_Baked", eal.load_asset(MAT_DIR + "/" + name))
		mel.set_material_instance_static_switch_parameter_value(mi, "BakedLight", True)
		mel.update_material_instance(mi)
		eal.save_loaded_asset(mi)
	log("baked light: %d materials" % len(BAKED))


def castle_rail_stone(world, textures):
	"""The castle stairs' handrails and their side away from the courtyard (the user's photo, castle_stair_stone.py)."""
	return instance("MI_CastleRailStone", world, {"Tex": textures["T_CastleRailStone"]},
		{"TileSize": 200.0, "Roughness": 0.9, "Metallic": 0.0}, {"TintA": (1, 1, 1, 1), "TintB": (0.96, 0.96, 0.96, 1)})


def labyrinth_wall_stone(world, textures):
	"""The Labyrinth mode's towering stone walls (the user's natural fieldstone wall photo, labyrinth_wall.py)."""
	return instance("MI_LabyrinthWall", world, {"Tex": textures["T_LabyrinthWall"]},
		{"TileSize": 260.0, "Roughness": 0.92, "Metallic": 0.0}, {"TintA": (1, 1, 1, 1), "TintB": (0.95, 0.95, 0.94, 1)})


def pier_deck(mesh, textures):
	"""The Lake pier's deck (pier_deck.py; UVs from ALakeWorld::BuildPier)."""
	return instance("MI_PierDeck", mesh, {"Tex": textures["T_PierDeck"]},
		{"Tiling": 1.0, "Roughness": 0.85, "Metallic": 0.0, "Glow": 0.0}, {"Tint": (1, 1, 1, 1)})


def material_sky():
	"""Sky dome (ALakeWorld::BuildSky): the mobile renderer only draws the SkyAtmosphere on a mesh whose material is
	tagged IsSky and shows the atmosphere's sky colour (without it, a debug warning is printed on screen)."""
	m = new_asset("M_Sky", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("is_sky", True)
	m.set_editor_property("two_sided", True)
	lum = expr(m, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -400, 0)
	mel.connect_material_property(lum, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.recompile_material(m)
	return m


def material_lake_sky(textures):
	"""The Lake's sky: the user's photo (T_LakeSky) by day. ALakeWorld::ApplySkyStage sets, per sun stage: Day (1 = the photo's
	blue, 0 = the engine's own sunset / night sky) and CloudTint (the photo's clouds stay, in that light's colour)."""
	m = new_asset("M_LakeSky", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("is_sky", True)
	m.set_editor_property("two_sided", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 0)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1100, 150)
	uv = custom(m, """float3 d = normalize(P - C);
return float2(frac(atan2(d.y, d.x) / 6.2831853 + 1.0), clamp(acos(clamp(d.z, 0.0, 1.0)) / 1.5707963, 0.001, 0.999));""",
		["P", "C"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -850, 0)
	connect(wp, "", uv, "P")
	connect(cam, "", uv, "C")
	tex = tex_param(m, "Tex", textures["T_LakeSky"], -600, 0)
	connect(uv, "", tex, "UVs")
	own = expr(m, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -600, 300)
	day = scalar(m, "Day", 1.0, -600, 400)
	tint = vector(m, "CloudTint", (1.5, 1.5, 1.5, 1), -600, 500)
	col = custom(m, "return lerp(lerp(Own, T * 1.5, Day), T * Tint.rgb, A);", ["T", "A", "Own", "Day", "Tint"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -250, 0)
	connect(tex, "RGB", col, "T")
	connect(tex, "A", col, "A")
	connect(own, "", col, "Own")
	connect(day, "", col, "Day")
	connect(tint, "", col, "Tint")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.recompile_material(m)
	return m


def material_outline():
	"""Dark contour round the creature: an inflated copy of each body part showing only its back faces
	("inverted hull"; the component reverses culling, so the material stays opaque). The vertex shader pushes the copy out by Thickness cm along the part's own axes (so cubes,
	spheres and cylinders all grow evenly, without tearing at hard edges), and further with camera distance
	(WidthPerCm), so the line stays a couple of pixels wide far away and the creature stays easy to spot."""
	m = new_asset("M_Outline", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	color = vector(m, "Color", (0.0, 0.0, 0.0, 1.0), -400, 0)
	mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	# World position offset.
	lp = expr(m, unreal.MaterialExpressionLocalPosition, -1100, 400)
	axes = []
	for i, v in enumerate(((1, 0, 0), (0, 1, 0), (0, 0, 1))):
		c = expr(m, unreal.MaterialExpressionConstant3Vector, -1300, 520 + i * 120, constant=unreal.LinearColor(v[0], v[1], v[2], 0))
		t = expr(m, unreal.MaterialExpressionTransform, -1100, 520 + i * 120,
			transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
			transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
		connect(c, "", t, "")
		axes.append(t)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1300, 900)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1300, 1000)
	dist = expr(m, unreal.MaterialExpressionDistance, -1100, 950)
	connect(wp, "", dist, "A")
	connect(cam, "", dist, "B")
	thick = scalar(m, "Thickness", 1.5, -1100, 1100)
	px = scalar(m, "WidthPerCm", 0.002, -1100, 1200)
	code = ("float T = max(Thick, PerCm * D);\n"
		"float3 L = LP / 50.0;\n"  # engine basic shapes span -50..50 on each axis
		"return (L.x * normalize(AX) + L.y * normalize(AY) + L.z * normalize(AZ)) * T;")
	off = custom(m, code, ["LP", "AX", "AY", "AZ", "D", "Thick", "PerCm"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 700)
	connect(lp, "", off, "LP")
	for n, t in zip(("AX", "AY", "AZ"), axes):
		connect(t, "", off, n)
	connect(dist, "", off, "D")
	connect(thick, "", off, "Thick")
	connect(px, "", off, "PerCm")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def material_face_outline(textures):
	"""Dark contour round the face picture: the picture's alpha cut-out on a copy of the mask just behind it, with
	its vertices pushed out across the face from its centre (component origin) by the same width as M_Outline."""
	m = new_asset("M_FaceOutline", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	m.set_editor_property("opacity_mask_clip_value", 0.5)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -900, 0)
	tex = tex_param(m, "Tex", textures["T_Face"], -700, 0)
	connect(tc, "", tex, "UVs")
	mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
	color = vector(m, "Color", (0.0, 0.0, 0.0, 1.0), -400, -150)
	mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	lp = expr(m, unreal.MaterialExpressionLocalPosition, -1500, 400)
	# Only out across the face (local Y/Z): pushing along the depth axis would bring it in front of the picture.
	flat = expr(m, unreal.MaterialExpressionMultiply, -1300, 400)
	mask = expr(m, unreal.MaterialExpressionConstant3Vector, -1500, 500, constant=unreal.LinearColor(0, 1, 1, 0))
	connect(lp, "", flat, "A")
	connect(mask, "", flat, "B")
	lw = expr(m, unreal.MaterialExpressionTransform, -1100, 400,
		transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
		transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
	connect(flat, "", lw, "")
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1300, 600)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1300, 700)
	dist = expr(m, unreal.MaterialExpressionDistance, -1100, 650)
	connect(wp, "", dist, "A")
	connect(cam, "", dist, "B")
	thick = scalar(m, "Thickness", 1.5, -1100, 800)
	px = scalar(m, "WidthPerCm", 0.002, -1100, 900)
	off = custom(m, "return normalize(Dir) * max(Thick, PerCm * D);", ["Dir", "D", "Thick", "PerCm"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 600)
	connect(lw, "", off, "Dir")
	connect(dist, "", off, "D")
	connect(thick, "", off, "Thick")
	connect(px, "", off, "PerCm")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def instance(name, parent, textures=None, scalars=None, vectors=None):
	mi = new_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
	mel.set_material_instance_parent(mi, parent)
	for k, v in (textures or {}).items():
		mel.set_material_instance_texture_parameter_value(mi, k, v)
	for k, v in (scalars or {}).items():
		mel.set_material_instance_scalar_parameter_value(mi, k, v)
	for k, v in (vectors or {}).items():
		mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
	return mi


TEXTURES = {}


def material_castle_floor(textures):
	"""Sunlit castle courtyard flagstones: world-space cobblestone + subtle macro variation x drawn shadows
	(ShadowTex, painted at high resolution over the castle by ALakeWorld::PaintShadows)."""
	m = new_asset("M_CastleFloor", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1500, 0)
	nrm = expr(m, unreal.MaterialExpressionVertexNormalWS, -1500, 150)
	tile = scalar(m, "TileSize", 260.0, -1500, 300)
	uv = custom(m, "float3 n = abs(N);\n"
		"float2 uv = (n.z >= n.x && n.z >= n.y) ? P.xy : ((n.x >= n.y) ? P.yz : P.xz);\n"
		"uv.y = -uv.y;\nreturn uv / S;",
		["P", "N", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1150, 80)
	connect(wp, "", uv, "P")
	connect(nrm, "", uv, "N")
	connect(tile, "", uv, "S")
	xy = expr(m, unreal.MaterialExpressionComponentMask, -1300, 360, r=True, g=True, b=False, a=False)
	connect(wp, "", xy, "")
	uv_macro = expr(m, unreal.MaterialExpressionDivide, -1100, 360)
	mc = expr(m, unreal.MaterialExpressionConstant, -1300, 440, r=2400.0)
	connect(xy, "", uv_macro, "A")
	connect(mc, "", uv_macro, "B")
	tex = tex_param(m, "Tex", textures["T_CastleCobble"], -850, 0)
	macro = tex_param(m, "Macro", textures["T_Macro"], -850, 300, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(uv, "", tex, "UVs")
	connect(uv_macro, "", macro, "UVs")
	tint = vector(m, "Tint", (1.0, 1.0, 1.0, 1), -850, 560)
	lit = custom(m, "return C * T.rgb * (0.86 + 0.28 * M);", ["C", "T", "M"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 160)
	connect(tex, "RGB", lit, "C")
	connect(tint, "", lit, "T")
	connect(macro, "R", lit, "M")
	shade = expr(m, unreal.MaterialExpressionMultiply, -180, 160)
	connect(lit, "", shade, "A")
	connect(drawn_shadow(m, textures, -240, 620), "R", shade, "B")
	mel.connect_material_property(shade, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -180, 360, r=0.84)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	spec = expr(m, unreal.MaterialExpressionConstant, -180, 460, r=0.28)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_castle_steps(textures):
	"""Castle stair & dais steps: T_CastleSteps photo on top walking surfaces (N.z > 0.7), single uniform
	matching greenish stone colour on all vertical risers and sides."""
	m = new_asset("M_CastleSteps", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1400, 0)
	nrm = expr(m, unreal.MaterialExpressionVertexNormalWS, -1400, 160)
	size = scalar(m, "TileSize", 220.0, -1400, 300)
	uv = custom(m, "return float2(P.x, -P.y) / S;", ["P", "S"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1100, 0)
	connect(wp, "", uv, "P")
	connect(size, "", uv, "S")
	tex = tex_param(m, "Tex", textures["T_CastleSteps"], -800, 0)
	connect(uv, "", tex, "UVs")
	side = vector(m, "SideColor", (0.11, 0.20, 0.075, 1), -800, 260)
	pick = custom(m, "return (N.z > 0.7) ? Top : Side;", ["N", "Top", "Side"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -450, 120)
	connect(nrm, "", pick, "N")
	connect(tex, "RGB", pick, "Top")
	connect(side, "", pick, "Side")
	mel.connect_material_property(pick, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = scalar(m, "Roughness", 0.84, -450, 340)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	metal = scalar(m, "Metallic", 0.0, -450, 440)
	mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
	mel.recompile_material(m)
	return m


def material_castle_banner(textures):
	"""Two-sided woven royal castle banner with live wind ripple pinned at the top crossbar (UV.y = 0)."""
	m = new_asset("M_CastleBanner", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
	tex = tex_param(m, "Tex", textures["T_CastleBannerRed"], -850, 0)
	connect(tc, "", tex, "UVs")
	mel.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	# Faint warm bounce so rich red/blue banners stay vivid even on the shaded side of a tower.
	glow = expr(m, unreal.MaterialExpressionMultiply, -500, 180)
	gk = expr(m, unreal.MaterialExpressionConstant, -750, 260, r=0.06)
	connect(tex, "RGB", glow, "A")
	connect(gk, "", glow, "B")
	mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -500, 360, r=0.72)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	# Gentle wind wave along world X/Y, anchored at the top crossbar (UV.y == 0).
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 560)
	wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
	t = expr(m, unreal.MaterialExpressionTime, -1100, 680)
	wpo = custom(m, """float k = saturate(UV.y);
float ph = dot(P.xy, float2(0.003, 0.002)) + k * 4.5;
float w = (sin(T * 2.6 - ph) * 0.65 + sin(T * 4.1 - ph * 1.6) * 0.35) * k * k;
return float3(w * 14.0, w * 9.0, 0.0);""", ["UV", "P", "T"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -680, 600)
	connect(tc, "", wpo, "UV")
	connect(wp, "", wpo, "P")
	connect(t, "", wpo, "T")
	mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def material_mountain(textures):
	"""Distant 3D alpine peaks surrounding the castle valley: UV.y encodes height (0 base .. 1 summit),
	blending deep alpine forest -> cool sunlit granite rock -> jagged snow-capped summit."""
	m = new_asset("M_Mountain", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1200, 180)
	xy = expr(m, unreal.MaterialExpressionComponentMask, -1000, 180, r=True, g=True, b=False, a=False)
	connect(wp, "", xy, "")
	uv_r = expr(m, unreal.MaterialExpressionDivide, -850, 180)
	rc = expr(m, unreal.MaterialExpressionConstant, -1000, 280, r=1800.0)
	connect(xy, "", uv_r, "A")
	connect(rc, "", uv_r, "B")
	rock = tex_param(m, "Rock", textures["T_Rock"], -650, 180)
	connect(uv_r, "", rock, "UVs")
	col = custom(m, """float h = saturate(UV.y);
float n = dot(R, float3(0.33, 0.33, 0.34));
float3 forest = float3(0.055, 0.13, 0.065) * (0.72 + 0.52 * n);
float3 granite = float3(0.18, 0.22, 0.29) * (0.68 + 0.64 * R);
float3 snow = float3(0.76, 0.82, 0.90) * (0.88 + 0.18 * n);
float t_rock = smoothstep(0.28, 0.56, h + (n - 0.5) * 0.22);
float t_snow = smoothstep(0.72, 0.90, h + (n - 0.5) * 0.24);
return lerp(lerp(forest, granite, t_rock), snow, t_snow);""",
		["UV", "R"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -320, 100)
	connect(tc, "", col, "UV")
	connect(rock, "RGB", col, "R")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -320, 320, r=0.92)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	spec = expr(m, unreal.MaterialExpressionConstant, -320, 420, r=0.12)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_ruins_floor(textures):
	"""Survival 2 ruined arena combat floor: world-mapped cracked dusty grey concrete + drawn architectural shadows +
	high-contrast rubble slope blend via vertex colour R (0 = arena concrete floor, 1 = steep jagged rubble banks)."""
	m = new_asset("M_RuinsFloor", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 0)
	uv_fl = custom(m, "return P.xy / 360.0;", ["P"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -880, -80)
	connect(wp, "", uv_fl, "P")
	uv_rb = custom(m, "return P.xy / 280.0;", ["P"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -880, 120)
	connect(wp, "", uv_rb, "P")
	uv_mac = custom(m, "return P.xy / 1900.0;", ["P"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -880, 320)
	connect(wp, "", uv_mac, "P")
	fl = tex_param(m, "FloorTex", textures["T_RuinsFloor"], -640, -100)
	rb = tex_param(m, "RubbleTex", textures["T_RuinsRubble"], -640, 120)
	mac = tex_param(m, "MacroTex", textures["T_Macro"], -640, 320, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(uv_fl, "", fl, "UVs")
	connect(uv_rb, "", rb, "UVs")
	connect(uv_mac, "", mac, "UVs")
	vc = expr(m, unreal.MaterialExpressionVertexColor, -640, 520)
	sh = drawn_shadow(m, textures, -640, -340)
	col = custom(m, """float3 base = lerp(F * float3(0.95, 0.96, 0.98), R * float3(0.68, 0.71, 0.76), saturate(VR));
float macro = 0.78 + 0.44 * M;
return base * macro * lerp(0.38, 1.0, Sh);""",
		["F", "R", "M", "VR", "Sh"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -280, 120)
	connect(fl, "RGB", col, "F")
	connect(rb, "RGB", col, "R")
	connect(mac, "R", col, "M")
	connect(vc, "R", col, "VR")
	connect(sh, "R", col, "Sh")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = expr(m, unreal.MaterialExpressionConstant, -280, 340, r=0.92)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	spec = expr(m, unreal.MaterialExpressionConstant, -280, 440, r=0.14)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


def material_storm_sky(textures):
	"""Survival 2 brooding overcast storm-cloud sky dome with dramatic silver cloud break (seamless hemisphere
	projection: zero horizontal stretching and zero seam!)."""
	m = new_asset("M_StormSky", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("two_sided", True)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1000, 0)
	uv = custom(m, """float3 d = normalize(P - float3(0.0, 0.0, -3500.0));
float2 h = d.xy / (1.0 + max(d.z, 0.0));
return saturate(h * 0.48 + 0.5);""", ["P"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -740, 0)
	connect(wp, "", uv, "P")
	tex = tex_param(m, "SkyTex", textures["T_StormSky"], -480, 0)
	connect(uv, "", tex, "UVs")
	mel.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.recompile_material(m)
	return m


def material_dust_wisp(textures):
	"""Survival 2 translucent battle-dust wisps drifting low across the ruined pit floor (fades smoothly near camera)."""
	m = new_asset("M_DustWisp", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	m.set_editor_property("two_sided", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
	tex = tex_param(m, "Tex", textures["T_DustWisp"], -720, 0)
	connect(tc, "", tex, "UVs")
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1000, 260)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1000, 380)
	op = scalar(m, "Opacity", 0.34, -1000, 500)
	fade = custom(m, """float d = length(P.xy - Cam.xy);
return A * Op * smoothstep(450.0, 1400.0, d);""",
		["P", "Cam", "A", "Op"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -420, 280)
	connect(wp, "", fade, "P")
	connect(cam, "", fade, "Cam")
	connect(tex, "A", fade, "A")
	connect(op, "", fade, "Op")
	mel.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY)
	mel.recompile_material(m)
	return m


def material_lake_castle_stone(textures):
	"""Mossy old stone walls of the Lake map's castle (T_LakeCastleStone, the user's photo): uses the mesh's
	metre-scale UVs (so rotated walls and cylindrical towers never stretch the stones) with subtle world-space
	macro weathering to break up repetition across tall 3+ storey facades."""
	m = new_asset("M_LakeCastleStone", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("fully_rough", True)
	m.set_editor_property("used_with_instanced_static_meshes", True)
	tc = expr(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
	tex = tex_param(m, "Tex", textures["T_LakeCastleStone"], -800, 0)
	connect(tc, "", tex, "UVs")
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1250, 260)
	uv_macro = custom(m, "return float2(P.x + P.y * 0.7, P.z * 1.1) / 1800.0;", ["P"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT2, -1000, 260)
	connect(wp, "", uv_macro, "P")
	macro = tex_param(m, "Macro", textures["T_Macro"], -780, 260, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
	connect(uv_macro, "", macro, "UVs")
	tint = vector(m, "Tint", (1.0, 1.0, 1.0, 1.0), -780, 500)
	col = custom(m, "return C * T.rgb * (0.86 + 0.28 * M);", ["C", "T", "M"],
		unreal.CustomMaterialOutputType.CMOT_FLOAT3, -440, 160)
	connect(tex, "RGB", col, "C")
	connect(tint, "", col, "T")
	connect(macro, "R", col, "M")
	mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
	rough = scalar(m, "Roughness", 0.88, -440, 360)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	spec = scalar(m, "Specular", 0.20, -440, 460)
	mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
	mel.recompile_material(m)
	return m


# Leaves of the simple far trees: material, picture, tint (as the full trees').
FAR_LEAVES = (("MI_FarPine", "T_FarPine", (0.9, 1.0, 0.9)), ("MI_FarLeaves", "T_FarLeaves", (1.0, 1.05, 0.9)),
	("MI_FarBlossom", "T_FarBlossom", (1.0, 0.48, 0.68)), ("MI_FarOldLeaves", "T_FarOldLeaves", (1.0, 1.0, 1.0)))


def tree_materials(tx):
	"""The trees' leaves and their far-away pictures (the leaves' tints are in tools/art/tree_views.py too). Returns M_Foliage."""
	# Pictures of dense 5-tree clumps deep in the fog (tools/art/tree_clumps.py).
	instance("MI_TreeClumps", material_tree_card(tx), {"Tex": tx["T_TreeClumps"]})
	material_tree_view(tx)
	foliage = material_foliage(tx)
	instance("MI_QT_Leaves", foliage, {"Tex": tx["T_QT_Leaves"]}, vectors={"Tint": (1.0, 1.05, 0.9, 1)})
	instance("MI_QT_Pine", foliage, {"Tex": tx["T_QT_Pine"]}, vectors={"Tint": (0.9, 1.0, 0.9, 1)})
	# The twisted trees' grey leaves tinted as a pink blossom tree.
	instance("MI_QT_Blossom", foliage, {"Tex": tx["T_QT_LeavesTwisted"]}, vectors={"Tint": (1.0, 0.48, 0.68, 1)})
	if tx.get("T_FarPine"):
		# The simple far trees (tools/art/tree_far.py).
		far = material_foliage(tx, "M_FoliageFar", True)
		for mi, tex, tint in FAR_LEAVES:
			instance(mi, far, {"Tex": tx[tex]}, vectors={"Tint": (*tint, 1)})
	return foliage


def build_materials(tx):
	TEXTURES.update(tx)
	make_mpc()
	world = material_world_tex(tx)
	mesh = material_mesh_tex(tx)
	material_terrain(tx)
	material_lake_sky(tx)
	material_fog_sheet()
	face = material_face(tx)
	material_grass()
	material_grass_far(tx)
	material_water(tx)
	if "T_WaterPhoto" in tx:
		material_water(tx, photo=True)
	emissive = material_emissive()
	material_sky()
	material_outline()
	face_outline = material_face_outline(tx)
	material_castle_floor(tx)
	castle_steps = material_castle_steps(tx) if "T_CastleSteps" in tx else None
	banner = material_castle_banner(tx)
	material_mountain(tx)
	if "T_RuinsFloor" in tx:
		material_ruins_floor(tx)
		material_storm_sky(tx)
		material_dust_wisp(tx)
	if "T_CastleRailStone" in tx:
		castle_rail_stone(world, tx)
	if "T_LabyrinthWall" in tx:
		labyrinth_wall_stone(world, tx)
	if "T_PierDeck" in tx:
		pier_deck(mesh, tx)
	if "T_Flame" in tx:
		material_flame(tx)
	if "T_LakeCastleStone" in tx:
		material_lake_castle_stone(tx)

	def w(name, tex, tile, rough=0.85, a=(1, 1, 1, 1), b=None, metallic=0.0):
		instance(name, world, {"Tex": tx[tex]}, {"TileSize": tile, "Roughness": rough, "Metallic": metallic},
			{"TintA": a, "TintB": b or a})

	def mt(name, tex, tiling=1.0, rough=0.7, tint=(1, 1, 1, 1), metallic=0.0, glow=0.0):
		instance(name, mesh, {"Tex": tx[tex]}, {"Tiling": tiling, "Roughness": rough, "Metallic": metallic, "Glow": glow}, {"Tint": tint})

	# The creature's skin, face parts and clothes glow (CREATURE_GLOW x their colour) so they stay bright and clearly
	# visible from far away, even in shade or against the sun.
	G = CREATURE_GLOW

	# World (box-mapped) materials for the map. Tile sizes in cm.
	w("MI_Brick", "T_Brick", HOUSE_STONE_TILE, 0.9)  # the house: the user's stone wall photo (house_stone.py)
	w("MI_Roof", "T_Roof", 150.0, 0.8)
	w("MI_Wood", "T_Wood", 120.0, 0.8)
	w("MI_Plaster", "T_Plaster", 200.0, 0.9)
	w("MI_Concrete", "T_Concrete", 150.0, 0.9)
	w("MI_Plastic", "T_Plastic", 100.0, 0.45)
	w("MI_Metal", "T_Metal", 60.0, 0.5, (0.55, 0.55, 0.55, 1), metallic=0.8)
	w("MI_Glass", "T_Plastic", 100.0, 0.05, (0.05, 0.07, 0.09, 1), metallic=0.6)
	w("MI_WhitePaint", "T_Plastic", 100.0, 0.6, (0.95, 0.95, 0.93, 1))
	w("MI_Bark", "T_Bark", 90.0, 0.95, (1.75, 1.45, 1.1, 1), (1.45, 1.2, 0.92, 1))  # brighter, warmer brown trunks
	# Summer deciduous greens with per-tree variation (yellow-green .. deep green).
	w("MI_Leaves", "T_Leaves", 160.0, 0.8, (0.30, 0.48, 0.12, 1), (0.13, 0.30, 0.07, 1))
	w("MI_LeavesFar", "T_Leaves", 400.0, 0.9, (0.14, 0.26, 0.07, 1), (0.08, 0.18, 0.05, 1))
	w("MI_Hydrangea", "T_Leaves", 25.0, 0.8, (1.3, 1.3, 1.25, 1), (1.15, 1.2, 1.1, 1))
	w("MI_Rock", "T_Rock", 150.0, 0.85, (0.72, 0.68, 0.64, 1), (0.5, 0.48, 0.46, 1))

	# Castle Defence materials: warm sunlit honeyed limestone, pale carved trim, dark granite plinths,
	# royal slate-blue roofs, dark oak timber, burnished gold & wrought iron, billowing heraldic banners.
	if "T_CastleStone" in tx:
		w("MI_CastleStone", "T_CastleStone", 480.0, 0.84, (1.0, 1.0, 1.0, 1), (0.96, 0.96, 0.96, 1))
		w("MI_CastleStoneTrim", "T_CastleStoneTrim", 170.0, 0.78, (1.08, 1.06, 1.00, 1), (1.02, 1.00, 0.95, 1))
		w("MI_CastleStoneDark", "T_CastleStoneDark", 210.0, 0.88, (0.95, 0.97, 1.02, 1), (0.85, 0.87, 0.92, 1))
		w("MI_CastleCobbleStone", "T_CastleCobble", 260.0, 0.84, (1.02, 1.02, 1.02, 1), (0.95, 0.95, 0.95, 1))
		if castle_steps is not None:
			instance("MI_CastleSteps", castle_steps, {"Tex": tx["T_CastleSteps"]},
				{"TileSize": 220.0, "Roughness": 0.84}, {"SideColor": (0.11, 0.20, 0.075, 1)})
		mt("MI_CastleTower", "T_CastleStone", 1.0, 0.84, (1.0, 1.0, 1.0, 1))
		w("MI_CastleTowerBox", "T_CastleStone", 480.0, 0.84, (1.0, 1.0, 1.0, 1), (0.96, 0.96, 0.96, 1))
		w("MI_CastleSlateRoof", "T_CastleSlate", 160.0, 0.46, (1.05, 1.10, 1.22, 1), (0.95, 1.00, 1.12, 1))
		mt("MI_CastleSlateCone", "T_CastleSlate", 1.0, 0.44, (1.05, 1.10, 1.22, 1))
		w("MI_CastleWood", "T_CastleTimber", 140.0, 0.78, (1.05, 0.98, 0.90, 1), (0.95, 0.88, 0.80, 1))
		w("MI_CastleGoldMetal", "T_CastleGold", 90.0, 0.26, (1.15, 1.05, 0.85, 1), metallic=0.88)
		w("MI_CastleIronMetal", "T_Metal", 70.0, 0.42, (0.14, 0.15, 0.18, 1), metallic=0.86)
		w("MI_CastleGlass", "T_Plastic", 100.0, 0.06, (0.04, 0.08, 0.16, 1), metallic=0.65)
		instance("MI_CastleBannerRed", banner, {"Tex": tx["T_CastleBannerRed"]})
		instance("MI_CastleBannerBlue", banner, {"Tex": tx["T_CastleBannerBlue"]})
	if "T_RuinsConcrete" in tx:
		w("MI_RuinsConcrete", "T_RuinsConcrete", 220.0, 0.90, (1.02, 1.03, 1.06, 1), (0.86, 0.88, 0.92, 1))
		w("MI_RuinsConcreteDark", "T_RuinsConcrete", 240.0, 0.93, (0.58, 0.61, 0.66, 1), (0.45, 0.48, 0.54, 1))
		w("MI_RuinsRubble", "T_RuinsRubble", 180.0, 0.92, (0.96, 0.97, 0.99, 1), (0.72, 0.74, 0.78, 1))

	# Mesh-UV materials for things that move.
	mt("MI_Skin", "T_Skin", 3.0, 0.6, (0.95, 0.52, 0.30, 1), glow=G)  # olive skin tinted brown: stands out from grass
	mt("MI_EarInner", "T_Skin", 2.0, 0.5, (1.6, 0.7, 0.35, 1), glow=G)
	mt("MI_EyeWhite", "T_Plaster", 1.0, 0.15, (1.25, 1.2, 1.15, 1), glow=G)
	mt("MI_EyeRim", "T_Plastic", 1.0, 0.4, (0.55, 0.12, 0.08, 1), glow=G)
	mt("MI_Iris", "T_Plastic", 1.0, 0.2, (0.55, 0.22, 0.04, 1), glow=G)
	mt("MI_Pupil", "T_Plastic", 1.0, 0.1, (0.01, 0.01, 0.01, 1))
	mt("MI_Lips", "T_Plastic", 1.0, 0.4, (0.62, 0.22, 0.18, 1), glow=G)
	mt("MI_MouthDark", "T_Plastic", 1.0, 0.6, (0.05, 0.01, 0.01, 1))
	mt("MI_Teeth", "T_Plaster", 1.0, 0.3, (1.15, 1.08, 0.85, 1), glow=G)
	mt("MI_Brow", "T_Bark", 1.0, 0.9, (0.6, 0.45, 0.35, 1), glow=G)
	mt("MI_Cloth", "T_Plaster", 2.0, 0.85, (0.03, 0.2, 1.1, 1), glow=G)  # vivid blue clothing
	mt("MI_ClothWhite", "T_Plaster", 2.0, 0.85, (1.15, 1.15, 1.15, 1), glow=G)  # white trim on it
	mt("MI_SpearWood", "T_Wood", 1.0, 0.8, (1.1, 1.0, 0.9, 1))
	mt("MI_SpearTip", "T_Rock", 1.0, 0.6, (0.7, 0.7, 0.72, 1))
	mt("MI_GunMetal", "T_Metal", 1.0, 0.35, (0.12, 0.12, 0.13, 1), metallic=0.9)
	mt("MI_GunWood", "T_Wood", 1.0, 0.6, (0.9, 0.75, 0.6, 1))
	tree_materials(tx)
	instance("MI_Face", face, {"Tex": tx["T_Face"]})
	instance("MI_FaceSurprised", face, {"Tex": tx["T_FaceSurprised"]})
	instance("MI_FaceOutline", face_outline, {"Tex": tx["T_Face"]})
	instance("MI_FaceOutlineSurprised", face_outline, {"Tex": tx["T_FaceSurprised"]})
	# The thrown spear glows so it can be seen in flight (black bands use MI_Pupil).
	instance("MI_SpearGlow", emissive, vectors={"Color": (6.0, 3.6, 0.9, 1.0)})
	instance("MI_MuzzleFlash", emissive, vectors={"Color": (9.0, 6.0, 1.8, 1.0)})

	# Downloaded trees (Quaternius Stylized Nature MegaKit): bark uses the mesh UVs, leaves are masked cards.
	if "T_QT_Bark" in tx:
		mesh_mi = lambda name, tex, tint: instance(name, mesh, {"Tex": tx[tex]}, {"Tiling": 1.0, "Roughness": 0.9, "Specular": 0.1}, {"Tint": tint})
		# The bark of every tree is the user's photo (tools/art/old_tree.py); two instances, one texture.
		mesh_mi("MI_QT_Bark", "T_QT_Bark", (*photo_bark.TINT, 1))
		mesh_mi("MI_QT_BarkTwisted", "T_QT_Bark", (*photo_bark.TINT, 1))
	baked_materials()
	log("materials done")


# ---------------------------------------------------------------- level

def build_level():
	les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
	eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
	if eal.does_asset_exist(MAP_PATH):
		eal.delete_asset(MAP_PATH)
	if not les.new_level(MAP_PATH):
		raise RuntimeError("could not create " + MAP_PATH)
	lake_cls = unreal.load_class(None, "/Script/AndroidGame2.LakeWorld")
	lake = eas.spawn_actor_from_class(lake_cls, unreal.Vector(0, 0, 0))
	lake.set_actor_label("LakeWorld")
	# A PlayerStart for editor convenience (the game mode spawns the player in the yard itself).
	eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, -15000, 300))
	world_settings = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings()
	world_settings.set_editor_property("default_game_mode", unreal.load_class(None, "/Script/AndroidGame2.LakeGameMode"))
	les.save_current_level()
	log("level saved: " + MAP_PATH)


def main():
	if eal.does_asset_exist(MAP_PATH):
		eal.delete_asset(MAP_PATH)
	textures = import_textures()
	import_meshes()
	build_materials(textures)
	eal.save_directory("/Game/Lake", only_if_is_dirty=False, recursive=True)
	build_level()
	log("DONE")


def run():
	try:
		main()
	except Exception as exc:  # noqa: BLE001 - report and still quit the headless editor
		unreal.log_error("[build_content] FAILED: %r" % exc)
		raise
	finally:
		unreal.SystemLibrary.quit_editor()


if not getattr(unreal, "lake_import_only", False):  # import_lake_photos.py only borrows the functions above
	run()
