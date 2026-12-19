"""Headless editor import of the background music (tools/build-music.sh): SourceArt/Generated/Music/*.wav ->
/Game/Audio/<name> (USoundWave, loaded by name in C++, so /Game/Audio is in DirectoriesToAlwaysCook)."""
import os
import unreal

SRC = os.path.join(unreal.Paths.project_dir(), "SourceArt", "Generated", "Music")
DEST = "/Game/Audio"

tasks = []
for f in sorted(os.listdir(SRC)):
	if not f.endswith(".wav"):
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
	unreal.log("[import_music] %s -> %s" % (os.path.basename(t.filename), paths))
	for p in paths:
		wave = unreal.load_asset(p)
		if isinstance(wave, unreal.SoundWave):
			wave.set_editor_property("looping", True)
			unreal.EditorAssetLibrary.save_loaded_asset(wave)
unreal.log("[import_music] DONE")
unreal.SystemLibrary.quit_editor()
