"""Headless editor import of the SURVIVAL map pictures (tools/build-previews.sh): SourceArt/MapPreviews/T_Map*.jpg ->
/Game/UI/T_Map* (UTexture2D shown on the map-choice cards, Game/SurvivalMaps.h; /Game/UI is in
DirectoriesToAlwaysCook because C++ loads them by name)."""
import os
import unreal

SRC = os.path.join(unreal.Paths.project_dir(), "SourceArt", "MapPreviews")
DEST = "/Game/UI"

tasks = []
for f in sorted(os.listdir(SRC)):
	if not f.lower().endswith((".jpg", ".png")):
		continue
	t = unreal.AssetImportTask()
	t.filename = os.path.join(SRC, f)
	t.destination_path = DEST
	t.destination_name = os.path.splitext(f)[0]
	t.replace_existing = True
	t.automated = True
	t.save = True
	tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for t in tasks:
	paths = list(t.imported_object_paths)
	unreal.log("[import_previews] %s -> %s" % (os.path.basename(t.filename), paths))
	for p in paths:
		tex = unreal.load_asset(p)
		if isinstance(tex, unreal.Texture2D):
			# A menu picture: UI group (no mips, never streamed out), sRGB colour.
			tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
			tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
			tex.set_editor_property("never_stream", True)
			unreal.EditorAssetLibrary.save_loaded_asset(tex)
unreal.log("[import_previews] DONE")
unreal.SystemLibrary.quit_editor()
