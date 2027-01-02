#!/usr/bin/env python3
"""Cuts the scenes of `tools/trailer.sh all` into the store video (the user's storyboard): five parts, each with its
caption, then the end card; the Lake's music all the way, every cut on its bars (150 beats a minute: 1.6 s a bar).
  tools/art/trailer.py MUSIC.wav   -> Saved/Videos/guns-and-monsters-trailer.mp4 (1920x1080, 60 fps)
MUSIC: tools/art/gen_music.py OUT_DIR S_Music_Lake"""
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
IN, OUT = ROOT / "Saved/Videos/trailer", ROOT / "Saved/Videos/guns-and-monsters-trailer.mp4"
FONT = "/usr/share/fonts/open-sans/OpenSans-ExtraBold.ttf"
FPS, BAR = 60, 1.6
# caption (its lines), then its scenes: name, first second, bars (never past the end of the recorded scene: 420 frames = 7 s)
PARTS = [
	(["SHOOT MONSTERS"], [("spears", 1.9, 2), ("flyers", 0.0, 2), ("giant", 1.6, 2)]),
	(["BUY WEAPONS"], [("shop", 0.3, 3)]),
	(["BUY WEAPONS"], [("rocket", 0.4, 2)]),
	(["SURVIVE WAVES", "OF ENEMIES"], [("waves", 0.5, 3)]),
	(["BEAT LABYRINTHS"], [("labyrinth", 0.2, 3)]),
	(["PLAY MULTIPLAYER"], [("multi", 0.3, 4)])]
END_BARS = 3
# Between the walking stick and the buttons on the right.
CAPTION = (890, 935, 92) # x, y, letter size
CAPTION_IN_SHOP = (345, 1000, 78) # (left of its BACK button)

tmp = Path(tempfile.mkdtemp())

def text(im, s, x, y, size, fill=(255, 255, 255)):
	ImageDraw.Draw(im).text((x, y), s, font=ImageFont.truetype(FONT, size), fill=fill, anchor="mm", stroke_width=max(3, size // 9), stroke_fill=(20, 15, 10))

def caption(n, lines, x, y, size):
	im = Image.new("RGBA", (1920, 1080), (0, 0, 0, 0))
	for i, s in enumerate(lines):
		text(im, s, x, y + (i - (len(lines) - 1) / 2) * size * 1.04, size, (255, 214, 60))
	im.save(tmp / f"caption{n}.png")
	return tmp / f"caption{n}.png"

def end_card():
	"""The fire breather, blurred, with the logo and where to get it (the user's words)."""
	bg = Image.open(ROOT / "store/screenshots/2_fire_breather.jpg").convert("RGB").resize((1920, 1080), Image.LANCZOS).filter(ImageFilter.GaussianBlur(10))
	bg = ImageEnhance.Brightness(bg).enhance(0.6)
	logo = Image.open(ROOT / "SourceArt/MapPreviews/T_GameLogo.png").convert("RGBA")
	logo = logo.crop(logo.getchannel("A").getbbox())
	k = min(1200 / logo.width, 680 / logo.height)
	logo = logo.resize((round(logo.width * k), round(logo.height * k)), Image.LANCZOS)
	bg.paste(logo, ((1920 - logo.width) // 2, 430 - logo.height // 2), logo)
	text(bg, "On Google Play soon (maybe)", 960, 900, 84)
	bg.save(tmp / "end.png")
	return tmp / "end.png"

def finger():
	"""Where a finger taps (shown in the shop: nothing else there tells)."""
	im = Image.new("RGBA", (480, 480), (0, 0, 0, 0))
	d = ImageDraw.Draw(im)
	d.ellipse((60, 60, 420, 420), fill=(255, 255, 255, 110), outline=(255, 255, 255, 255), width=24)
	im.resize((120, 120), Image.LANCZOS).save(tmp / "finger.png")
	return tmp / "finger.png"

inputs, graph, parts, total = [], [], [], 0.0

def add_input(*args):
	inputs.extend(map(str, args))
	return sum(1 for a in inputs if a == "-i") - 1

def still(path, seconds):
	return add_input("-loop", "1", "-framerate", FPS, "-t", f"{seconds:.3f}", "-i", path)

for n, (lines, scenes) in enumerate(PARTS):
	cuts = []
	for scene, start, bars in scenes:
		seconds = bars * BAR
		v = add_input("-ss", start, "-t", f"{seconds:.3f}", "-i", IN / f"{scene}.mp4")
		last = f"c{v}"
		graph.append(f"[{v}:v]setsar=1,fps={FPS},settb=AVTB,setpts=PTS-STARTPTS[{last}]")
		taps = IN / f"{scene}.taps"
		for line in taps.read_text().splitlines() if taps.exists() else []:
			frame, x, y = map(float, line.split())
			at = frame / FPS - start
			if -0.2 < at < seconds:
				f = still(finger(), seconds)
				graph.append(f"[{last}][{f}:v]overlay=x={x - 60:.0f}:y={y - 60:.0f}:enable='between(t,{at - 0.15:.3f},{at + 0.25:.3f})':shortest=1[t{f}]")
				last = f"t{f}"
		cuts.append(f"[{last}]")
	seconds = sum(b for _, _, b in scenes) * BAR
	c = still(caption(n, lines, *(CAPTION_IN_SHOP if scenes[0][0] == "shop" else CAPTION)), seconds)
	# The caption slides up from below, a short flash where a new part begins.
	graph.append(f"{''.join(cuts)}concat=n={len(cuts)}:v=1[j{n}];[j{n}][{c}:v]overlay=x=0:y='300*pow(max(0,1-t/0.25),2)':shortest=1,"
		f"fade=in:st=0:d=0.15:color={'black' if n == 0 else 'white'},format=yuv420p[p{n}]")
	parts.append(f"[p{n}]")
	total += seconds
e = still(end_card(), END_BARS * BAR)
graph.append(f"[{e}:v]setsar=1,settb=AVTB,fade=in:st=0:d=0.3:color=white,fade=out:st={END_BARS * BAR - 0.5:.3f}:d=0.5,format=yuv420p[end]")
total += END_BARS * BAR
graph.append(f"{''.join(parts)}[end]concat=n={len(parts) + 1}:v=1,fps={FPS}[v]")
music = add_input("-stream_loop", "1", "-i", sys.argv[1])
graph.append(f"[{music}:a]atrim=0:{total:.3f},afade=out:st={total - 2.5:.3f}:d=2.5,loudnorm=I=-15:TP=-1.5,aresample=48000[a]")
subprocess.run(["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(graph), "-map", "[v]", "-map", "[a]",
	"-c:v", "libopenh264", "-b:v", "24M", "-c:a", "aac", "-b:a", "192k", "-t", f"{total:.3f}", "-movflags", "+faststart", str(OUT)], check=True)
print(f"{total:.1f} s -> {OUT}")
