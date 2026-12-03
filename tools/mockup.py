"""
Pixel-accurate mockups of the ticket counter screens, drawn from the real font data
(src/pressstart_font.h) and theme colors (src/main.cpp).

    .venv/bin/python tools/mockup.py   # writes mockup.png, themes.png and the celebration GIFs
"""
import math
import os
import random
import re

from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(__file__), "..")
W, H = 800, 480

# ---- font ----
_t = open(os.path.join(ROOT, "src/pressstart_font.h")).read()
BM = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", _t.split("_glyphs")[0])]
GL = [tuple(map(int, g)) for g in re.findall(r"\{(\d+), (\d+), (\d+), (\d+), (-?\d+), (-?\d+)\}", _t)]


def tw(s, k):
    return sum(GL[ord(c) - 32][3] for c in s) * k


def text(img, s, x, y, k, col, h="l"):
    """Draw s with its baseline at y. h: l/c/r horizontal alignment."""
    w = tw(s, k)
    x = x if h == "l" else (x - w // 2 if h == "c" else x - w)
    px = img.load()
    for c in s:
        off, gw, gh, adv, xo, yo = GL[ord(c) - 32]
        for i in range(gw * gh):
            if BM[off + i // 8] >> (7 - i % 8) & 1:
                gx, gy = x + (xo + i % gw) * k, y + (yo + i // gw) * k
                for dy in range(k):
                    for dx in range(k):
                        if 0 <= gx + dx < img.width and 0 <= gy + dy < img.height:
                            px[gx + dx, gy + dy] = col
        x += adv * k


# ---- themes (parsed from main.cpp so they stay in sync) ----
_m = open(os.path.join(ROOT, "src/main.cpp")).read()
THEMES = []
for name, *cols in re.findall(r'\{"(\w+)",' + r"\s*\{(\d+), (\d+), (\d+)\},?" * 6, _m):
    c = list(map(int, cols))
    THEMES.append(dict(name=name, bg=tuple(c[0:3]), text=tuple(c[3:6]), dim=tuple(c[6:9]),
                       line=tuple(c[9:12]), hi=tuple(c[12:15]), panel=tuple(c[15:18])))


def gear(d, cx, cy, col, bg):
    for i in range(8):
        a = i * math.pi / 4
        x, y = cx + math.cos(a) * 19, cy + math.sin(a) * 19
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=col)
    d.ellipse([cx - 17, cy - 17, cx + 17, cy + 17], fill=col)
    d.ellipse([cx - 8, cy - 8, cx + 8, cy + 8], fill=bg)


def cb(cy, k):
    """Baseline that vertically centers capitals on cy at scale k (matches centerBaseline)."""
    return cy + 9 * k // 2


def box(d, r, rad, fill=None, outline=None, width=1):
    x, y, w, h = r
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], rad, fill=fill, outline=outline, width=width)


