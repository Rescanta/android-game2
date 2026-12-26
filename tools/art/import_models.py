"""Unreal Editor Python: import the user's Meshy models (SourceArt/Meshy/<Name>/) as skinned meshes.

Run headless via tools/build-models.sh (never opens a window). Idempotent: re-running replaces /Game/Models.
Per model folder: <Name>.fbx (Mixamo-style skeleton, optional animations), T_<Name>.png (colour),
T_<Name>_N.png (normal map). Writes /Game/Models/<Name>/: SK_<Name> (+ skeleton, physics asset),
A_<Name>_<Clip> animations (Run, + Walk / Attack from <Name>_anims*.fbx), MI_<Name> (M_SkinTex), and the shared M_SkinTex / M_SkinOutline materials.
"""
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "SourceArt", "Meshy")
# FBX files cleaned by meshy_prep.py (Blender), see tools/build-models.sh.
PREP = os.path.join(ROOT, "SourceArt", "Generated", "Meshy")
DEST = "/Game/Models"
TEX_MAX = 1024  # phone: the 2K Meshy textures are shrunk on import
TEX_MAX_BY_MODEL = {"Titan": 2048, "BowGiant": 2048}  # the giant is 4-16 m tall and comes close: full size

# Models made from another one by meshy_prep.py: their colour texture lies next to their FBX, the normal map is the other's.
DERIVED = {"Firewing": "Grimwing"}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
ar = unreal.AssetRegistryHelpers.get_asset_registry()


def log(msg):
	unreal.log("[import_models] " + msg)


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


def connect(a, a_out, b, b_in):
	mel.connect_material_expressions(a, a_out, b, b_in)


