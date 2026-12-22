"""Puts a film of film.py together: the drawn patches, muzzle fire, smoke, shells, sparks, and the game's own sounds.

    python3 film_fx.py <sheets> <out.mp4> <folder> <dump.json> [<folder> <dump.json> ...]
"""
import glob
import json
import math
import os
import subprocess
import sys
import wave

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

TEX, OUT = sys.argv[1:3]
SCENES = list(zip(sys.argv[3::2], sys.argv[4::2]))
CUES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "game", "Content", "Rim3D", "Sounds", "cues")
RATE, STEPS = 48000, 30
jet = np.asarray(Image.open(f"{TEX}/IS_Jet.png").convert("RGB"))
FLASH, PUFF = [], []
for f in range(0, 64, 5):
    c = jet[f // 8 * 256:f // 8 * 256 + 256, f % 8 * 256:f % 8 * 256 + 256].astype(np.float32) / 255
    h, w = c[..., :1], c[..., 1:2]
    rgb = w ** 1.5 * np.array([1.0, .30, .05]) * 1.3 + h * np.array([1.0, .62, .25]) * 1.2 + h ** 3 * np.array([.6, .8, .8])
    u_, v_ = np.linspace(-1, 1, 256)[None, :], np.linspace(0, 1, 256)[:, None]          # round at the root and sides, so no edge of the card shows
    rgb = rgb * (np.clip((1.0 - v_ - .9 * u_ ** 2) / .10, 0, 1) * np.clip((1 - np.abs(u_)) / .3, 0, 1))[..., None]
    rgb = 1 - np.exp(-rgb * np.array([3.4, 2.4, 1.7]))
    FLASH.append(Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)))
    y = np.linspace(-1, 1, 128)[:, None]
    m = np.clip(1.25 - np.hypot(y, y.T) * 1.25, 0, 1) ** 1.3
    n = np.asarray(Image.fromarray((np.clip(w[..., 0] + h[..., 0] * .4, 0, 1) * 255).astype(np.uint8)).crop((60, 110, 196, 246)).resize((128, 128), Image.BICUBIC), np.float32) / 255
    PUFF.append(Image.fromarray((np.clip(n * 1.25, 0, 1) * m * 255).astype(np.uint8)))


