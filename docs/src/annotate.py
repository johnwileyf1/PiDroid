#!/usr/bin/env python3
"""Add numbered callout badges to PiDroid screenshots (leaves originals untouched).

Usage:  annotate.py <raw-folder> <output-folder>
  <raw-folder>     holds the raw screenshots named in RAW below
  <output-folder>  receives the figures (normally ../images)

Mark coordinates are in pixels of the RAW screenshot. Each screenshot is
cropped to the program window's own contents first (the title bar and frame
are removed, so the figures do not show a version string).
"""
from PIL import Image, ImageDraw, ImageFont
import os, sys

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
AMBER = (255, 176, 32, 255); DARK = (20, 20, 20, 255); WHITE = (255, 255, 255, 255)
S = 4  # supersample

APP_BG = (11, 26, 31)   # the program's dark background


def crop_app(im):
    """Crop to the dark program area (no title bar, no window frame).
    Returns (cropped image with a white margin, dx, dy) where a point (x, y)
    in the raw image is at (x + dx, y + dy) in the result."""
    w, h = im.size
    near = lambda a, b: all(abs(x - y) <= 3 for x, y in zip(a, b))
    my, mx = h // 2, w // 2
    l = next(x for x in range(w) if near(im.getpixel((x, my)), APP_BG))
    r = next(x for x in range(w - 1, -1, -1) if near(im.getpixel((x, my)), APP_BG))
    t = next(y for y in range(h) if near(im.getpixel((mx, y)), APP_BG))
    b = next(y for y in range(h - 1, -1, -1) if near(im.getpixel((mx, y)), APP_BG))
    c = im.crop((l, t, r + 1, b + 1))
    pad = 16
    out = Image.new("RGB", (c.width + 2 * pad, c.height + 2 * pad), "white")
    out.paste(c, (pad, pad))
    return out, pad - l, pad - t


