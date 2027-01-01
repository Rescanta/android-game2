"""The tutorial's shooting target: a flat wooden board sawn out in the shape of the spear creature, with its picture on the front
(tools/build-tutorial-target.sh).
  blender -b --factory-startup -P tutorial_target.py -- RAW.png    the creature from the front (SourceArt/Meshy/Swampling), spear in hand
  python3 tutorial_target.py RAW.png OUT.png                       board margin, saw cut, rings -> OUT.png (512 x 1024, alpha = the board)
The picture covers WIDTH x HEIGHT metres, its bottom edge is the ground (the same numbers in Enemy/TargetEnemy.h)."""
import os
import sys

WIDTH, HEIGHT = 1.65, 2.2
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def render(out):
	import math
	import bpy
	from mathutils import Matrix, Vector
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.ops.import_scene.fbx(filepath=os.path.join(ROOT, "SourceArt", "Meshy", "Swampling", "Swampling.fbx"))
	arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
	arm.animation_data_clear()
	for b in arm.pose.bones:
		b.matrix_basis = Matrix()
	bpy.context.view_layer.update()

	def swing(name, degrees):
		"""Turns a bone round its head, as seen from the front (+ = clockwise)."""
		b = arm.pose.bones["mixamorig:" + name]
		at = b.matrix.translation.copy()
		b.matrix = Matrix.Translation(at) @ Matrix.Rotation(math.radians(degrees), 4, arm.matrix_world.inverted().to_3x3() @ Vector((0, 1, 0))) @ Matrix.Translation(-at) @ b.matrix
		bpy.context.view_layer.update()

	swing("LeftArm", 16)
	swing("LeftForeArm", 6)
	swing("RightArm", 12)
	swing("RightForeArm", 118)
	hand = arm.matrix_world @ arm.pose.bones["mixamorig:RightHandMiddle1"].head

	def solid(name, colour):
		m = bpy.data.materials.new(name)
		m.use_nodes = True
		m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*colour, 1)
		m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.8
		return m
	bpy.ops.mesh.primitive_cylinder_add(radius=0.022, depth=1.62, location=(hand.x, hand.y - 0.05, 0.86))
	bpy.context.object.data.materials.append(solid("shaft", (0.28, 0.13, 0.04)))
	bpy.ops.mesh.primitive_cone_add(radius1=0.055, radius2=0.0, depth=0.26, vertices=4, location=(hand.x, hand.y - 0.05, 1.80))
	bpy.context.object.data.materials.append(solid("tip", (0.5, 0.52, 0.55)))

	scene = bpy.context.scene
	cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
	cam.data.type = "ORTHO"
	cam.data.ortho_scale = HEIGHT
	cam.location = (0, -5, HEIGHT / 2 - 0.06)
	cam.rotation_euler = (math.pi / 2, 0, 0)
	scene.collection.objects.link(cam)
	scene.camera = cam
	for at, power in (((-2.5, -4, 4), 260), ((3, -4, 2), 130), ((0, -4, 0.5), 60)):
		light = bpy.data.objects.new("light", bpy.data.lights.new("light", "AREA"))
		light.data.energy, light.data.size = power, 3
		light.location = at
		light.rotation_euler = (Vector((0, 0, 1)) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
		scene.collection.objects.link(light)
	scene.render.engine = "CYCLES"
	scene.cycles.samples = 48
	scene.cycles.device = "CPU"
	scene.render.film_transparent = True
	scene.render.resolution_x, scene.render.resolution_y = 1536, 2048
	scene.view_settings.view_transform = "Standard"
	scene.render.image_settings.color_mode = "RGBA"
	scene.render.filepath = out
	bpy.ops.render.render(write_still=True)
	print("[tutorial_target] RENDERED")


def paint(raw, out):
	import numpy as np
	from PIL import Image, ImageDraw, ImageFilter
	pic = Image.open(raw).convert("RGBA")
	w, h = pic.size
	alpha = np.asarray(pic)[..., 3] > 127
	solid = Image.fromarray((alpha * 255).astype("uint8"))
	# The saw goes round it at a distance, in smooth curves.
	board = solid.resize((w // 4, h // 4)).filter(ImageFilter.MaxFilter(19)).filter(ImageFilter.GaussianBlur(5)).point(lambda v: 255 if v > 110 else 0)
	board = board.resize((w, h), Image.BICUBIC).filter(ImageFilter.GaussianBlur(3)).point(lambda v: 255 if v > 127 else 0)
	inner = board.filter(ImageFilter.MinFilter(13))
	# Pale wood with its grain.
	rng = np.random.default_rng(7)
	x = np.arange(w)[None, :] + 26 * np.sin(np.arange(h)[:, None] / 210.0) + 9 * np.sin(np.arange(h)[:, None] / 47.0)
	lines = np.interp(x.ravel() % w, np.arange(w), np.convolve(rng.normal(size=w + 12), np.ones(13) / 13, "valid")[:w]).reshape(h, w)
	wood = np.array([226, 190, 136])[None, None] * (1 + 0.28 * lines[..., None])
	img = Image.fromarray(np.clip(wood, 0, 255).astype("uint8")).convert("RGB")
	edge = Image.new("RGB", (w, h), (96, 62, 30))
	img = Image.composite(img, edge, inner)
	img.paste(pic.convert("RGB"), (0, 0), pic.getchannel("A"))
	# Rings like on a target: on the chest, and small ones on the forehead.
	rings = Image.new("RGBA", (w, h))
	d = ImageDraw.Draw(rings)
	for (cx, cy), r in (((0.5, 0.475), 128), ((0.5, 0.15), 58)):
		for i, k in enumerate((1.0, 0.72, 0.44, 0.18)):
			colour = (214, 24, 18, 205) if i % 2 == 0 else (250, 246, 236, 205)
			if i == 3:
				colour = (214, 24, 18, 235)
			rr = r * k
			d.ellipse((cx * w - rr, cy * h - rr, cx * w + rr, cy * h + rr), fill=colour)
	rings.putalpha(Image.fromarray(np.minimum(np.asarray(rings)[..., 3], np.asarray(board))))
	img = Image.alpha_composite(img.convert("RGBA"), rings)
	img.putalpha(board)
	img.resize((512, 1024), Image.LANCZOS).save(out)
	print("[tutorial_target] DONE")


if "--" in sys.argv:
	render(os.path.abspath(sys.argv[sys.argv.index("--") + 1]))
elif __name__ == "__main__":
	paint(sys.argv[1], sys.argv[2])