def main_screen(T, count=7, week=32, stk=4, best=9, yday=14, goal=10):
    met = count >= goal
    im = Image.new("RGB", (W, H), T["bg"])
    d = ImageDraw.Draw(im)
    text(im, "2:07", 30, 80, 6, T["text"])
    text(im, "PM", 30 + tw("2:07", 6) + 12, 80, 3, T["dim"])
    text(im, "WED DEC 30", 680, 80, 3, T["dim"], "r")
    gear(d, 742, 56, T["dim"], T["bg"])
    d.line([30, 108, 769, 108], fill=T["line"])
    text(im, str(count), 400, cb(202, 15), 15, T["text"], "c")
    for lab, val, x, y, h in [("WEEK", f"{week}/50", 30, 124, "l"), ("MONTH", str(week + 212), 30, 212, "l"), ("YESTERDAY", str(yday), 770, 124, "r"),
                              ("STREAK", f"x{stk}", 770, 212, "r")]:
        text(im, lab, x, y + 24, 3, T["dim"], h)
        text(im, val, x, y + 75, 5, T["text"], h)
    bx, by, bw, bh, pad = 30, 306, 740, 24, 4
    box(d, (bx, by, bw, bh), bh // 2, fill=T["panel"], outline=T["dim"])
    iw, ih = bw - 2 * pad, bh - 2 * pad
    fw = round(iw * min(count, goal) / goal)
    box(d, (bx + pad, by + pad, fw, ih), ih // 2, fill=T["hi"] if met else T["text"])
    d.line([bx + pad + ih // 2, by + pad + 3, bx + pad + fw - ih // 2, by + pad + 3],
           fill=(255, 255, 255) if met else T["hi"])
    sub, add = (30, 350, 250, 104), (300, 350, 470, 104)
    box(d, sub, 9, fill=T["panel"], outline=T["dim"], width=3)
    text(im, "- UNDO", sub[0] + sub[2] // 2, cb(sub[1] + sub[3] // 2, 4), 4, T["dim"], "c")
    box(d, add, 9, fill=T["text"])
    text(im, "+ CLOSED", add[0] + add[2] // 2, cb(add[1] + add[3] // 2, 4), 4, T["bg"], "c")
    return im


def settings_screen(T, sel, brightness=70, armed=False):
    im = Image.new("RGB", (W, H), T["bg"])
    d = ImageDraw.Draw(im)
    text(im, "SETTINGS", 30, 80, 6, T["text"])
    done = (610, 20, 160, 64)
    box(d, done, 9, fill=T["text"])
    text(im, "DONE", done[0] + done[2] // 2, cb(done[1] + done[3] // 2, 3), 3, T["bg"], "c")
    d.line([30, 104, 769, 104], fill=T["line"])
    text(im, "THEME", 30, 134, 3, T["dim"])
    for i, t in enumerate(THEMES):
        x, y = 30 + (i % 3) * 255, 146 + (i // 3) * 74
        s = i == sel
        box(d, (x, y, 230, 64), 9, fill=t["bg"], outline=t["text"] if s else t["dim"], width=4 if s else 1)
        if s:
            d.rectangle([x + 230 - 21, y + 9, x + 230 - 13, y + 17], fill=t["hi"])
        text(im, t["name"], x + 115, cb(y + 32, 3), 3, t["text"], "c")
    text(im, "BRIGHTNESS", 30, 318, 3, T["dim"])
    text(im, f"{brightness}%", 770, 318, 3, T["dim"], "r")
    for r, ch in (((30, 328, 100, 60), "-"), ((670, 328, 100, 60), "+")):
        box(d, r, 9, fill=T["panel"], outline=T["dim"], width=3)
        text(im, ch, r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 6), 6, T["text"], "c")
    segw = (496 - 9 * 6) // 10
    for i in range(10):
        x = 152 + i * (segw + 6)
        on = (i + 1) * 10 <= brightness
        box(d, (x, 340, segw, 36), 4, fill=T["text"] if on else T["panel"], outline=None if on else T["line"])
    past, clock, reset = (30, 404, 230, 62), (285, 404, 230, 62), (540, 404, 230, 62)
    for r, lab in ((past, "PAST DAYS"), (clock, "CLOCK")):
        box(d, r, 9, fill=T["panel"], outline=T["dim"], width=3)
        text(im, lab, r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 3), 3, T["text"], "c")
    if armed:
        box(d, reset, 9, fill=T["hi"])
        text(im, "TAP AGAIN", reset[0] + reset[2] // 2, cb(reset[1] + reset[3] // 2, 3), 3, T["bg"], "c")
    else:
        box(d, reset, 9, fill=T["panel"], outline=T["dim"], width=3)
        text(im, "RESET ALL", reset[0] + reset[2] // 2, cb(reset[1] + reset[3] // 2, 3), 3, T["dim"], "c")
    return im


def clock_screen(T, zone="US CENTRAL", time_str="2:07 PM", h24=False):
    im = Image.new("RGB", (W, H), T["bg"])
    d = ImageDraw.Draw(im)
    text(im, "CLOCK", 30, 80, 6, T["text"])
    box(d, (610, 20, 160, 64), 9, fill=T["text"])
    text(im, "DONE", 690, cb(52, 3), 3, T["bg"], "c")
    d.line([30, 104, 769, 104], fill=T["line"])
    text(im, "TIME ZONE", 30, 138, 3, T["dim"])
    for r, ch in (((30, 150, 110, 96), "<"), ((660, 150, 110, 96), ">")):
        box(d, r, 9, fill=T["panel"], outline=T["dim"], width=3)
        text(im, ch, r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 6), 6, T["text"], "c")
    text(im, zone, 400, cb(198, 4), 4, T["text"], "c")
    text(im, time_str, 400, cb(298, 5), 5, T["text"], "c")
    text(im, "HOURS", 30, 362, 3, T["dim"])
    for i, (r, lab) in enumerate((((30, 376, 360, 84), "12 HOUR"), ((410, 376, 360, 84), "24 HOUR"))):
        sel = h24 == (i == 1)
        box(d, r, 9, fill=T["text"] if sel else T["panel"], outline=None if sel else T["dim"], width=3)
        text(im, lab, r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 4), 4, T["bg"] if sel else T["dim"], "c")
    return im


def editor_screen(T, date="MON NOV 30", ago=3, n=15, week=29, stk=3, goal=10):
    im = Image.new("RGB", (W, H), T["bg"])
    d = ImageDraw.Draw(im)
    text(im, "PAST DAYS", 30, 80, 6, T["text"])
    done = (610, 20, 160, 64)
    box(d, done, 9, fill=T["text"])
    text(im, "DONE", done[0] + done[2] // 2, cb(done[1] + done[3] // 2, 3), 3, T["bg"], "c")
    d.line([30, 104, 769, 104], fill=T["line"])
    for r, ch in (((30, 120, 110, 96), "<"), ((660, 120, 110, 96), ">")):
        box(d, r, 9, fill=T["panel"], outline=T["dim"], width=3)
        text(im, ch, r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 6), 6, T["text"], "c")
    text(im, date, 400, 160, 4, T["text"], "c")
    text(im, "YESTERDAY" if ago == 1 else f"{ago} DAYS AGO", 400, 202, 3, T["dim"], "c")
    text(im, str(n), 400, cb(296, 12), 12, T["hi"] if n >= goal else T["text"], "c")
    text(im, "WEEK", 30, 270, 3, T["dim"])
    text(im, "STREAK", 770, 270, 3, T["dim"], "r")
    text(im, f"{week}/50", 30, 322, 5, T["text"])
    text(im, f"x{stk}", 770, 322, 5, T["text"], "r")
    for i, step in enumerate((-5, -1, 1, 5)):
        r = (30 + i * 190, 376, 170, 84)
        plus = step > 0
        box(d, r, 9, fill=T["text"] if plus else T["panel"], outline=None if plus else T["dim"], width=3)
        text(im, f"{step:+d}", r[0] + r[2] // 2, cb(r[1] + r[3] // 2, 5), 5, T["bg"] if plus else T["dim"], "c")
    return im


def framed(s, scale=2):
    s = s.resize((W * scale, H * scale), Image.NEAREST)
    p = 20 * scale
    im = Image.new("RGB", (s.width + 2 * p, s.height + 2 * p), (245, 245, 247))
    ImageDraw.Draw(im).rounded_rectangle([4 * scale, 4 * scale, im.width - 4 * scale, im.height - 4 * scale],
                                         12 * scale, fill=(22, 22, 24))
    im.paste(s, (p, p))
    return im


def stack(imgs, cols=1, gap=20):
    w, h = imgs[0].size
    rows = (len(imgs) + cols - 1) // cols
    out = Image.new("RGB", (cols * w + (cols - 1) * gap, rows * h + (rows - 1) * gap), (245, 245, 247))
    for i, im in enumerate(imgs):
        out.paste(im, ((i % cols) * (w + gap), (i // cols) * (h + gap)))
    return out


def celebration_frames(T, weekly=False, seconds=5.0, count=10, week=50, stk=4, frame_ms=60):
    """Frames of the goal celebration, following drawCelebration() in main.cpp."""
    rng = random.Random(7)
    col_w, row_h, trail = 32, 34, 9
    cols, rows = W // col_w, H // row_h + 1
    chars = "0123456789ABCDEF+*#<>=$%"
    speed = lambda: (0.35 + rng.randrange(100) / 140) * (1.6 if weekly else 1.0)
    ry = [-rng.randrange(16) for _ in range(cols)]
    rs = [speed() for _ in range(cols)]
    rc = [[rng.choice(chars) for _ in range(rows)] for _ in range(cols)]
    mix = lambda g: tuple(T["bg"][i] + (T["text"][i] - T["bg"][i]) * g // 255 for i in range(3))
    head_c = (255, 255, 255) if weekly else T["hi"]
    frames = []
    for n in range(int(seconds * 1000 / frame_ms)):
        elapsed = n * frame_ms
        im = Image.new("RGB", (W, H), T["bg"])
        d = ImageDraw.Draw(im)
        for c in range(cols):
            ry[c] += rs[c]
            head = int(ry[c])
            if head - trail > rows:
                ry[c] = -rng.randrange(6)
                rs[c] = speed()
            if rng.randrange(6) == 0:
                rc[c][rng.randrange(rows)] = rng.choice(chars)
            for t in range(trail):
                row = head - t
                if 0 <= row < rows:
                    col = head_c if t == 0 else mix(255 * (trail - t) // trail)
                    text(im, rc[c][row], c * col_w, row * row_h + 24, 3, col)
        if elapsed > 500:
            bx, by, bw, bh = 70, 70, 660, 340
            border = T["text"] if (elapsed // (150 if weekly else 300)) % 2 else T["hi"]
            box(d, (bx, by, bw, bh), 12, fill=T["bg"], outline=border, width=4)
            if weekly:
                box(d, (bx + 9, by + 9, bw - 18, bh - 18), 8, outline=T["dim"], width=3)
            text(im, "WEEKLY GOAL!" if weekly else "GOAL REACHED", 400, by + 88, 5,
                 T["hi"] if weekly else T["text"], "c")
            text(im, str(week if weekly else count), 400, cb(by + 180, 15), 15, T["hi"], "c")
            footer = "GREAT WEEK!" if weekly else (f"{stk} DAY STREAK!" if stk >= 2 else "NICE WORK!")
            text(im, footer, 400, by + bh - 34, 3, T["dim"], "c")
        frames.append(im)
    return frames


def save_gif(frames, path, frame_ms=60):
    frames = [framed(f, 1).resize((420, 280), Image.LANCZOS) for f in frames]
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=frame_ms, loop=0, optimize=True)


if __name__ == "__main__":
    m = THEMES[0]
    stack([framed(main_screen(m), 1), framed(settings_screen(m, 0), 1), framed(clock_screen(m), 1), framed(editor_screen(m), 1)]).save(os.path.join(ROOT, "mockup.png"))
    stack([framed(main_screen(t), 1) for t in THEMES], cols=2).save(os.path.join(ROOT, "themes.png"))
    save_gif(celebration_frames(m), os.path.join(ROOT, "celebration.gif"))
    save_gif(celebration_frames(m, weekly=True), os.path.join(ROOT, "celebration-weekly.gif"))
    print("Wrote mockup.png, themes.png, celebration.gif and celebration-weekly.gif")
