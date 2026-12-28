"""Blender helper: the far-away tree pictures (tree_views.py, tree_clumps.py) wear the same bark as the trees in the game:
the user's photo (T_QT_Bark, made by old_tree.py) x the tint of MI_QT_Bark (TINT, build_content.py uses it too)."""
import os

GEN = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Generated"))
TINT = (0.66, 0.58, 0.50)
RAW = False  # tree_views.py: pictures without colour management


def _tinted(path, name):
	import bpy
	import numpy as np
	img = bpy.data.images.load(path)
	a = np.array(img.pixels[:], dtype=np.float32).reshape(-1, 4)
	a[:, :3] *= np.array(TINT, np.float32) ** (1 / 2.2)  # the pixels are sRGB, the game's tint is linear
	out = bpy.data.images.new(name, img.size[0], img.size[1])
	if RAW:
		out.colorspace_settings.name = "Non-Color"
	out.pixels[:] = a.ravel().tolist()
	return out


def dress():
	"""Swap the bark picture of every downloaded tree in the file."""
	import bpy
	bark = None
	for mat in bpy.data.materials:
		for node in mat.node_tree.nodes if mat.use_nodes else ():
			if node.type == "TEX_IMAGE" and node.image and node.image.name.startswith("Bark_"):
				bark = bark or _tinted(os.path.join(GEN, "Textures", "T_QT_Bark.png"), "PhotoBark")
				node.image = bark


def dress_old_tree():
	"""SM_OldTree.gltf comes without pictures: give its two materials theirs."""
	import bpy
	tex = os.path.join(GEN, "OldTree", "Textures")
	for mat in bpy.data.materials:
		leaves = mat.name.startswith("Leaves")
		if not leaves and not mat.name.startswith("Bark"):
			continue
		mat.use_nodes = True
		nt = mat.node_tree
		bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
		bsdf.inputs["Metallic"].default_value = 0.0
		bsdf.inputs["Roughness"].default_value = 0.9
		node = nt.nodes.new("ShaderNodeTexImage")
		node.image = bpy.data.images.load(os.path.join(tex, "T_OldLeaves.png")) if leaves else _tinted(os.path.join(tex, "T_OldBark.png"), "OldBark")
		nt.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
		if leaves:
			nt.links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
