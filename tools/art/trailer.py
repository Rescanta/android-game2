#!/usr/bin/env python3
"""Cuts the scenes of tools/trailer.sh into the store video: title, scenes with captions, end card, the Lake's music.
  tools/art/trailer.py MUSIC.wav   -> Saved/Videos/guns-and-monsters-trailer.mp4 (1920x1080, 30 fps)
MUSIC: tools/art/gen_music.py OUT_DIR S_Music_Lake"""
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
IN, OUT = ROOT / "Saved/Videos/trailer", ROOT / "Saved/Videos/guns-and-monsters-trailer.mp4"
FONT = "/usr/share/fonts/open-sans/OpenSans-ExtraBold.ttf"
FADE = 0.3
# scene, first second, seconds, caption (never past the end of the recorded scene: 180 frames = 6 s, or the video stops there)
CUTS = [("spears", 1.0, 4.9, "MONSTERS ATTACK THE LAKE"), ("giant", 1.0, 5.0, "FIGHT GIANTS"), ("hut", 0.5, 4.0, "A HUT THAT WALKS"),
	("rocket", 0.5, 5.0, "BUY BIGGER WEAPONS"), ("night", 0.2, 5.0, "SURVIVE THE NIGHT"), ("boss", 0.0, 4.2, "BEAT THE BOSS"),
	("castle", 0.8, 5.0, "DEFEND THE CASTLE"), ("fire", 0.0, 4.0, "IT BREATHES FIRE"), ("ruins", 0.3, 5.0, "HOW LONG CAN YOU LAST?")]

tmp = Path(tempfile.mkdtemp())

def text(im, s, y, size, fill=(255, 255, 255)):
	f = ImageFont.truetype(FONT, size)
	d = ImageDraw.Draw(im)
	d.text((im.width / 2, y), s, font=f, fill=fill, anchor="mm", stroke_width=max(3, size // 12), stroke_fill=(20, 15, 10))

def card(name, lines):
	"""The fire breather, blurred, with the logo and some text."""
	bg = Image.open(ROOT / "store/screenshots/2_fire_breather.jpg").convert("RGB").filter(ImageFilter.GaussianBlur(10))
	bg = ImageEnhance.Brightness(bg).enhance(0.6)
	logo = Image.open(ROOT / "SourceArt/MapPreviews/T_GameLogo.png").convert("RGBA")
	logo = logo.crop(logo.getchannel("A").getbbox())
	k = min(1100 / logo.width, 680 / logo.height)
	logo = logo.resize((round(logo.width * k), round(logo.height * k)), Image.LANCZOS)
	bg.paste(logo, ((1920 - logo.width) // 2, 440 - logo.height // 2), logo)
	for s, y, size in lines:
		text(bg, s, y, size)
	bg.save(tmp / f"{name}.png")

card("title", [])
card("end", [("CAN YOU SURVIVE 12 MISSIONS?", 900, 76)])
inputs, graph, parts = [], [], []

def add(args, seconds, chain):
	i = sum(1 for a in inputs if a == "-i")
	inputs.extend(args)
	graph.append(chain.replace("IN", f"{i}:v") + f",fps=30,format=yuv420p,settb=AVTB,setpts=PTS-STARTPTS[v{len(parts)}]")
	parts.append(seconds)

still = lambda n, t: add(["-loop", "1", "-framerate", "30", "-t", str(t), "-i", str(tmp / f"{n}.png")], t, "[IN]scale=1920:1080,setsar=1")
still("title", 2.5)
for scene, start, seconds, caption in CUTS:
	im = Image.new("RGBA", (1920, 1080), (0, 0, 0, 0))
	text(im, caption, 960, 84)
	im.save(tmp / f"{scene}_text.png")
	i = sum(1 for a in inputs if a == "-i")
	inputs += ["-ss", str(start), "-t", str(seconds), "-i", str(IN / f"{scene}.mp4"), "-loop", "1", "-framerate", "30", "-t", str(seconds), "-i", str(tmp / f"{scene}_text.png")]
	graph.append(f"[{i + 1}:v]format=rgba,fade=in:st=0.3:d=0.25:alpha=1,fade=out:st=3.2:d=0.3:alpha=1[t{i}];"
		f"[{i}:v]setsar=1[s{i}];[s{i}][t{i}]overlay=shortest=1,fps=30,format=yuv420p,settb=AVTB,setpts=PTS-STARTPTS[v{len(parts)}]")
	parts.append(seconds)
still("end", 4.0)
last, at = "v0", parts[0]
for n in range(1, len(parts)):
	graph.append(f"[{last}][v{n}]xfade=transition=fade:duration={FADE}:offset={at - FADE:.3f}[x{n}]")
	last, at = f"x{n}", at + parts[n] - FADE
music = sum(1 for a in inputs if a == "-i")
graph.append(f"[{music}:a]atrim=0:{at:.3f},afade=in:d=0.3,afade=out:st={at - 2:.3f}:d=2,loudnorm=I=-15:TP=-1.5,aresample=48000[a]")
subprocess.run(["ffmpeg", "-v", "error", "-y", *inputs, "-stream_loop", "1", "-i", sys.argv[1], "-filter_complex", ";".join(graph), "-map", f"[{last}]", "-map", "[a]",
	"-c:v", "libopenh264", "-b:v", "16M", "-c:a", "aac", "-b:a", "192k", "-t", f"{at:.3f}", "-movflags", "+faststart", str(OUT)], check=True)
print(f"{at:.1f} s -> {OUT}")
