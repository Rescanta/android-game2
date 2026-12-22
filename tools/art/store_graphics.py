#!/usr/bin/env python3
"""Google Play pictures into store/: icon.png (512x512), banner.png (1024x500, no alpha) and screenshots/ (1920x1080).
  SHOTS_W=1920 SHOTS_H=1080 tools/shots.sh -storebuild ...   (offscreen pictures of the game, copied to one folder)
  tools/art/store_graphics.py FOLDER_WITH_SHOTS"""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_logo import add_white_outline, remove_white_bg

ROOT = Path(__file__).resolve().parents[2]
SHOTS, OUT = Path(sys.argv[1]), ROOT / "store"
SCREENS = ["15_tracers", "10d4_giant_club_lands", "59_castle_hud", "10k_brute", "51_castle_keep", "73_ruins_hud",
	"03g_hut_walking", "63_castle_gate_giant"]

logo = Image.open(ROOT / "SourceArt/MapPreviews/T_GameLogo.png").convert("RGBA")
logo = logo.crop(logo.getchannel("A").getbbox())

def shot(name):
	return Image.open(SHOTS / f"{name}.png").convert("RGB")

def cover(im, w, h, cx=0.5, cy=0.5):
	"""im scaled to fill w x h, cropped around (cx, cy)."""
	k = max(w / im.width, h / im.height)
	im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
	x, y = round((im.width - w) * cx), round((im.height - h) * cy)
	return im.crop((x, y, x + w, y + h))

def paste_logo(im, width, cx, cy):
	l = logo.resize((width, round(logo.height * width / logo.width)), Image.LANCZOS)
	x, y = round(cx - l.width / 2), round(cy - l.height / 2)
	glow = Image.new("RGBA", im.size, (255, 255, 255, 0))
	glow.paste(Image.new("RGBA", l.size, (255, 255, 255, 255)), (x, y), l.getchannel("A"))
	a = glow.getchannel("A").filter(ImageFilter.GaussianBlur(9)).point(lambda v: min(255, int(v * 1.6)))
	im.paste(Image.new("RGB", im.size, (255, 255, 255)), (0, 0), a)
	im.paste(l, (x, y), l)

banner = ImageEnhance.Color(cover(shot("10d4_giant_club_lands"), 1024, 500, 0.5, 0.75)).enhance(1.1)
paste_logo(banner, 470, 300, 240)
banner.save(OUT / "banner.png", optimize=True)

# The icon: the same face as the launcher icon on the phone, big, on a warm red.
icon = Image.new("RGB", (512, 512))
for y in range(512):
	for x in range(512):
		d = min(1.0, ((x - 256) ** 2 + (y - 230) ** 2) ** 0.5 / 360)
		icon.putpixel((x, y), (round(250 - 120 * d), round(176 - 150 * d), round(66 - 46 * d)))
face = remove_white_bg(Image.open(ROOT / "SourceArt/Reference/logo_head.jpg").convert("RGB"))
solid = face.getchannel("A").point(lambda v: 128 if v > 40 else 0)
ImageDraw.floodfill(solid, (solid.width // 2, solid.height // 2), 255)  # only the head, no specks
face.putalpha(ImageChops.multiply(face.getchannel("A"), solid.point(lambda v: 255 if v == 255 else 0)))
face = face.crop(face.getbbox())
room = Image.new("RGBA", (face.width + 40, face.height + 20), (0, 0, 0, 0))
room.paste(face, (20, 20))  # room for the outline at the sides and the top
face = add_white_outline(room, 8)
face = face.resize((round(face.width * 470 / max(face.size)), round(face.height * 470 / max(face.size))), Image.LANCZOS)
icon.paste(face, ((512 - face.width) // 2, 512 - face.height), face)
icon.convert("RGBA").save(OUT / "icon.png", optimize=True)

for i, n in enumerate(SCREENS, 1):
	im = shot(n)
	assert im.size == (1920, 1080), n
	im.save(OUT / "screenshots" / f"{i}_{n.split('_', 1)[1]}.jpg", quality=92)
