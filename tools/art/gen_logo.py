#!/usr/bin/env python3
"""
Generate the Guns 'n' Monsters game logo (item #14):
- 'Guns 'n' Monsters' in bold RED letters with a thin WHITE outline above the bruised goblin head
  (SourceArt/Reference/logo_head.jpg), overlapping the top ~10% of the head height.
- The game's red Blaster (stubby red handgun with dark frame, glowing bore, 3 top vents, angled red grip)
  from the LEFT pointing directly into and TOUCHING the left side of the head.
- Both the text AND the combined head + blaster picture have a crisp WHITE outline.

Outputs:
- SourceArt/MapPreviews/T_GameLogo.png  (1024x512 RGBA transparent -> imported into /Game/UI/T_GameLogo)
- Build/Android/res/drawable/icon.png (+ xhdpi/xxhdpi Android launcher icons)
"""
import os
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HEAD_PATH = os.path.join(ROOT, "SourceArt", "Reference", "logo_head.jpg")
OUT_UI = os.path.join(ROOT, "SourceArt", "MapPreviews", "T_GameLogo.png")
ANDROID_RES = os.path.join(ROOT, "Build", "Android", "res")


def remove_white_bg(img_rgb: Image.Image) -> Image.Image:
    """Flood-fill remove near-white background from the corners so the inner eye whites stay intact!"""
    arr = np.array(img_rgb.convert("RGBA"))
    h, w, _ = arr.shape
    r, g, b = arr[:, :, 0].astype(int), arr[:, :, 1].astype(int), arr[:, :, 2].astype(int)
    # Near-white mask
    is_white = (r > 235) & (g > 235) & (b > 235)
    # BFS from all 4 borders
    visited = np.zeros((h, w), dtype=bool)
    queue = []
    for x in range(w):
        if is_white[0, x]:
            visited[0, x] = True
            queue.append((0, x))
        if is_white[h - 1, x]:
            visited[h - 1, x] = True
            queue.append((h - 1, x))
    for y in range(h):
        if is_white[y, 0] and not visited[y, 0]:
            visited[y, 0] = True
            queue.append((y, 0))
        if is_white[y, w - 1] and not visited[y, w - 1]:
            visited[y, w - 1] = True
            queue.append((y, w - 1))

    head = 0
    while head < len(queue):
        cy, cx = queue[head]
        head += 1
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ny, nx = cy + dy, cx + dx
            if 0 <= ny < h and 0 <= nx < w and not visited[ny, nx] and is_white[ny, nx]:
                visited[ny, nx] = True
                queue.append((ny, nx))

    alpha = np.where(visited, 0, 255).astype(np.uint8)
    # Smooth edge feather slightly
    alpha_img = Image.fromarray(alpha, mode="L").filter(ImageFilter.GaussianBlur(radius=1.0))
    alpha_arr = np.where(np.array(alpha_img) > 140, 255, 0).astype(np.uint8)
    arr[:, :, 3] = alpha_arr
    out = Image.fromarray(arr, mode="RGBA")
    bbox = out.getbbox()
    return out.crop(bbox) if bbox else out


