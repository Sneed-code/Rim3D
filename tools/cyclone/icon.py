"""The twister spell's icon, drawn by numbers: icon.py <out.png>. A stand-in until a painted one is made with the next sheet of icons."""
import sys, math, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
S = 1024; rnd = random.Random(4)
im = Image.new('RGBA', (S, S)); d = ImageDraw.Draw(im)
ease = lambda t: t * t * (3 - 2 * t)
def ring(t):  # middle and half width at height t, 0 the ground
    return 500 + 70 * math.sin(t * 4.2 + .4) * (.3 + t), 900 - 800 * t, 34 + 360 * t ** 1.55
def shade(c, k): return tuple(int(max(0, min(255, v * k))) for v in c)
low, high = (150, 116, 84), (176, 196, 226)
for i in range(260):
    t = i / 259; x, y, r = ring(t); h = r * .26 + 6
    c = tuple(a + (b - a) * ease(min(1, t * 1.5)) for a, b in zip(low, high))
    for j in range(24):  # lit from the upper left, dark on the right
        q = j / 23; w = r * (1 - q * .96); d.ellipse((x - r + (r - w) * .62, y - h * w / r, x - r + (r - w) * .62 + 2 * w, y + h * w / r), fill=shade(c, .34 + .52 * q) + (255,))
x, y, r = ring(1); d.ellipse((x - r * .86, y - r * .2, x + r * .86, y + r * .22), fill=(46, 54, 74, 255)); d.ellipse((x - r * .5, y - r * .1, x + r * .56, y + r * .14), fill=(24, 28, 42, 255))
def band(t0, turns, wide, col, rise):  # a streak that winds up the front
    n = 90; pts = []
    for i in range(n):
        a = -.15 + math.pi * turns * i / (n - 1); t = t0 + rise * i / (n - 1); x, y, r = ring(min(t, 1)); pts.append((x - r * math.cos(a), y + (r * .26 + 6) * math.sin(a), wide * (.4 + 1.5 * t0) * math.sin(math.pi * i / (n - 1)) ** .7))
    for x, y, w in pts: d.ellipse((x - w * 1.3, y - w, x + w * 1.3, y + w), fill=col + (255,))
for k in range(17):
    t = .03 + .94 * (k / 16) ** .9
    band(t, 1.04, 15, (58, 62, 84) if t > .25 else (74, 54, 42), .035); band(t + .018, .98, 10, (232, 242, 255) if t > .25 else (226, 192, 146), .035)
for k in range(26):  # dust round the foot
    a = rnd.uniform(0, 6.283); r = rnd.uniform(70, 235); x = 500 + r * math.cos(a) * 1.25; y = 890 + r * .28 * math.sin(a); w = rnd.uniform(34, 66)
    for q, c in ((1, (92, 68, 50)), (.8, (150, 116, 82)), (.45, (206, 172, 128))): d.ellipse((x - w * q - (1 - q) * w * .3, y - w * q * .72 - (1 - q) * w * .3, x + w * q - (1 - q) * w * .3, y + w * q * .72 - (1 - q) * w * .3), fill=c + (255,))
def board(x, y, l, w, a):
    c, s = math.cos(a), math.sin(a); P = lambda u, v: (x + u * c - v * s, y + u * s + v * c)
    d.polygon([P(-l, -w), P(l, -w), P(l + 14, 0), P(l - 6, w), P(-l, w)], fill=(158, 98, 48, 255)); d.polygon([P(-l, -w), P(l, -w), P(l, -w * .35), P(-l, -w * .35)], fill=(214, 150, 84, 255))
    d.line([P(-l * .8, w * .25), P(l * .8, w * .4)], fill=(96, 54, 26, 255), width=6)
    for u in (-.8, .75): X, Y = P(l * u, -.1 * w); d.ellipse((X - 7, Y - 7, X + 7, Y + 7), fill=(60, 60, 70, 255))
board(196, 560, 104, 26, -.7); board(838, 640, 118, 28, .5); board(258, 770, 70, 22, .35); board(770, 400 + 420, 62, 20, -.9)
for x, y, w in ((170, 380, 30), (890, 480, 34), (690, 700, 22), (330, 640, 20)):
    d.polygon([(x - w, y), (x - w * .3, y - w), (x + w, y - w * .5), (x + w * .8, y + w * .6), (x - w * .4, y + w)], fill=(96, 98, 110, 255)); d.polygon([(x - w * .8, y - 2), (x - w * .3, y - w * .85), (x + w * .8, y - w * .45), (x, y)], fill=(176, 180, 194, 255))
out = Image.new('RGBA', (S, S)); edge = im.split()[3].filter(ImageFilter.MaxFilter(25)); out.paste((14, 13, 20, 255), (0, 0), edge); out.alpha_composite(im)
out.resize((256, 256), Image.LANCZOS).save(sys.argv[1])
