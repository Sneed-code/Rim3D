#!/usr/bin/env python3
"""Robotics facility kit: the two picture atlases, drawn with PIL: RF_Screens (monitors) and RF_Labels (plates, boards).

    python3 tools/robotics/atlas.py <out folder>

RECTS gives each picture's place as (u0, v0, u1, v1), read by pieces.py. Everything is our own drawing and wording.
"""
import math
import random
import sys

S = 2048
CELLS = {   # name: x, y, w, h in pixels from the top left
    "arm": (0, 0, 1024, 640), "scope": (1024, 0, 1024, 640), "drone": (0, 640, 1024, 640), "code": (1024, 640, 1024, 640),
    "cnc": (0, 1280, 640, 480), "hmi": (640, 1280, 640, 480), "charge": (1280, 1280, 384, 480), "printer": (1664, 1280, 384, 480),
    "strip": (0, 1760, 1024, 288), "mini": (1024, 1760, 512, 288), "off": (1536, 1760, 512, 288),
}
LABELS = {
    "bay1": (0, 0, 1024, 512), "bay2": (1024, 0, 1024, 512), "facility": (0, 512, 2048, 384), "plate": (0, 896, 512, 256),
    "plate2": (512, 896, 512, 256), "warn": (1024, 896, 512, 256), "bin": (1536, 896, 512, 256), "pcb": (0, 1152, 1024, 896),
    "board": (1024, 1152, 1024, 640), "tag": (1024, 1792, 512, 256), "vent": (1536, 1792, 512, 256),
}


def rect(table, name, inset=2):
    x, y, w, h = table[name]
    return ((x + inset) / S, 1 - (y + h - inset) / S, (x + w - inset) / S, 1 - (y + inset) / S)


def screen(n):
    return rect(CELLS, n)


def label(n):
    return rect(LABELS, n)