def draw_game_blaster(width: int, height: int) -> Image.Image:
    """Draw the game's red Blaster pointing RIGHT (+X), matching WeaponModels.cpp EWeapon::Blaster."""
    img = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # Coordinate scale: gun spans horizontally from x=15% to x=98% (muzzle tip at right edge!)
    sx = width / 260.0
    sy = height / 180.0

    def p(x, y):
        return (x * sx, y * sy)

    red_main = (210, 32, 24, 255)
    red_dark = (140, 18, 14, 255)
    red_hi = (245, 72, 55, 255)
    metal = (48, 52, 58, 255)
    metal_hi = (88, 94, 104, 255)
    glow = (255, 115, 40, 255)
    glow_core = (255, 235, 160, 255)

    # Angled red grip (bottom-left)
    grip = [p(38, 86), p(84, 86), p(68, 164), p(24, 158)]
    d.polygon(grip, fill=red_main, outline=(30, 10, 10, 255))
    d.polygon([p(42, 92), p(56, 92), p(44, 156), p(30, 153)], fill=red_dark)

    # Trigger guard + trigger
    d.polygon([p(80, 92), p(142, 92), p(138, 118), p(76, 118)], fill=metal, outline=(20, 22, 26, 255))
    d.polygon([p(88, 96), p(130, 96), p(128, 110), p(86, 110)], fill=(0, 0, 0, 0))
    d.line([p(106, 92), p(100, 108)], fill=metal_hi, width=max(2, int(4 * sx)))

    # Dark metal lower frame
    d.rounded_rectangle([p(36, 72), p(206, 96)], radius=int(4 * sx), fill=metal, outline=(20, 22, 26, 255))
    d.rectangle([p(42, 74), p(200, 79)], fill=metal_hi)

    # Stubby red upper body
    d.rounded_rectangle([p(24, 28), p(214, 78)], radius=int(8 * sx), fill=red_main, outline=(45, 10, 10, 255))
    # Top highlight bevel
    d.rectangle([p(30, 32), p(208, 42)], fill=red_hi)
    # Bottom shadow strip
    d.rectangle([p(30, 66), p(208, 76)], fill=red_dark)

    # 3 glowing red-orange top cooling vents
    for i in range(3):
        vx = 58 + i * 42
        d.rounded_rectangle([p(vx, 20), p(vx + 24, 30)], radius=int(2 * sx), fill=glow, outline=(120, 25, 10, 255))
        d.rectangle([p(vx + 4, 22), p(vx + 20, 27)], fill=glow_core)

    # Fat cylindrical muzzle block at the right end (touching the head!)
    d.rounded_rectangle([p(202, 24), p(246, 82)], radius=int(6 * sx), fill=red_main, outline=(45, 10, 10, 255))
    d.rectangle([p(208, 28), p(242, 38)], fill=red_hi)
    d.rectangle([p(208, 68), p(242, 78)], fill=red_dark)
    # Glowing bore tip right at the muzzle
    d.rounded_rectangle([p(242, 34), p(258, 72)], radius=int(4 * sx), fill=glow)
    d.rounded_rectangle([p(246, 40), p(256, 66)], radius=int(3 * sx), fill=glow_core)

    bbox = img.getbbox()
    return img.crop(bbox) if bbox else img