def add(img, spr, x, y):
    """Light laid on: img + sprite."""
    x, y = round(x), round(y)
    W, H = img.size
    b = (max(0, x), max(0, y), min(W, x + spr.width), min(H, y + spr.height))
    if b[0] >= b[2] or b[1] >= b[3]:
        return
    s = np.asarray(spr.crop((b[0] - x, b[1] - y, b[2] - x, b[3] - y)), np.uint16)
    d = np.asarray(img.crop(b), np.uint16)
    img.paste(Image.fromarray((255 - (255 - d) * (255 - s) // 255).astype(np.uint8)), b[:2])


def puff(img, x, y, size, alpha, tone, seed):
    size = int(size)
    if size < 3 or alpha <= .01 or x < -size or y < -size or x > img.width + size or y > img.height + size:
        return
    m = PUFF[seed % len(PUFF)].rotate(seed * 47 % 360).resize((size, size), Image.BILINEAR).point(lambda v: int(v * alpha))
    img.paste(Image.new("RGB", (size, size), tone), (round(x - size / 2), round(y - size / 2)), m)


def flash(img, at, to, length, seed, power):
    """Muzzle fire from `at` towards `to`, `length` px."""
    a = math.degrees(math.atan2(to[1] - at[1], to[0] - at[0]))
    L = max(8, int(length))
    s = FLASH[seed % len(FLASH)].resize((max(6, int(L * .75)), L), Image.BILINEAR)
    if power < 1:
        s = s.point(lambda v: int(v * power))
    c = Image.new("RGB", (L * 2, L * 2))
    c.paste(s, (L - s.width // 2, 0))                                                   # nozzle in the middle, fire going up
    c = c.rotate(-a - 90, Image.BILINEAR)
    k = .12 * L / max(1e-3, math.hypot(to[0] - at[0], to[1] - at[1]))                   # the root sits back in the barrel
    at = (at[0] - (to[0] - at[0]) * k, at[1] - (to[1] - at[1]) * k)
    add(img, c, at[0] - L, at[1] - L)
    g = Image.new("L", (64, 64))
    ImageDraw.Draw(g).ellipse((14, 14, 50, 50), fill=int(150 * power))
    g = g.filter(ImageFilter.GaussianBlur(9)).resize((L * 2, L * 2), Image.BILINEAR)
    add(img, Image.merge("RGB", (g, g.point(lambda v: int(v * .55)), g.point(lambda v: int(v * .2)))), at[0] - L, at[1] - L)


def sparks(img, at, age, seed, n, size, life):
    if age > life:
        return
    r = np.random.default_rng(seed)
    d = ImageDraw.Draw(img)
    for _ in range(n):
        an, v, l_ = r.uniform(0, math.tau), size * r.uniform(.4, 2.4), life * r.uniform(.4, 1)
        if age > l_:
            continue
        P = [(at[0] + math.cos(an) * v * t, at[1] + math.sin(an) * v * t + size * 2.2 * t * t) for t in (max(0, age - .035), age)]
        k = 1 - age / l_
        d.line(P, fill=(255, int(110 + 140 * k), int(30 + 170 * k * k)), width=2 if size > 60 else 1)


def sound(name, n):
    fs = sorted(glob.glob(f"{CUES}/{name}/*.wav"))
    if not fs:
        print("no sound", name)
        return np.zeros((1, 2), np.float32)
    with wave.open(fs[n % len(fs)]) as w:
        assert w.getsampwidth() == 2, name
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32).reshape(-1, w.getnchannels()) / 32768
        k = w.getframerate()
    a = np.repeat(a, 2, 1) if a.shape[1] == 1 else a[:, :2]
    if k != RATE:
        t = np.arange(int(len(a) * RATE / k)) * k / RATE
        a = np.stack([np.interp(t, np.arange(len(a)), a[:, c]) for c in (0, 1)], 1).astype(np.float32)
    return a


enc, MIX = None, []
for folder, dump in SCENES:
    fx, D = json.load(open(f"{folder}/fx.json")), json.load(open(dump))
    W, H, FPS = fx["w"], fx["h"], fx["fps"]
    f_px = W / 2 / math.tan(math.radians(25))
    if enc is None:
        enc = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", OUT + ".v.mp4"], stdin=subprocess.PIPE)
    base = Image.open(f"{folder}/still.png").convert("RGB")
    for i, q in enumerate(fx["frames"]):
        for k, b in enumerate(q["boxes"]):
            p = f"{folder}/f{i:04d}_{k}.png"
            if os.path.exists(p):
                base.paste(Image.open(p).convert("RGB"), (b[0], b[1]))
        img = base.copy()
        for s in q["flash"]:
            if s["at"][2] < 1:
                continue
            m = f_px / s["at"][2]                                                       # px a metre there
            big = {"IS_TurretHeavy": 5.0, "IS_TurretMedium": 1.5, "IS_Lance": 2.0}.get(s["kind"], 1.0)
            dx, dy = s["to"][0] - s["at"][0], s["to"][1] - s["at"][1]
            life = 2.6 if big > 3 else .8
            if s["age"] < life:
                r = np.random.default_rng(s["seed"])
                for j in range(9 if big > 3 else 3):
                    out = r.uniform(.2, 2.4) * big * (1 - math.exp(-s["age"] * 4))
                    puff(img, s["at"][0] + dx / 2 * out + r.normal() * m * big * .35, s["at"][1] + dy / 2 * out + r.normal() * m * big * .3 - s["age"] * m * .5,
                         m * big * (1.0 + 1.6 * math.sqrt(s["age"])) * r.uniform(.8, 1.3), .55 * (1 - s["age"] / life) ** 1.5, (118, 114, 110), int(r.integers(99)))
            hot = .15 if big > 3 else .06
            if s["age"] < hot:
                flash(img, s["at"], s["to"], m * big * (3.4 if big > 3 else 2.8), s["seed"], 1 - .5 * s["age"] / hot)
            if s["a"][2] > 1 and s["b"][2] > 1 and s["age"] < 2:
                w = max(1, round(m * .12 * big ** .5)) if s["age"] < .3 else 1
                g = Image.new("RGB", img.size)
                ImageDraw.Draw(g).line((*s["b"][:2], *s["a"][:2]), fill=(255, 190, 110), width=w)
                bb = g.getbbox()
                if bb:
                    add(img, g.crop(bb), bb[0], bb[1])
        for s in q["fall"]:
            m = f_px / max(5, s["stump"][2])
            r = np.random.default_rng(s["seed"])
            for j in range(12):                                                         # the stump smoulders, the lost part trails smoke
                a_ = (s["age"] * .9 + j / 12) % 1
                if a_ < s["age"]:
                    puff(img, s["stump"][0] + r.normal() * m * .4 + a_ * m * .8, s["stump"][1] - a_ * m * 4.5, m * (1 + a_ * 3), .6 * (1 - a_), (34, 32, 31), j)
            for j in range(10):
                t = s["age"] - j * .05
                if t > 0 and s["now"][2] > 1:
                    u = t / s["age"]
                    puff(img, s["stump"][0] + (s["now"][0] - s["stump"][0]) * u, s["stump"][1] + (s["now"][1] - s["stump"][1]) * u * u, m * (1.2 + j * .15), .4 * (1 - j / 10), (52, 49, 47), j + 20)
            if s["age"] % .7 < .3:
                sparks(img, s["stump"], s["age"] % .7, s["seed"] + int(s["age"] / .7), 9, m * 3, .3)
        for s in q["hit"]:
            m = f_px / max(5, s["at"][2])
            sparks(img, s["at"], s["age"], s["seed"], 70 if s["broke"] else 24, m * (6 if s["broke"] else 4), .9 if s["broke"] else .4)
            if s["age"] < (.22 if s["broke"] else .06):
                flash(img, s["at"], (s["at"][0], s["at"][1] - 10), m * (6 if s["broke"] else 1.8), s["seed"], 1 - s["age"] * 4)
            if s["broke"] and s["age"] < 1.6:
                for j in range(7):
                    r = np.random.default_rng(s["seed"] * 9 + j)
                    puff(img, s["at"][0] + r.normal() * m * (.6 + s["age"]), s["at"][1] + r.normal() * m * (.6 + s["age"]) - s["age"] * m * 1.5, m * (2 + 3 * math.sqrt(s["age"])), .7 * (1 - s["age"] / 1.6), (44, 41, 39), j)
        enc.stdin.write(img.tobytes())
        if i in (0, 60, 85, 104, 120, 150):
            img.save(f"{folder}/look_{i}.jpg", quality=88)
    # ---- sound
    n = len(fx["frames"]) * RATE // FPS
    mix = np.zeros((n, 2), np.float32)

    def lay(a, t, vol, pan=0.0):
        i0 = int(t * RATE)
        a = a[:max(0, n - i0)]
        mix[i0:i0 + len(a)] += a * vol * np.array([min(1, 1 - pan), min(1, 1 + pan)], np.float32)

    def loop(name, vol):
        a = sound(name, 0)
        return np.tile(a, (n // len(a) + 1, 1))[:n] * vol

    mix += loop("IS_Engine_Loop", .16)
    turn = np.array([max((abs(D["steps"][j]["pose"][g][0] - D["steps"][j - 1]["pose"][g][0]) for g, t in enumerate(D["guns"]) if t.startswith("Main")), default=0) if j else 0 for j in range(len(D["steps"]))])
    env = np.interp(np.arange(n) / RATE * STEPS, np.arange(len(turn)), np.convolve(turn > .02, np.ones(7) / 7, "same")).astype(np.float32)
    mix += loop("IS_Turret_Turn", .30 if "guns" in dump else .08) * env[:, None]
    c = 0
    for j, st in enumerate(D["steps"]):
        for s in st["shots"]:
            q = fx["frames"][min(len(fx["frames"]) - 1, int(j / STEPS * FPS) + 1)]
            near = next((e for e in q["flash"] if e["seed"] == j * 100 + s["gun"]), None)
            z = near["at"][2] if near and near["at"][2] > 0 else 90
            pan = max(-.6, min(.6, (near["at"][0] / W - .5) if near and near["at"][2] > 0 else 0))
            c += 1
            heavy = s["kind"] == "IS_TurretHeavy"
            lay(sound("IS_Shot_Heavy" if heavy else "IS_Shot_Lance" if s["kind"] == "IS_Lance" else "IS_Shot_Light", c), j / STEPS + z / 340 * .5, (.95 if heavy else .34 * min(1.3, 34 / z)), pan)
            if heavy:
                lay(sound("IS_Reload", c), j / STEPS + .9, .4, pan)
        for h in st["hits"]:
            c += 1
            for name, vol in ((("SheetSteel_Break", .8), ("SP_Break_Radar", .7), ("Electric_Sparks", .3)) if h["broke"] else (("Impact_SheetSteel", .45),)):
                lay(sound(name, c), j / STEPS, vol)
    MIX.append(mix)
enc.stdin.close()
enc.wait()
m = np.concatenate(MIX)
m = np.tanh(m * 1.1) * .9
with wave.open(OUT + ".wav", "wb") as w:
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes((m * 32767).astype(np.int16).tobytes())
subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", OUT + ".v.mp4", "-i", OUT + ".wav", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", "-shortest", OUT], check=True)
os.remove(OUT + ".v.mp4")
os.remove(OUT + ".wav")
print("done", OUT, round(len(m) / RATE, 1), "s, loudest", round(float(np.abs(m).max()), 2))
