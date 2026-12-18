"""Downloaded trees: Quaternius "Stylized Nature MegaKit" (CC0, see SourceArt/ThirdParty/README.md).

Reads the original .glb files in SourceArt/ThirdParty/quaternius/ and writes, for the game, a lighter version:
- Meshes/SM_QT_<name>.gltf: the tree as ONE mesh with two material slots (0 = bark, 1 = leaves); only positions,
  normals and UVs (vertex colours dropped). LODs (fewer triangles far away) are added on import (build_content.py).
- Textures/T_QT_*.png: bark and leaf textures shrunk from 1024 to 512 px, no normal maps (lower quality, a quarter
  of the memory). The red "twisted tree" leaves are turned grey so the material can tint them (blossom, green).

Run by gen_art.py (system Python, numpy + Pillow).
"""
import base64
import io
import json
import os
import struct

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SRC = os.path.join(ROOT, "SourceArt", "ThirdParty", "quaternius")
OUT = os.path.join(ROOT, "SourceArt", "Generated")
TEX_SIZE = 512

# Image name in the .glb -> texture written for the game.
TEXTURES = {
	"Bark_NormalTree.png": "T_QT_Bark",
	"Bark_TwistedTree.png": "T_QT_BarkTwisted",
	"Leaves_NormalTree_C.png": "T_QT_Leaves",
	"Leaf_Pine_C.png": "T_QT_Pine",
	"Leaves_TwistedTree_C.png": "T_QT_LeavesTwisted",
}

COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
DTYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}


def read_glb(path):
	data = open(path, "rb").read()
	assert data[:4] == b"glTF", path
	json_len = struct.unpack("<I", data[12:16])[0]
	gltf = json.loads(data[20:20 + json_len])
	bin_start = 20 + json_len + 8
	return gltf, data[bin_start:]


def accessor(gltf, blob, index):
	a = gltf["accessors"][index]
	view = gltf["bufferViews"][a["bufferView"]]
	n = COMPONENTS[a["type"]]
	dtype = np.dtype(DTYPES[a["componentType"]])
	start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
	stride = view.get("byteStride", 0) or n * dtype.itemsize
	raw = np.frombuffer(blob, np.uint8, count=stride * (a["count"] - 1) + n * dtype.itemsize, offset=start)
	rows = np.lib.stride_tricks.as_strided(raw, shape=(a["count"], n * dtype.itemsize), strides=(stride, 1))
	return np.ascontiguousarray(rows).view(dtype).reshape(a["count"], n)


def image_bytes(gltf, blob, image):
	view = gltf["bufferViews"][image["bufferView"]]
	start = view.get("byteOffset", 0)
	return blob[start:start + view["byteLength"]]


def write_texture(name, raw):
	img = Image.open(io.BytesIO(raw)).convert("RGBA").resize((TEX_SIZE, TEX_SIZE), Image.LANCZOS)
	if name == "T_QT_LeavesTwisted":
		# Red -> light grey (keeps the shading), tinted per tree by the material.
		a = np.asarray(img, np.float32) / 255.0
		lum = a[..., :3].max(axis=2, keepdims=True)
		lum = lum / max(float(np.percentile(lum[a[..., 3] > 0.5], 90)), 1e-3) * 0.9
		a[..., :3] = np.clip(lum, 0, 1)
		img = Image.fromarray((a * 255).astype(np.uint8), "RGBA")
	if name.startswith("T_QT_Bark"):
		img = img.convert("RGB")
	img.save(os.path.join(OUT, "Textures", name + ".png"))


def write_mesh(name, parts):
	"""parts: [(positions, normals, uvs, indices)] in slot order (0 bark, 1 leaves); glTF Y-up metres as read."""
	blob = b""
	views, accessors, prims = [], [], []

	def add(arr, kind, with_minmax=False, target=None):
		nonlocal blob
		while len(blob) % 4:
			blob += b"\0"
		data = arr.tobytes()
		view = {"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)}
		if target:
			view["target"] = target
		views.append(view)
		blob += data
		acc = {"bufferView": len(views) - 1, "count": int(arr.shape[0]),
			"componentType": 5125 if arr.dtype == np.uint32 else 5126, "type": kind}
		if with_minmax:
			acc["min"] = arr.min(0).tolist()
			acc["max"] = arr.max(0).tolist()
		accessors.append(acc)
		return len(accessors) - 1

	for slot, (pos, nrm, uv, ind) in enumerate(parts):
		p = add(pos.astype(np.float32), "VEC3", True, 34962)
		n = add(nrm.astype(np.float32), "VEC3", False, 34962)
		t = add(uv.astype(np.float32), "VEC2", False, 34962)
		i = add(ind.astype(np.uint32).reshape(-1), "SCALAR", False, 34963)
		prims.append({"attributes": {"POSITION": p, "NORMAL": n, "TEXCOORD_0": t}, "indices": i, "material": slot})
	gltf = {
		"asset": {"version": "2.0", "generator": "android-game2 thirdparty_trees.py (Quaternius Stylized Nature MegaKit, CC0)"},
		"scene": 0, "scenes": [{"nodes": [0]}],
		"nodes": [{"mesh": 0, "name": name}],
		"materials": [{"name": "Bark"}, {"name": "Leaves"}],
		"meshes": [{"name": name, "primitives": prims}],
		"buffers": [{"byteLength": len(blob), "uri": "data:application/octet-stream;base64," + base64.b64encode(blob).decode()}],
		"bufferViews": views,
		"accessors": accessors,
	}
	with open(os.path.join(OUT, "Meshes", name + ".gltf"), "w") as f:
		json.dump(gltf, f)


def main():
	if not os.path.isdir(SRC):
		print("thirdparty_trees: no", SRC)
		return 0
	os.makedirs(os.path.join(OUT, "Meshes"), exist_ok=True)
	os.makedirs(os.path.join(OUT, "Textures"), exist_ok=True)
	written = set()
	count = 0
	for fname in sorted(os.listdir(SRC)):
		if not fname.endswith(".glb"):
			continue
		gltf, blob = read_glb(os.path.join(SRC, fname))
		for image in gltf.get("images", []):
			tex = TEXTURES.get(image.get("name"))
			if tex and tex not in written:
				write_texture(tex, image_bytes(gltf, blob, image))
				written.add(tex)
		bark, leaves = [], []
		for mesh in gltf["meshes"]:
			for prim in mesh["primitives"]:
				pos = accessor(gltf, blob, prim["attributes"]["POSITION"])
				nrm = accessor(gltf, blob, prim["attributes"]["NORMAL"])
				uv = accessor(gltf, blob, prim["attributes"]["TEXCOORD_0"])
				ind = accessor(gltf, blob, prim["indices"]).reshape(-1)
				mat = gltf["materials"][prim.get("material", 0)]["name"]
				(leaves if "Lea" in mat else bark).append((pos, nrm, uv, ind))

		def merge(parts):
			pos, nrm, uv, ind, base = [], [], [], [], 0
			for p, n, t, i in parts:
				pos.append(p)
				nrm.append(n)
				uv.append(t)
				ind.append(i + base)
				base += len(p)
			return np.concatenate(pos), np.concatenate(nrm), np.concatenate(uv), np.concatenate(ind)

		name = "SM_QT_" + os.path.splitext(fname)[0]
		write_mesh(name, [merge(bark), merge(leaves)])
		tris = sum(len(p[3]) for p in bark + leaves) // 3
		print("  %-24s %5d tris" % (name, tris))
		count += 1
	print("thirdparty_trees: %d trees, textures %s" % (count, sorted(written)))
	return count


if __name__ == "__main__":
	main()
