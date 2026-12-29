"""Blender (headless): render the spear creature (the user's Meshy "Swampling" model) as a flat
picture for far away: two frames of its running clip side by side, front view, transparent background.
  blender -b --factory-startup -P creature_sprite.py -- MODEL.fbx TEXTURE.png OUT.png SIZE
Each frame is a square SIZE x SIZE; the creature's height fills 1/1.02 of it, feet at the bottom edge.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

src, tex_path, out, size = sys.argv[sys.argv.index("--") + 1:][:4]
size = int(size)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
scene = bpy.context.scene
arm = next(o for o in scene.objects if o.type == "ARMATURE")
meshes = [o for o in scene.objects if o.type == "MESH"]

# Its own texture (the FBX doesn't carry it).
mat = bpy.data.materials.new("Skin")
mat.use_nodes = True
nt = mat.node_tree
bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
img = nt.nodes.new("ShaderNodeTexImage")
img.image = bpy.data.images.load(tex_path)
nt.links.new(img.outputs["Color"], bsdf.inputs["Base Color"])
bsdf.inputs["Roughness"].default_value = 0.8
for m in meshes:
	m.data.materials.clear()
	m.data.materials.append(mat)


def bone(name):
	return next((b for b in arm.pose.bones if b.name == name or b.name.endswith(":" + name)), None)


# Grimwing (the old spear creature model): no wings (like the game, which scaled the wing roots to nothing).
for name in ("Bone_026", "Bone_029"):
	b = bone(name)
	if b:
		# A constraint, so the running clip's own keys can't grow them back.
		c = b.constraints.new("LIMIT_SCALE")
		for ax in "xyz":
			setattr(c, "use_max_" + ax, True)
			setattr(c, "max_" + ax, 0.01)
		c.owner_space = "LOCAL"

# Its running clip ("...|Running|..."), else whatever the FBX left on the armature.
action = next((a for a in bpy.data.actions if "|Running|" in a.name), None)
if action is not None:
	arm.animation_data_create()
	arm.animation_data.action = action
	if hasattr(arm.animation_data, "action_suitable_slots") and arm.animation_data.action_suitable_slots:
		arm.animation_data.action_slot = arm.animation_data.action_suitable_slots[0]
else:
	action = arm.animation_data.action if arm.animation_data else None
start, end = (action.frame_range if action else (1, 1))
frames = [start + (end - start) * 0.25, start + (end - start) * 0.75]

cam_data = bpy.data.cameras.new("Cam")
cam_data.type = "ORTHO"
cam = bpy.data.objects.new("Cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam
sun_data = bpy.data.lights.new("Sun", "SUN")
sun_data.energy = 4.0
sun = bpy.data.objects.new("Sun", sun_data)
scene.collection.objects.link(sun)
world = bpy.data.worlds.new("W")
scene.world = world
world.color = (0.5, 0.55, 0.62)
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 24
scene.cycles.use_denoising = False
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = size
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.view_settings.view_transform = "Standard"

parts = []
for n, f in enumerate(frames):
	scene.frame_set(int(round(f)))
	dg = bpy.context.evaluated_depsgraph_get()
	pts = []
	for m in meshes:
		ev = m.evaluated_get(dg)
		me = ev.to_mesh()
		pts += [ev.matrix_world @ v.co for v in me.vertices]
		ev.to_mesh_clear()
	lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
	hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
	height = hi.z - lo.z
	# Front: the way the toes point.
	def head(name):
		b = bone(name)  # rest pose: the stride doesn't turn the front
		return arm.matrix_world @ b.bone.head_local if b else Vector()
	fwd = (head("LeftToeBase") - head("LeftFoot")) + (head("RightToeBase") - head("RightFoot"))
	fwd.z = 0
	fwd = fwd.normalized() if fwd.length > 1e-6 else Vector((0, -1, 0))
	c = (lo + hi) / 2
	extent = height * 1.02
	cam_data.ortho_scale = extent
	cam.location = Vector((c.x, c.y, lo.z + extent / 2)) + fwd * (height * 20)
	cam_data.clip_end = height * 60
	cam.rotation_euler = (-fwd).to_track_quat("-Z", "Y").to_euler()
	sun.rotation_euler = ((-fwd).to_track_quat("-Z", "Y") @ Vector((0, 0, 1))).to_track_quat("Z", "Y").to_euler()
	sun.rotation_euler = cam.rotation_euler.copy()
	sun.rotation_euler.x -= math.radians(35)
	path = out + ".frame%d.png" % n
	scene.render.filepath = path
	bpy.ops.render.render(write_still=True)
	parts.append(path)
	print("[creature_sprite] frame %d (clip frame %.0f): %.2f tall, forward %s" % (n, f, height, tuple(round(x, 2) for x in fwd)))

# Side by side (Blender's image API: copy pixels).
w = size
sheet = bpy.data.images.new("Sheet", w * 2, w, alpha=True)
px = [0.0] * (w * 2 * w * 4)
for n, p in enumerate(parts):
	im = bpy.data.images.load(p)
	src_px = list(im.pixels)
	for y in range(w):
		row = src_px[y * w * 4:(y + 1) * w * 4]
		px[(y * w * 2 + n * w) * 4:(y * w * 2 + n * w + w) * 4] = row
# Darker skin, the eyes stay white: at 30-60 pixels tall pale eyes on pale skin can't be told apart.
for i in range(len(px)):
	if i % 4 != 3:
		px[i] = px[i] ** 1.9
sheet.pixels = px
sheet.filepath_raw = out
sheet.file_format = "PNG"
sheet.save()
for p in parts:
	os.remove(p)
print("[creature_sprite] wrote " + out)