def main(out):
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    import glob
    bold = (glob.glob("/usr/share/fonts/**/DejaVuSans-Bold.ttf", recursive=True) + glob.glob("/usr/share/fonts/**/*Bold.ttf", recursive=True))[0]
    mono = (glob.glob("/usr/share/fonts/**/DejaVuSansMono.ttf", recursive=True) + [bold])[0]
    F = lambda s, b=True: ImageFont.truetype(bold if b else mono, s)
    r = random.Random(4)
    im = Image.new("RGB", (S, S), (8, 12, 12))
    d = ImageDraw.Draw(im)
    TEAL, PALE, DIM, RED = (120, 190, 170), (200, 214, 204), (52, 78, 72), (190, 92, 78)

    def win(name, title):
        x, y, w, h = CELLS[name]
        d.rectangle((x, y, x + w - 1, y + h - 1), fill=(12, 20, 20))
        d.rectangle((x, y, x + w - 1, y + 40), fill=(28, 44, 42))
        d.text((x + 14, y + 8), title, font=F(22), fill=PALE)
        d.text((x + w - 120, y + 10), "%02d:%02d" % (r.randint(6, 19), r.randint(0, 59)), font=F(20, False), fill=TEAL)
        return x, y + 40, w, h - 40

    def graph(x, y, w, h, col, n=90, amp=.4, noise=.08, f=2.0):
        for i in range(5):
            d.line((x, y + h * i / 4, x + w, y + h * i / 4), fill=(28, 42, 40))
        d.line([(x + w * i / n, y + h * (.5 - amp * math.sin(f * 2 * math.pi * i / n) * math.exp(-i / n) + r.uniform(-noise, noise))) for i in range(n + 1)], fill=col, width=3)

    x, y, w, h = win("arm", "CELL 1   ASSEMBLY")
    base = (x + 330, y + 480)
    for off, c in ((0, TEAL), (330, DIM)):
        p = [(base[0] + off, base[1]), (base[0] + off, base[1] - 120), (base[0] + off + 110, base[1] - 280), (base[0] + off - 40, base[1] - 370), (base[0] + off - 130, base[1] - 300)]
        d.line(p, fill=c, width=16, joint="curve")
        for q in p:
            d.ellipse((q[0] - 17, q[1] - 17, q[0] + 17, q[1] + 17), outline=PALE, width=4)
    d.line((x + 40, base[1] + 14, x + 720, base[1] + 14), fill=PALE, width=3)
    for i in range(6):
        d.text((x + 760, y + 60 + i * 80), "J%d" % (i + 1), font=F(26), fill=PALE)
        d.rectangle((x + 815, y + 66 + i * 80, x + 990, y + 90 + i * 80), outline=DIM, width=2)
        d.rectangle((x + 815, y + 66 + i * 80, x + 815 + r.randint(40, 170), y + 90 + i * 80), fill=TEAL)
    x, y, w, h = win("scope", "MOTOR TEST   THRUST / CURRENT")
    graph(x + 30, y + 30, w - 60, 240, TEAL, 200, .42, .03, 9)
    graph(x + 30, y + 310, w - 60, 240, (196, 176, 130), 200, .3, .05, 4)
    x, y, w, h = win("drone", "AIRFRAME 07   PREFLIGHT")
    cx, cy = x + 330, y + 300
    for a in (45, 135, 225, 315):
        px, py = cx + 210 * math.cos(math.radians(a)), cy + 190 * math.sin(math.radians(a))
        d.line((cx, cy, px, py), fill=PALE, width=12)
        d.ellipse((px - 92, py - 92, px + 92, py + 92), outline=TEAL, width=4)
        d.ellipse((px - 12, py - 12, px + 12, py + 12), fill=PALE)
    d.rounded_rectangle((cx - 60, cy - 84, cx + 60, cy + 84), 20, outline=PALE, width=5, fill=(24, 36, 35))
    for i, t in enumerate(("GYRO", "MOTOR 1-4", "RADIO", "BATTERY", "OPTIC", "WEAPON")):
        d.text((x + 640, y + 56 + i * 82), t, font=F(28), fill=PALE)
        d.text((x + 900, y + 56 + i * 82), "OK" if i != 5 else "OFF", font=F(28), fill=TEAL if i != 5 else RED)
    x, y, w, h = win("code", "CONTROLLER   GAIT.STEP")
    for i in range(17):
        ind = r.choice((0, 1, 1, 2, 2, 3)) * 34
        cx = x + 70 + ind
        d.text((x + 16, y + 14 + i * 33), "%3d" % (i + 118), font=F(20, False), fill=DIM)
        for _ in range(r.randint(1, 6)):
            L = r.randint(40, 150)
            d.rounded_rectangle((cx, y + 18 + i * 33, cx + L, y + 34 + i * 33), 5, fill=r.choice((TEAL, PALE, DIM, (150, 140, 110))))
            cx += L + 14
            if cx > x + 880:
                break
    x, y, w, h = win("cnc", "MILL   T04")
    d.rectangle((x + 30, y + 30, x + 360, y + 400), outline=DIM, width=3)
    for i in range(9):
        d.rounded_rectangle((x + 50 + i * 16, y + 50 + i * 18, x + 340 - i * 16, y + 380 - i * 18), 24, outline=TEAL if i % 2 else DIM, width=3)
    for i, t in enumerate(("X  214.302", "Y   88.115", "Z  -12.640", "S     9400", "F      620")):
        d.text((x + 385, y + 40 + i * 70), t, font=F(32, False), fill=PALE)
    x, y, w, h = win("hmi", "ROBOTICS")
    for i in range(6):
        bx, by = x + 40 + (i % 3) * 195, y + 40 + (i // 3) * 190
        d.rounded_rectangle((bx, by, bx + 170, by + 160), 16, fill=(30, 52, 48) if i != 2 else (84, 40, 36), outline=TEAL if i != 2 else RED, width=4)
        d.text((bx + 85, by + 80), ("RUN", "HOLD", "STOP", "TABLE", "TOOL", "PART")[i], font=F(32), fill=PALE, anchor="mm")
    x, y, w, h = win("charge", "CELLS")
    for i in range(6):
        k = r.uniform(.3, 1)
        d.rectangle((x + 30, y + 30 + i * 66, x + 350, y + 66 + i * 66), outline=DIM, width=3)
        d.rectangle((x + 34, y + 34 + i * 66, x + 34 + 312 * k, y + 62 + i * 66), fill=TEAL)
    x, y, w, h = win("printer", "LAYER 812")
    d.text((x + 192, y + 110), "64%", font=F(84), fill=PALE, anchor="mm")
    d.ellipse((x + 92, y + 190, x + 292, y + 390), outline=DIM, width=18)
    d.arc((x + 92, y + 190, x + 292, y + 390), -90, 140, fill=TEAL, width=18)
    x, y, w, h = CELLS["strip"]
    d.rectangle((x, y, x + w, y + h), fill=(10, 16, 16))
    graph(x + 20, y + 20, w - 40, h - 40, TEAL, 260, .3, .16, 14)
    x, y, w, h = CELLS["mini"]
    d.rectangle((x, y, x + w, y + h), fill=(14, 24, 22))
    d.text((x + w / 2, y + h / 2), "24.0 V", font=F(100, False), fill=TEAL, anchor="mm")
    x, y, w, h = CELLS["off"]
    d.rectangle((x, y, x + w, y + h), fill=(5, 6, 6))
    im.save(f"{out}/T_RF_Screens_BaseColor.png")

    im = Image.new("RGB", (S, S), (172, 167, 152))
    d = ImageDraw.Draw(im)
    INK, BONE, SAGE = (44, 48, 44), (184, 179, 163), (84, 96, 70)

    def plate(name, bg, border=None):
        x, y, w, h = LABELS[name]
        d.rectangle((x, y, x + w - 1, y + h - 1), fill=bg)
        if border:
            d.rectangle((x + 10, y + 10, x + w - 11, y + h - 11), outline=border, width=5)
        return x, y, w, h
    for n, t in (("bay1", "BAY 1"), ("bay2", "BAY 2")):
        x, y, w, h = plate(n, BONE, INK)
        d.text((x + w / 2, y + 215), t, font=F(250), fill=INK, anchor="mm")
        d.text((x + w / 2, y + 420), "ROBOTS AND AIRFRAMES", font=F(56), fill=INK, anchor="mm")
    x, y, w, h = plate("facility", SAGE, BONE)
    d.text((x + w / 2 + 150, y + h / 2), "ROBOTICS FACILITY", font=F(138), fill=BONE, anchor="mm")
    gx, gy = x + 190, y + h / 2                                       # our mark: a quad seen from above in a gear
    for k in range(12):
        a = k * math.pi / 6
        d.line((gx + 104 * math.cos(a), gy + 104 * math.sin(a), gx + 134 * math.cos(a), gy + 134 * math.sin(a)), fill=BONE, width=26)
    d.ellipse((gx - 110, gy - 110, gx + 110, gy + 110), outline=BONE, width=14)
    for a in (45, 135, 225, 315):
        px, py = gx + 58 * math.cos(math.radians(a)), gy + 58 * math.sin(math.radians(a))
        d.line((gx, gy, px, py), fill=BONE, width=10)
        d.ellipse((px - 24, py - 24, px + 24, py + 24), outline=BONE, width=7)
    for n, t, b in (("plate", "MODEL R-6   380 V", "SERIAL 6650-114"), ("plate2", "LIFT 1000 KG", "CHECK HOOK DAILY"), ("tag", "DOCK", "CHARGE BEFORE LAUNCH")):
        x, y, w, h = plate(n, (150, 150, 144), INK)
        d.text((x + w / 2, y + 90), t, font=F(44), fill=INK, anchor="mm")
        d.text((x + w / 2, y + 170), b, font=F(34, False), fill=INK, anchor="mm")
    x, y, w, h = plate("warn", BONE, INK)
    d.text((x + w / 2, y + 90), "KEEP CLEAR", font=F(58), fill=INK, anchor="mm")
    d.text((x + w / 2, y + 170), "ARMS MOVE WITHOUT NOTICE", font=F(28), fill=INK, anchor="mm")
    x, y, w, h = plate("bin", BONE)
    d.text((x + 24, y + 50), "MTR 2806", font=F(64), fill=INK)
    for k in range(60):
        d.rectangle((x + 26 + k * 7, y + 150, x + 26 + k * 7 + r.choice((2, 3, 5)), y + 226), fill=INK)
    x, y, w, h = plate("pcb", (30, 62, 46))
    for _ in range(420):
        px, py = x + r.randrange(20, w - 20, 16), y + r.randrange(20, h - 20, 16)
        L = r.randrange(32, 220, 16)
        c = r.choice(((52, 96, 72), (60, 104, 78), (150, 128, 74)))
        d.line((px, py, min(x + w - 10, px + L), py) if r.random() < .5 else (px, py, px, min(y + h - 10, py + L)), fill=c, width=4)
    for _ in range(130):
        px, py, a, b = x + r.randint(20, w - 110), y + r.randint(20, h - 110), r.randint(12, 80), r.randint(12, 60)
        d.rectangle((px, py, px + a, py + b), fill=r.choice(((22, 22, 24), (36, 36, 38), (150, 146, 134), (92, 80, 60))))
    x, y, w, h = plate("board", (206, 204, 194))
    for k in range(3):                                                  # a whiteboard: sketches of a rotor arm and a leg
        ox, oy = x + 170 + k * 330, y + 230
        d.ellipse((ox - 120, oy - 120, ox + 120, oy + 120), outline=(60, 84, 88), width=5)
        d.line((ox - 150, oy, ox + 150, oy), fill=(60, 84, 88), width=4)
        d.line((ox, oy, ox + 70, oy + 170), fill=(96, 66, 58), width=6)
        for q in range(4):
            d.line((ox - 110, y + 440 + q * 36, ox - 110 + r.randint(90, 230), y + 440 + q * 36 + r.randint(-4, 4)), fill=(70, 74, 74), width=5)
    x, y, w, h = plate("vent", (60, 62, 60))
    for k in range(12):
        d.rectangle((x + 20, y + 14 + k * 20, x + w - 20, y + 24 + k * 20), fill=(18, 19, 18))
    # Handled plates: soft dirt over all of it.
    import numpy as np
    n = Image.fromarray((np.random.default_rng(1).random((20, 20)) * 255).astype("uint8")).resize((S, S), Image.BICUBIC).filter(ImageFilter.GaussianBlur(20))
    a = np.asarray(im).astype("float32") * (0.88 + 0.14 * (np.asarray(n)[..., None] / 255.0))
    Image.fromarray(a.clip(0, 255).astype("uint8")).save(f"{out}/T_RF_Labels_BaseColor.png")


if __name__ == "__main__":
    main(sys.argv[1])
