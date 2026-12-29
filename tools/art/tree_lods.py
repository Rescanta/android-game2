"""Blender (headless): simpler versions of the trees for further away that keep EVERY leaf and only simplify the bark (Unreal's own
reduction threw leaves away: a tree changed its looks while one walked, and once more when it became a picture).
  blender -b --factory-startup -P tree_lods.py -- OUT_DIR TREE.gltf...     -> OUT_DIR/<name>_LOD1.glb, _LOD2.glb
"""
import os
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
os.makedirs(args[0], exist_ok=True)
for path in args[1:]:
	name = os.path.splitext(os.path.basename(path))[0]
	counts = []
	for lod, keep in ((1, 0.35), (2, 0.1)):
		bpy.ops.wm.read_factory_settings(use_empty=True)
		bpy.ops.import_scene.gltf(filepath=path)
		ob = next(o for o in bpy.context.scene.objects if o.type == "MESH")
		bpy.context.view_layer.objects.active = ob
		ob.select_set(True)
		mats = [m.name for m in ob.data.materials]
		bpy.ops.object.mode_set(mode="EDIT")
		bpy.ops.mesh.select_all(action="SELECT")
		bpy.ops.mesh.separate(type="MATERIAL")
		bpy.ops.object.mode_set(mode="OBJECT")
		parts = [o for o in bpy.context.scene.objects if o.type == "MESH"]
		for o in parts:
			if any(s.material and s.material.name.startswith("Bark") for s in o.material_slots):
				bpy.context.view_layer.objects.active = o
				mod = o.modifiers.new("D", "DECIMATE")
				mod.ratio = keep
				bpy.ops.object.modifier_apply(modifier="D")
				bark = o
		for o in parts:
			o.select_set(True)
		bpy.context.view_layer.objects.active = bark
		bpy.ops.object.join()
		assert bark.data.materials[0].name.startswith("Bark"), mats
		counts.append(sum(len(p.vertices) - 2 for p in bark.data.polygons))
		bark.name = bark.data.name = "%s_LOD%d" % (name, lod)
		bpy.ops.export_scene.gltf(filepath=os.path.join(args[0], "%s_LOD%d.glb" % (name, lod)), export_format="GLB", use_selection=True)
	print("[tree_lods] %s: %s triangles" % (name, counts))
