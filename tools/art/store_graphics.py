#!/usr/bin/env python3
"""Google Play pictures into store/: icon.png (512x512), banner_giant.png + banner.png (1024x500, no alpha; the giant, or the
logo + the fire breather) and screenshots/ (1920x1080). Made from
  KEEP=1 tools/trailer.sh; KEEP=1 FRAMES=14 tools/trailer.sh banner banner_wide     (frames of the scenes the game plays by itself)
  SHOTS_W=1920 SHOTS_H=1080 tools/shots.sh -storebuild -shots=84b                   (and SHOTS_MAP="/Game/Maps/Lake?Castle" ... -shots=75)
copied together to Saved/StoreFrames."""
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_logo import add_white_outline, remove_white_bg

ROOT = Path(__file__).resolve().parents[2]
SHOTS, OUT = ROOT / "Saved/StoreFrames", ROOT / "store"
# name of the file, picture
SCREENS = [("giant", "banner/f_00012"), ("fire_breather", "75_castle_fire_breather"), ("spears", "spears/f_00159"), ("lake_castle", "84b_lake_castle_front"),
	("night", "night/f_00071"), ("castle_defence", "castle/f_00071"), ("ruins", "ruins/f_00071"), ("walking_hut", "hut/f_00005")]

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

shot("banner_wide/f_00012").resize((1024, 500), Image.LANCZOS).save(OUT / "banner_giant.png", optimize=True)
fire = shot("75_castle_fire_breather")
banner = ImageEnhance.Color(fire.crop((130, 20, 1830, 850)).resize((1024, 500), Image.LANCZOS)).enhance(1.1)
paste_logo(banner, 430, 700, 330)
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

for old in (OUT / "screenshots").glob("*.jpg"):
	old.unlink()
for i, (name, n) in enumerate(SCREENS, 1):
	im = shot(n)
	assert im.size == (1920, 1080), n
	im.save(OUT / "screenshots" / f"{i}_{name}.jpg", quality=92)