def add_white_outline(rgba: Image.Image, radius: int = 6) -> Image.Image:
    """Add a crisp solid white outline around the non-transparent silhouette of rgba."""
    pad = radius + 4
    w, h = rgba.size
    canvas = Image.new("RGBA", (w + pad * 2, h + pad * 2), (0, 0, 0, 0))
    canvas.paste(rgba, (pad, pad), rgba)

    alpha = canvas.split()[3]
    # Dilate alpha with MaxFilter repeated for crisp rounded outline
    dilated = alpha
    steps = max(1, radius // 2)
    for _ in range(steps):
        dilated = dilated.filter(ImageFilter.MaxFilter(5))
    # Threshold clean
    d_arr = np.where(np.array(dilated) > 64, 255, 0).astype(np.uint8)
    outline = Image.new("RGBA", canvas.size, (255, 255, 255, 255))
    outline.putalpha(Image.fromarray(d_arr, mode="L"))
    outline.alpha_composite(canvas)
    return outline


def load_bold_font(size: int) -> ImageFont.FreeTypeFont:
    candidates = [
        "/usr/share/fonts/julietaula-montserrat-fonts/Montserrat-Bold.otf",
        "/usr/share/fonts/google-droid-sans-fonts/DroidSans-Bold.ttf",
        "/usr/share/fonts/google-crosextra-caladea-fonts/Caladea-Bold.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
    ]
    for path in candidates:
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def build_logo():
    W, H = 1024, 512
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    # 1. Cut out the bruised head
    head_raw = Image.open(HEAD_PATH)
    head = remove_white_bg(head_raw)
    head_h = 375
    head_w = int(head.width * (head_h / head.height))
    head = head.resize((head_w, head_h), Image.Resampling.LANCZOS)

    # 2. Draw the game's Blaster pointing right and TOUCHING the left side of the head
    blaster = draw_game_blaster(280, 195)
    # Composite head + blaster together first, then apply ONE unified white outline around both!
    combo = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    head_x = W // 2 - head_w // 2 + 75
    head_y = H - head_h - 14
    combo.alpha_composite(head, (head_x, head_y))

    # Place blaster on the left, muzzle tip touching/slightly overlapping the left ear/cheek of the head!
    blaster_x = head_x - blaster.width + 26
    blaster_y = head_y + int(head_h * 0.30)
    combo.alpha_composite(blaster, (blaster_x, blaster_y))

    outlined_combo = add_white_outline(combo, radius=7)
    # Center back onto W x H
    ox = (W - outlined_combo.width) // 2
    oy = (H - outlined_combo.height) // 2
    canvas.alpha_composite(outlined_combo, (ox, oy))

    # 3. Render "Guns 'n' Monsters" in bold RED letters with a thin WHITE outline above the head,
    # overlapping the top ~10% of the head!
    title = "Guns 'n' Monsters"
    font = load_bold_font(104)
    draw = ImageDraw.Draw(canvas)
    tb = draw.textbbox((0, 0), title, font=font, stroke_width=5)
    tw = tb[2] - tb[0]
    th = tb[3] - tb[1]
    tx = (W - tw) // 2 - tb[0]
    # Bottom of letters overlaps top of head by ~10% of letter height
    ty = head_y - th + int(th * 0.14) - tb[1]
    ty = max(6, ty)

    draw.text(
        (tx, ty),
        title,
        font=font,
        fill=(228, 24, 20, 255),
        stroke_width=5,
        stroke_fill=(255, 255, 255, 255),
    )

    os.makedirs(os.path.dirname(OUT_UI), exist_ok=True)
    canvas.save(OUT_UI)
    print(f"Saved UI logo -> {OUT_UI}")

    # 4. Also write square Android launcher icons (512x512, 192x192, 96x96) on dark crimson-charcoal backdrop
    icon_base = Image.new("RGBA", (512, 512), (22, 18, 24, 255))
    # Subtle radial dark-red vignette
    yy, xx = np.mgrid[0:512, 0:512]
    dist = np.sqrt((xx - 256) ** 2 + (yy - 256) ** 2) / 360.0
    bg = np.zeros((512, 512, 4), dtype=np.uint8)
    bg[:, :, 0] = np.clip(55 - dist * 38, 12, 60).astype(np.uint8)
    bg[:, :, 1] = np.clip(22 - dist * 16, 10, 30).astype(np.uint8)
    bg[:, :, 2] = np.clip(26 - dist * 16, 14, 34).astype(np.uint8)
    bg[:, :, 3] = 255
    icon_base = Image.fromarray(bg, mode="RGBA")
    # Crop tight around logo and fit into 512x512 with margin
    bbox = canvas.getbbox()
    tight = canvas.crop(bbox) if bbox else canvas
    scale = min(472.0 / tight.width, 472.0 / tight.height)
    nw, nh = int(tight.width * scale), int(tight.height * scale)
    tight_r = tight.resize((nw, nh), Image.Resampling.LANCZOS)
    icon_base.alpha_composite(tight_r, ((512 - nw) // 2, (512 - nh) // 2))

    for folder, sz in (("drawable", 192), ("drawable-xhdpi", 96), ("drawable-xxhdpi", 144), ("drawable-xxxhdpi", 192)):
        dpath = os.path.join(ANDROID_RES, folder)
        os.makedirs(dpath, exist_ok=True)
        out_icon = os.path.join(dpath, "icon.png")
        icon_base.resize((sz, sz), Image.Resampling.LANCZOS).save(out_icon)
    print(f"Saved Android icons -> {ANDROID_RES}/drawable*/icon.png")


if __name__ == "__main__":
    build_logo()
