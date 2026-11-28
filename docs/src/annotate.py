#!/usr/bin/env python3
"""Add numbered callout badges to PiDroid screenshots (leaves originals untouched)."""
from PIL import Image, ImageDraw, ImageFont
import sys
UP = "/mnt/user-data/uploads/"
OUT = "/home/claude/docs/images/"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
AMBER = (255, 176, 32, 255); DARK = (20, 20, 20, 255); WHITE = (255, 255, 255, 255)
S = 4  # supersample

def crop_window(im):
    """Crop to the PiDroid window outline so nothing behind it shows."""
    w, h = im.size
    edge = (122, 122, 121); top_edge = (107, 106, 104)
    near = lambda a, b: all(abs(x - y) <= 2 for x, y in zip(a, b))
    my, mx = h // 2, w // 2
    l = next(x for x in range(w) if near(im.getpixel((x, my)), edge))
    r = next(x for x in range(w - 1, -1, -1) if near(im.getpixel((x, my)), edge))
    t = next(y for y in range(h) if near(im.getpixel((mx, y)), top_edge))
    b = next(y for y in range(h - 1, -1, -1) if near(im.getpixel((mx, y)), edge))
    c = im.crop((l, t, r + 1, b + 1))
    pad = 16
    out = Image.new("RGB", (c.width + 2*pad, c.height + 2*pad), "white")
    out.paste(c, (pad, pad))
    return out, pad - l, pad - t

def annotate(src, dst, marks, r=12):
    base, ox, oy = crop_window(Image.open(UP + src + "-image.png").convert("RGB"))
    base = base.convert("RGBA")
    marks = [(n, (bx + ox, by + oy), tg) for n, (bx, by), tg in marks]
    layer = Image.new("RGBA", (base.width * S, base.height * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    font = ImageFont.truetype(FONT, int(r * 1.35 * S))
    for n, (bx, by), tgt in marks:
        cx, cy, R = bx * S, by * S, r * S
        if tgt:
            tx, ty = tgt[0] * S, tgt[1] * S
            d.line([(cx, cy), (tx, ty)], fill=AMBER, width=3 * S)
            d.ellipse([tx - 4 * S, ty - 4 * S, tx + 4 * S, ty + 4 * S], fill=AMBER)
        d.ellipse([cx - R - 2 * S, cy - R - 2 * S, cx + R + 2 * S, cy + R + 2 * S], fill=WHITE)
        d.ellipse([cx - R, cy - R, cx + R, cy + R], fill=AMBER)
        t = str(n)
        w = d.textlength(t, font=font)
        asc, desc = font.getmetrics()
        d.text((cx - w / 2, cy - (asc + desc) / 2 + S), t, font=font, fill=DARK)
    layer = layer.resize(base.size, Image.LANCZOS)
    img = Image.alpha_composite(base, layer).convert("RGB")
    img.save(OUT + dst)
    print("wrote", dst, img.size)

# ---- main window, not linked (1001x827) ----
MAIN = "28e9349f"
annotate(MAIN, "main_quickstart.png", [
    (1, (170, 812), None),   # Settings
    (2, (560, 165), None),   # reflector box
    (3, (855, 205), None),   # Link
    (4, (80, 718), None),    # PTT
    (5, (955, 88), None),    # status lights
])
annotate(MAIN, "main_tour.png", [
    (1, (668, 88), None),    # connection info
    (2, (955, 88), None),    # status lights
    (3, (560, 165), None),   # reflector box
    (4, (855, 205), None),   # Link
    (5, (933, 205), None),   # Unlink
    (6, (70, 262), None),    # dial
    (7, (268, 489), None),   # TX/RX/ALC
    (8, (410, 489), None),   # Mute
    (9, (300, 600), None),   # current call
    (10, (80, 718), None),   # PTT
    (11, (700, 300), None),  # last heard
    (12, (71, 812), None),   # Show log
    (13, (170, 812), None),  # Settings
    (14, (253, 812), None),  # Help
    (15, (339, 812), None),  # QSO Log
])
# ---- main window, linked (992x817) ----
annotate("27fec74c", "main_linked.png", [
    (1, (955, 85), None),    # lights
    (2, (884, 192), None),   # Link greyed / Unlink active
    (3, (700, 300), None),   # last heard row
    (4, (120, 486), None),   # TX/RX
])
# ---- settings ----
annotate("69f3582f", "set_general.png", [
    (1, (455, 99), None), (2, (445, 133), None), (3, (455, 170), None), (4, (440, 205), None)])
annotate("1665f620", "set_audio.png", [
    (1, (335, 135), None), (2, (335, 174), None), (3, (503, 155), None),
    (4, (395, 209), None), (5, (503, 236), None), (6, (503, 262), None)])
annotate("e81bbd0c", "set_ysf.png", [
    (1, (440, 99), None), (2, (440, 133), None), (3, (190, 166), None)])
# ---- QSO log ----
annotate("b2e6f91a", "qso_log.png", [
    (1, (840, 68), None), (2, (700, 150), None), (3, (700, 96), None),
    (4, (400, 436), None), (5, (26, 452), None), (6, (176, 452), None), (7, (798, 452), None)])
# ---- About box: plain copy ----
_a = crop_window(Image.open(UP + "2172e0cd-image.png").convert("RGB"))[0]; _a.save(OUT + "about.png"); print("wrote about.png", _a.size)