def material_skin_tex():
	"""Lit, mesh UVs, colour + normal map, tint, self-light (Glow) so enemies stay readable in shade."""
	m = new_asset("M_SkinTex", DEST, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_skeletal_mesh", True)
	# Texture parameters need a default texture or the material doesn't compile (the MI sets the real ones).
	tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -800, 0, parameter_name="Tex",
		texture=unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
	nrm = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -800, 400, parameter_name="Normal",
		texture=unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"),
		sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
	tint = expr(m, unreal.MaterialExpressionVectorParameter, -800, 250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
	mul = expr(m, unreal.MaterialExpressionMultiply, -500, 100)
	connect(tex, "RGB", mul, "A")
	connect(tint, "", mul, "B")
	mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
	glow = expr(m, unreal.MaterialExpressionScalarParameter, -500, 250, parameter_name="Glow", default_value=0.0)
	gmul = expr(m, unreal.MaterialExpressionMultiply, -300, 200)
	connect(mul, "", gmul, "A")
	connect(glow, "", gmul, "B")
	mel.connect_material_property(gmul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
	rough = expr(m, unreal.MaterialExpressionScalarParameter, -300, 400, parameter_name="Roughness", default_value=0.8)
	mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
	mel.recompile_material(m)
	return m


def material_skin_outline():
	"""Dark contour for skinned meshes ("inverted hull": the component reverses culling): every vertex pushed out
	along its normal by Thickness cm, more with camera distance (WidthPerCm) so it stays ~2 px wide far away."""
	m = new_asset("M_SkinOutline", DEST, unreal.Material, unreal.MaterialFactoryNew())
	m.set_editor_property("used_with_skeletal_mesh", True)
	m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	# Skinned meshes can't reverse their culling, so: two-sided, and only the back faces are kept (mask).
	m.set_editor_property("two_sided", True)
	m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
	color = expr(m, unreal.MaterialExpressionVectorParameter, -400, 0, parameter_name="Color", default_value=unreal.LinearColor(0, 0, 0, 1))
	mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	side = expr(m, unreal.MaterialExpressionTwoSidedSign, -600, 150)
	back = expr(m, unreal.MaterialExpressionOneMinus, -400, 150)
	connect(side, "", back, "")
	mel.connect_material_property(back, "", unreal.MaterialProperty.MP_OPACITY_MASK)
	nrm = expr(m, unreal.MaterialExpressionVertexNormalWS, -1100, 400)
	wp = expr(m, unreal.MaterialExpressionWorldPosition, -1300, 600)
	cam = expr(m, unreal.MaterialExpressionCameraPositionWS, -1300, 700)
	dist = expr(m, unreal.MaterialExpressionDistance, -1100, 650)
	connect(wp, "", dist, "A")
	connect(cam, "", dist, "B")
	thick = expr(m, unreal.MaterialExpressionScalarParameter, -1100, 800, parameter_name="Thickness", default_value=1.2)
	px = expr(m, unreal.MaterialExpressionScalarParameter, -1100, 900, parameter_name="WidthPerCm", default_value=0.002)
	off = expr(m, unreal.MaterialExpressionCustom, -700, 600, code="return normalize(N) * max(Thick, PerCm * D);",
		output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
	inputs = []
	for n in ("N", "D", "Thick", "PerCm"):
		ci = unreal.CustomInput()
		ci.set_editor_property("input_name", n)
		inputs.append(ci)
	off.set_editor_property("inputs", inputs)
	connect(nrm, "", off, "N")
	connect(dist, "", off, "D")
	connect(thick, "", off, "Thick")
	connect(px, "", off, "PerCm")
	mel.connect_material_property(off, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
	mel.recompile_material(m)
	return m


def import_task(filename, dest, pipeline=None):
	t = unreal.AssetImportTask()
	if pipeline is not None:
		t.set_editor_property("options", pipeline)
	t.set_editor_property("filename", filename)
	t.set_editor_property("destination_path", dest)
	t.set_editor_property("automated", True)
	t.set_editor_property("replace_existing", True)
	t.set_editor_property("save", False)
	asset_tools.import_asset_tasks([t])
	return list(t.get_editor_property("imported_object_paths") or [])


def import_model(name, skin_mat):
	folder = PREP if name in DERIVED else os.path.join(SRC, name)
	dest = DEST + "/" + name
	raw = dest + "/Raw"
	# Meshy exports 60 fps clips whose length isn't a whole number of frames at the default rate: sample at 60 fps
	# and snap to the nearest frame.
	pipeline = unreal.InterchangeGenericAssetsPipeline()
	anim = pipeline.get_editor_property("animation_pipeline")
	for prop, value in (("frame_alignment", unreal.InterchangeFrameAlignment.SNAP_TO_CLOSEST), ("use30_hz_to_bake_bone_animation", False),
			("custom_bone_animation_sample_rate", 60)):
		try:
			anim.set_editor_property(prop, value)
		except Exception as exc:  # noqa: BLE001
			unreal.log_warning("[import_models] pipeline option %s: %r" % (prop, exc))
	paths = import_task(os.path.join(PREP, name + ".fbx"), raw, pipeline)
	log("%s: imported %s" % (name, ", ".join(sorted(paths))))
	# Keep the skinned mesh, its skeleton and physics asset, and the animations; drop materials/textures the FBX
	# brought along (our own material below replaces them).
	mesh = None
	for p in paths:
		package = p.split(".")[0]
		asset = eal.load_asset(package)
		if asset is None:
			continue
		short = package.split("/")[-1]
		if isinstance(asset, unreal.SkeletalMesh):
			eal.rename_asset(package, dest + "/SK_" + name)
		elif isinstance(asset, unreal.Skeleton):
			eal.rename_asset(package, dest + "/SKEL_" + name)
		elif isinstance(asset, unreal.PhysicsAsset):
			eal.rename_asset(package, dest + "/PHYS_" + name)
		elif isinstance(asset, unreal.AnimSequence):
			# meshy_prep names the clips Run / Walk / Attack ("...|Attack" or "<Name>_Attack"); a file with one
			# clip comes in as "<Name>_Anim" (Meshy's only clip then is Running).
			clip = short.split("|")[-1] if "|" in short else short
			clip = "".join(ch for ch in clip.split("_")[-1] if ch.isalnum()) or "Clip"
			if clip == "Anim":
				clip = "Run"
			eal.rename_asset(package, dest + "/A_" + name + "_" + clip)
	mesh = eal.load_asset(dest + "/SK_" + name)
	if eal.does_directory_exist(raw):
		eal.delete_directory(raw)

	textures = {}
	for tname, normal in (("T_" + name, False), ("T_" + name + "_N", True)):
		f = os.path.join(folder, tname + ".png")
		if not os.path.exists(f):
			continue
		import_task(f, dest)
		tex = eal.load_asset(dest + "/" + tname)
		tex.set_editor_property("max_texture_size", TEX_MAX_BY_MODEL.get(name, TEX_MAX))
		if normal:
			tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
			tex.set_editor_property("srgb", False)
		textures[normal] = tex
	if name in DERIVED:
		base = DERIVED[name]
		textures[True] = eal.load_asset("%s/%s/T_%s_N" % (DEST, base, base))
	mi = new_asset("MI_" + name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
	mel.set_material_instance_parent(mi, skin_mat)
	if False in textures:
		mel.set_material_instance_texture_parameter_value(mi, "Tex", textures[False])
	if True in textures:
		mel.set_material_instance_texture_parameter_value(mi, "Normal", textures[True])
	mel.set_material_instance_scalar_parameter_value(mi, "Glow", 0.28 if name == "Anaconda" else 0.25)
	if name == "Anaconda":
		# Reptilian scale sheen (less chalky than the default 0.8 roughness).
		mel.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.42)

	if isinstance(mesh, unreal.SkeletalMesh):
		mats = [unreal.SkeletalMaterial(material_interface=mi, material_slot_name=sm.get_editor_property("material_slot_name"))
			for sm in mesh.get_editor_property("materials")]
		mesh.set_editor_property("materials", mats)
		# Simpler versions far away (the phone draws many enemies at once).
		try:
			sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
			sub.regenerate_lod(mesh, 3, True, False)
		except Exception as exc:  # noqa: BLE001 - LODs are nice to have
			unreal.log_warning("[import_models] LODs for %s: %r" % (name, exc))
		b = mesh.get_bounds()
		log("%s: mesh bounds origin %s extent %s" % (name, b.origin, b.box_extent))
		skel = mesh.get_editor_property("skeleton")
		log("%s: skeleton %s" % (name, skel.get_path_name() if skel else None))
	else:
		unreal.log_error("[import_models] no skeletal mesh in " + name)
	for a in eal.list_assets(dest, recursive=True, include_folder=False):
		log("  asset " + a)


def main():
	# MODELS="Shadow" (env): (re)import only those models, keeping the others and the shared materials.
	only = [n for n in os.environ.get("MODELS", "").split() if n]
	if only and eal.does_asset_exist(DEST + "/M_SkinTex"):
		skin = eal.load_asset(DEST + "/M_SkinTex")
		for name in only:
			if eal.does_directory_exist(DEST + "/" + name):
				eal.delete_directory(DEST + "/" + name)
	else:
		only = []
		if eal.does_directory_exist(DEST):
			eal.delete_directory(DEST)
		skin = material_skin_tex()
		material_skin_outline()
	for name in sorted(os.listdir(SRC)) + sorted(DERIVED):  # (derived ones after what they are made from)
		if (not only or name in only) and os.path.isfile(os.path.join(PREP, name + ".fbx")):
			import_model(name, skin)
	for folder in ([DEST + "/" + n for n in only] if only else [DEST]):
		eal.save_directory(folder, only_if_is_dirty=False, recursive=True)
	log("DONE")


try:
	main()
except Exception as exc:  # noqa: BLE001 - report and still quit the headless editor
	unreal.log_error("[import_models] FAILED: %r" % exc)
	raise
finally:
	unreal.SystemLibrary.quit_editor()