def annotate(rawdir, outdir, src, dst, marks, r=12):
    base, ox, oy = crop_app(Image.open(os.path.join(rawdir, src)).convert("RGB"))
    base = base.convert("RGBA")
    # Extra white strip at the bottom, so badges placed just below the footer buttons are not clipped.
    ext = Image.new("RGBA", (base.width, base.height + 14), (255, 255, 255, 255))
    ext.paste(base, (0, 0))
    base = ext
    layer = Image.new("RGBA", (base.width * S, base.height * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for mk in marks:
        n, (bx, by) = mk[0], mk[1]
        rr = mk[2] if len(mk) > 2 else r
        cx, cy, R = (bx + ox) * S, (by + oy) * S, rr * S
        d.ellipse([cx - R - 2 * S, cy - R - 2 * S, cx + R + 2 * S, cy + R + 2 * S], fill=WHITE)
        d.ellipse([cx - R, cy - R, cx + R, cy + R], fill=AMBER)
        font = ImageFont.truetype(FONT, int(rr * 1.35 * S))
        t = str(n)
        w = d.textlength(t, font=font)
        asc, desc = font.getmetrics()
        d.text((cx - w / 2, cy - (asc + desc) / 2 + S), t, font=font, fill=DARK)
    layer = layer.resize(base.size, Image.LANCZOS)
    img = Image.alpha_composite(base, layer).convert("RGB")
    img.save(os.path.join(outdir, dst))
    print("wrote", dst, img.size)


def plain(rawdir, outdir, src, dst):
    """Crop only, no badges."""
    base, _, _ = crop_app(Image.open(os.path.join(rawdir, src)).convert("RGB"))
    base.save(os.path.join(outdir, dst))
    print("wrote", dst, base.size)


def region(rawdir, outdir, src, dst, box):
    """Crop only: box = (x0, y0, x1, y1) in raw pixels, clipped to the program window."""
    base, ox, oy = crop_app(Image.open(os.path.join(rawdir, src)).convert("RGB"))
    x0, y0, x1, y1 = box
    c = base.crop((max(x0 + ox, 16), max(y0 + oy, 16), min(x1 + ox, base.width - 16), min(y1 + oy, base.height - 16)))
    pad = 16
    out = Image.new("RGB", (c.width + 2 * pad, c.height + 2 * pad), "white")
    out.paste(c, (pad, pad))
    out.save(os.path.join(outdir, dst))
    print("wrote", dst, out.size)


def qso_log_figure(rawdir, outdir, src, dst):
    """QSO Log window. The status line shows the log's file path, which in a
    development tree is a personal path; replace it with the installed location."""
    im = Image.open(os.path.join(rawdir, src)).convert("RGB")
    d = ImageDraw.Draw(im)
    d.rectangle([106, 446, 400, 466], fill=APP_BG)
    f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 13)
    d.text((108, 461), "~/.local/share/pidroid/qso.adi", font=f, fill=(230, 244, 241), anchor="ls")
    base, _, _ = crop_app(im)
    base.save(os.path.join(outdir, dst))
    print("wrote", dst, base.size)


def tab_figure(rawdir, outdir, src, dst, marks, plain_fig=False):
    """A Settings tab. Badges sit in a white strip to the right of the dialog
    (marks: (n, y) in dialog pixels) or on the dialog itself (n, (x, y))."""
    im = Image.open(os.path.join(rawdir, src)).convert("RGB")
    pad, strip = 16, 34
    base = Image.new("RGBA", (im.width + 2 * pad + strip, im.height + 2 * pad), "white")
    base.paste(im, (pad, pad))
    layer = Image.new("RGBA", (base.width * S, base.height * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    r = 12
    font = ImageFont.truetype(FONT, int(r * 1.35 * S))
    for n, pos in marks:
        x, y = pos if isinstance(pos, tuple) else (im.width + strip // 2 + 4, pos)
        cx, cy, R = (x + pad) * S, (y + pad) * S, r * S
        d.ellipse([cx - R - 2 * S, cy - R - 2 * S, cx + R + 2 * S, cy + R + 2 * S], fill=WHITE)
        d.ellipse([cx - R, cy - R, cx + R, cy + R], fill=AMBER)
        t = str(n); w = d.textlength(t, font=font); asc, desc = font.getmetrics()
        d.text((cx - w / 2, cy - (asc + desc) / 2 + S), t, font=font, fill=DARK)
    layer = layer.resize(base.size, Image.LANCZOS)
    Image.alpha_composite(base, layer).convert("RGB").save(os.path.join(outdir, dst))
    print("wrote", dst)


# Rows of each Settings tab (y in dialog pixels), numbered as in the Manual tables.
TABS = {
    "tab_general.png": ("set_general.png", [(1, 69), (2, 160), (3, 197), (4, 233), (5, 270)]),
    "tab_audio.png":   ("set_audio.png",   [(1, 108), (2, 147), (3, (392, 98)), (4, 182), (5, 209), (6, 233)]),
    "tab_ysf.png":     ("set_ysf.png",     [(1, 69), (2, 104), (3, 139)]),
    "tab_dmr.png":     ("set_dmr.png",     [(1, 69), (2, 105), (3, 141), (4, 178), (5, 214), (6, 250), (7, 284), (8, 314)]),
}


# ---- raw screenshot names (coordinates below are in raw pixels) -------------
SHOT1 = "shot1_ysf_idle.png"      # YSF mode, not linked
SHOT2 = "shot2_ysf_linked.png"    # YSF linked, own TX (red) and a reply (green) in Last Heard

# Quick Start Figure 1 and Manual Figure 5.1 both come from shot 1.
MAIN_QS = [
    (1, (151, 559), 10),    # Settings (badge below the button)
    (2, (500, 137)),    # Reflector box
    (3, (798, 124), 8),     # Link (badge on the button's top-right corner)
    (4, (425, 470)),    # PTT
    (5, (860, 70)),     # status lights
]
SHOT4 = "shot4_qso_log.png"       # QSO Log window with records
SHOT3 = "shot3_dmr_linked.png"    # DMR linked, Last Heard filled, QSO question bar showing

MAIN_LINKED = [
    (1, (872, 70)),     # both lights green
    (2, (810, 124), 8),     # Link greyed, Unlink ready
    (3, (760, 247), 10),    # own transmission in red
    (4, (242, 488), 8),     # TX / RX status
]
MAIN_TOUR = [
    (1, (412, 70)),     # connection line
    (2, (860, 70)),     # status lights
    (3, (500, 137)),    # reflector box
    (4, (798, 124), 8),     # Link
    (5, (880, 124), 8),     # Unlink
    (6, (45, 262)),     # dial
    (7, (242, 488), 8),     # TX / RX / ALC line
    (8, (267, 488), 8),     # Mute speaker
    (9, (486, 300)),    # current call
    (10, (425, 470)),   # PTT
    (11, (740, 350)),   # last heard
    (12, (59, 559), 10),    # Show log   (footer badges sit just below the buttons)
    (13, (151, 559), 10),   # Settings
    (14, (232, 559), 10),   # Help
    (15, (313, 559), 10),   # QSO Log
    (16, (485, 559), 10),   # mode buttons
]

if __name__ == "__main__":
    rawdir, outdir = sys.argv[1], sys.argv[2]
    if os.path.exists(os.path.join(rawdir, SHOT1)):
        annotate(rawdir, outdir, SHOT1, "main_quickstart.png", MAIN_QS)
        annotate(rawdir, outdir, SHOT1, "main_tour.png", MAIN_TOUR)
    if os.path.exists(os.path.join(rawdir, SHOT2)):
        annotate(rawdir, outdir, SHOT2, "main_linked.png", MAIN_LINKED)
    if os.path.exists(os.path.join(rawdir, SHOT3)):
        plain(rawdir, outdir, SHOT3, "main_dmr.png")
        # qso_strip.png (the QSO question bar and the bottom buttons) is kept from the v2.0 capture:
        # the bar and the buttons look the same in 3.0. Re-cut it from a new shot with region() if that changes.
    if os.path.exists(os.path.join(rawdir, SHOT4)):
        qso_log_figure(rawdir, outdir, SHOT4, "qso_log.png")
    for src, (dst, marks) in TABS.items():
        if os.path.exists(os.path.join(rawdir, src)):
            tab_figure(rawdir, outdir, src, dst, marks)
