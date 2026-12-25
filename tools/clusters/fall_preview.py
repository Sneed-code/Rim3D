"""Remnant cluster kit: a picture of a cluster coming down, laid out by the game's own rules (docs/design/mech-clusters.md).

    python3 -I tools/clusters/fall_preview.py <textures> <scans> <falls.json> <out.jpg> <steps after the call> [dusk|day]

falls.json: a real cluster from the sim, every piece with its place, its times and its way down (SkyFallPath.h). The ground,
the pieces and their hot skins are rendered; fire, smoke and dust are painted over the frame at the places, sizes and heats the
rules give (tools/entry_preview/entry_rules.py mirrors EntryHeat.h). A stand-in for the game's own effects, not a game picture.
env: W, H, SPP, SIDE (degrees round the cluster), BACK (metres).
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "entry_preview")]
import entry_rules as E  # noqa: E402
import pieces  # noqa: E402
import rflib  # noqa: E402
import show_kit as SC  # noqa: E402

W, H = SC.W, SC.H
BY_NAME = {pieces.make(n).name: n for n in pieces.PIECES}
STAND_IN = {"MechAssembler": "capsule", "Turret_ChargeBlaster": "inferno", "SmokeSpewer": "toxic_spewer"}   # models that live on the PC only


def heat_skins():
    """Every painted surface glows by its object's "hot" (kelvin) where it faces the way it flies."""
    for m in bpy.data.materials:
        if not m.name.startswith("RC_") or m.name in rflib.GLOW:
            continue
        nt = m.node_tree
        bs = nt.nodes["Principled BSDF"]

        def attr(name):
            a = nt.nodes.new("ShaderNodeAttribute")
            a.attribute_type, a.attribute_name = "OBJECT", name
            return a
        geo = nt.nodes.new("ShaderNodeNewGeometry")
        dot = nt.nodes.new("ShaderNodeVectorMath")
        dot.operation = "DOT_PRODUCT"
        nt.links.new(geo.outputs["Normal"], dot.inputs[0])
        nt.links.new(attr("way").outputs["Vector"], dot.inputs[1])
        rng = nt.nodes.new("ShaderNodeMapRange")
        rng.inputs["From Min"].default_value, rng.inputs["From Max"].default_value = -.35, .9
        nt.links.new(dot.outputs["Value"], rng.inputs["Value"])
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        nt.links.new(rng.outputs["Result"], mul.inputs[0])
        nt.links.new(attr("glow").outputs["Fac"], mul.inputs[1])
        nt.links.new(attr("colour").outputs["Vector"], bs.inputs["Emission Color"])
        nt.links.new(mul.outputs[0], bs.inputs["Emission Strength"])


def noise(n, seed, cells=(4, 8, 16, 32)):
    import cv2
    r = np.random.default_rng(seed)
    out = np.zeros((n, n), np.float32)
    for i, c in enumerate(cells):
        out += .55 ** i * cv2.resize(r.random((c + 2, c + 2)).astype(np.float32), (n, n), interpolation=cv2.INTER_CUBIC)
    return (out - out.min()) / (out.max() - out.min())


def puffs(count, light, rough=1.0):
    """Round billows, lit from `light` (screen x, y): (shade, cover) pictures."""
    n, out = 160, []
    y, x = np.mgrid[-1:1:n * 1j, -1:1:n * 1j].astype(np.float32)
    for s in range(count):
        a, b = noise(n, s), noise(n, 99 + s, (6, 12, 24, 48))
        r = np.sqrt(x * x + y * y)
        body = np.clip((1.0 - r - .50 * (1 - a) - .12 * b) / .34, 0, 1)
        gy, gx = np.gradient(rough * (a * 1.3 + b * .5) + np.sqrt(np.clip(1 - r * r, 0, 1)))
        shade = np.clip(.52 - 14 * (gx * light[0] + gy * light[1]), .12, 1.25)
        out.append((shade, body * body * (3 - 2 * body)))
    return out


def landing_dust(rnd, at, s, age, wind):
    """What UBlastFxSubsystem::SpawnLanding throws up, `age` seconds after a piece of size `s` struck: (place, radius in
    metres, cover, how dark). Same numbers as there, metres for centimetres."""
    out, root = [], math.sqrt(s)
    tongues = [((i + rnd.uniform(-.4, .4)) * 2 * math.pi / 7, rnd.uniform(.45, 1.0)) for i in range(7)]

    def fly(v, drag, grav, t, w):
        """Distance under drag, fall under gravity."""
        k = (1 - math.exp(-drag * t)) / drag
        return v * k + Vector((0, 0, -.5 * grav * t * t)) + wind * w * (t - k)

    def put(p, v, drag, grav, w, r0, r1, life, fade, cover, dark, late=0.0):
        t = age - late
        if not 0 <= t < life:
            return
        u = t / life
        q = p + fly(v, drag, grav, t, w)
        if q.z < at.z - .2:
            return
        # the flipbook thins as it plays: nearly gone in its last third
        out.append((q, .5 * (r0 + (r1 - r0) * math.sqrt(u)), cover * min(1, t / fade) * (1 - u) ** 1.3, dark))
    for a, g in tongues:
        for _ in range(3):
            b = a + rnd.uniform(-.16, .16)
            d = Vector((math.cos(b), math.sin(b), rnd.uniform(.45, 1.1))).normalized()
            v = d * rnd.uniform(5.2, 9.0) * root * g
            for k in range(9):  # the streak: small lumps one behind the other
                put(at + Vector((d.x, d.y, 0)) * s * .7, v * (1 - .05 * k), .7, 9.8, 0, .14 * root, rnd.uniform(.22, .42) * root, rnd.uniform(.7, 1.3), .02, .6, rnd.uniform(.7, 1.0))
    for _ in range(int(34 + 12 * s)):
        a, g = tongues[rnd.integers(7)]
        b, front = a + rnd.uniform(-.55, .55), rnd.random()
        d = Vector((math.cos(b), math.sin(b), 0))
        mix = lambda x, y: x + (y - x) * front
        put(at + d * s * rnd.uniform(.5, 1.0) + Vector((0, 0, rnd.uniform(.05, .25))), d * mix(2.6, 9.0) * root * g + Vector((0, 0, rnd.uniform(.1, .7) * (1.2 - front))), rnd.uniform(2.2, 3.4), -.03, .8,
            mix(.55, .22) * root, mix(3.3, 1.5) * root * rnd.uniform(.7, 1.3), mix(6.5, 2.6) * rnd.uniform(.75, 1.25), .04, mix(.50, .26), rnd.random() * .55, .3 * (1 - front) * rnd.random())
    for _ in range(int(6 + 3 * s)):
        o = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), 0))
        put(at + o * s * .9 + Vector((0, 0, rnd.uniform(.2, .6) * root)), o * .6 + Vector((0, 0, rnd.uniform(.5, 1.5) * root)), .9, .02, 1.0, .9 * root, rnd.uniform(3.8, 5.6) * root, rnd.uniform(6, 10), .35, rnd.uniform(.16, .30), 0, rnd.uniform(.1, .7))
    return out


def stamp(img, pic, cx, cy, size, tint, cover, glow=None):
    import cv2
    s = int(size)
    if s < 2 or cx + s < 0 or cy + s < 0 or cx - s > W or cy - s > H or s > 3000:
        return
    x0, y0, x1, y1 = max(0, int(cx - s)), max(0, int(cy - s)), min(W, int(cx + s)), min(H, int(cy + s))
    if x1 <= x0 or y1 <= y0:
        return
    m = np.array([[pic[0].shape[1] / (2 * s), 0, (x0 - cx + s) * pic[0].shape[1] / (2 * s)], [0, pic[0].shape[0] / (2 * s), (y0 - cy + s) * pic[0].shape[0] / (2 * s)]], np.float32)
    f = cv2.INTER_LINEAR | cv2.WARP_INVERSE_MAP
    sh, co = (cv2.warpAffine(p, m, (x1 - x0, y1 - y0), flags=f) for p in pic)
    a = (co * cover)[..., None]
    col = sh[..., None] * np.array(tint, np.float32)
    if glow is not None:
        col = col + np.array(glow, np.float32) * co[..., None]
    img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - a) + col * a


def main():
    import cv2
    tex, src, data, out, after = sys.argv[1:6]
    dusk = (sys.argv[6] if len(sys.argv) > 6 else "dusk") == "dusk"
    with open(data) as f:
        d = json.load(f)
    now = d["step"] + float(after)
    rflib.TEX = tex
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    falls = d["falls"]
    for q in falls:
        q["left"] = (q["lands"] - now) / 30
        q["at"] = Vector((q["x"] - d["cx"], -(q["y"] - d["cy"]), 0))
        q["out"] = Vector((q["dir"][0], -q["dir"][1], 0))
    size = lambda q: max(pieces.make(BY_NAME[q["def"]]).size) if q["def"] in BY_NAME else 1.8

    def point(q, t):
        k = min(max(t, 0) / .05, 199.0)
        a, b, u = q["path"][int(k)], q["path"][int(k) + 1], k - int(k)
        v = [a[i] + (b[i] - a[i]) * u for i in range(4)]
        return q["at"] + q["out"] * v[0] + Vector((0, 0, v[1])), v[2], v[3]

    buildings = [q for q in falls if not q["machine"] and not q["rides"]]
    SC.ground(src, [(q["at"].x, q["at"].y, .36 * size(q) + .15) for q in buildings if q["left"] <= 0])
    for q in falls:
        if q["machine"] or q["left"] > 5 or (q["rides"] and q["def"] not in BY_NAME):
            continue
        n = BY_NAME.get(q["def"]) or STAND_IN.get(q["def"])
        if not n:
            continue
        before = set(bpy.data.objects)
        SC.place(n, 0, 0, 0)
        new = [o for o in bpy.data.objects if o not in before]
        root = next(o for o in new if o.type == "EMPTY")
        m = Matrix.Rotation(math.radians(-90 * q["rot"]), 4, "Z")
        way, hot = Vector((0, 0, -1)), 0.0
        if q["left"] > 0:
            at, _, _ = point(q, q["left"])
            nxt, _, _ = point(q, max(0, q["left"] - .05))
            way = (nxt - at).normalized()
            lean = min(1, q["left"] / 1.6) * .85
            m = Matrix.Translation(at) @ (Vector((0, 0, -1)).rotation_difference(way).to_matrix().to_4x4() if lean > .99 else
                                          Matrix.Rotation(Vector((0, 0, -1)).angle(way) * lean, 4, Vector((0, 0, -1)).cross(way).normalized())) @ m
            # The skin cools far slower than the air does: the game's own lag, here the heat of 1.4 seconds earlier.
            _, v, h = point(q, q["left"] + 1.4)
            hot = E.evaluate(size(q), size(q), size(q), v, h)["hullK"]
        else:
            m = Matrix.Translation(q["at"] - Vector((0, 0, .06))) @ m
        root.matrix_world = m
        g = E.smooth(800, 1700, hot) * (hot / 1500) ** 4 * 1.5 if hot > 800 else 0.0
        for o in new:
            o["way"], o["glow"], o["colour"] = tuple(way), g, tuple(E.blackbody(max(1000, hot)))
    heat_skins()
    SC.sky(src, .20 if dusk else .9, 200)
    sun = bpy.data.objects["Sun"]
    sun.data.energy = 1.1 if dusk else 3.2
    sun.data.color = (1, .55, .32) if dusk else (1, .86, .7)
    sun.rotation_euler = (math.radians(80 if dusk else 58), 0, math.radians(35))
    side = math.atan2(falls[0]["out"].y, falls[0]["out"].x) + math.radians(float(os.environ.get("SIDE", 125)))
    back = float(os.environ.get("BACK", 34))
    eye = Vector((math.cos(side) * back, math.sin(side) * back, 1.75))
    aim = falls[0]["out"] * 16 + Vector((0, 0, float(os.environ.get("UP", 11))))
    SC.camera(eye, aim, float(os.environ.get("LENS", 24)))
    sc.view_layers[0].update()
    cam = sc.camera
    view = cam.matrix_world.inverted()
    focal = cam.data.lens / cam.data.sensor_width * W

    def project(p):
        c = view @ p
        return (W / 2 + c.x / -c.z * focal, H / 2 - c.y / -c.z * focal, -c.z) if c.z < -.5 else None

    # Two frames: everything on a clear background, and the sky alone.
    sc.render.film_transparent = True
    SC.render(out)          # sets everything up; the real files follow
    sc.render.image_settings.file_format, sc.render.image_settings.color_mode = "PNG", "RGBA"
    sc.render.filepath = out + ".front.png"
    bpy.data.images["Render Result"].save_render(out + ".front.png", scene=sc)
    for o in list(sc.objects):
        if o.type != "CAMERA":
            o.hide_render = True
    sc.render.film_transparent, sc.cycles.samples = False, 4
    sc.render.image_settings.color_mode = "RGB"
    sc.render.filepath = out + ".sky.png"
    bpy.ops.render.render(write_still=True)
    lin = lambda a: (a.astype(np.float32) / 255) ** 2.2
    front = cv2.imread(out + ".front.png", cv2.IMREAD_UNCHANGED)
    sky = lin(cv2.imread(out + ".sky.png"))[:, :, ::-1].copy()
    alpha = front[:, :, 3:].astype(np.float32) / 255
    front = lin(front[:, :, :3])[:, :, ::-1]
    img = sky
    light = (-.6, -.55)
    pics = puffs(28, light, .55)
    lit = np.array((.42, .36, .34) if dusk else (.86, .84, .82), np.float32)
    rnd = np.random.default_rng(3)
    wind = Vector((1.6, .7, .25))
    glow = np.zeros_like(img)
    # Smoke, oldest and furthest first: laid along the way flown while the skin is hot enough to smoke (650 to 1700 K).
    todo = []
    for q in falls:
        if q["rides"]:
            continue
        s = size(q)
        t = max(0.0, q["left"])
        while t < 7.0:
            p, v, h = point(q, t)
            k = E.evaluate(s, s, s, *point(q, t + 1.2)[1:])
            age = t - q["left"]
            life = 11 * math.sqrt(max(.4, s))
            smoke = E.smooth(650, 1700, k["hullK"]) * (1 - .85 * E.evaluate(s, s, s, v, h)["plasma"])
            if smoke > .03 and age < life:
                r = s * (.34 + .55 * math.sqrt(age)) * rnd.uniform(.8, 1.25)
                at = p + wind * age + Vector(rnd.normal(0, .12 * r, 3))
                todo.append((at, r, .62 * smoke * (1 - age / life) ** 1.2, q, age))
            t += .34 * s * (1 + .6 * age) / max(60.0, 85 + 7.8 * t * t)
    cache = []
    for at, r, cover, q, age in todo:
        c = project(at)
        if c:
            cache.append((c[2], c, r, cover, age))
    cache.sort(key=lambda e: -e[0])
    for z, c, r, cover, age in cache:
        haze = 1 - math.exp(-z / 1500)
        tint = lit * (.50 + .25 * min(1, age / 3)) * (1 - haze) + sky.mean((0, 1)) * haze
        px = r * focal / z
        fire = np.array((1.0, .33, .08)) * .55 * max(0, 1 - age / .35) if age < .35 else None
        stamp(img, pics[rnd.integers(28)], c[0], c[1], max(px, 1.6) * 1.35, tint, min(1, cover) * min(1, px / 1.2), fire)
    # Fire: a head with its shock and a wake as long as the rules say, white to orange to red.
    for q in falls:
        if q["rides"] or q["left"] <= 0:
            continue
        s = size(q)
        p, v, h = point(q, q["left"])
        look = E.evaluate(s, s, s, v, h)
        if look["plasma"] <= .02:
            continue
        head = project(p)
        if not head:
            continue
        far = project(p + (point(q, min(9.9, q['left'] + .05))[0] - p).normalized() * look['wake'] * 1.6) or head
        thin = max(.8, s * .3 * focal / head[2])
        n = int(min(1500, max(90, math.hypot(far[0] - head[0], far[1] - head[1]) / thin * 2.5)))
        for i in range(n):
            u = (i / n) ** 1.5
            t = q["left"]
            back_m = u * look["wake"] * 1.6
            nxt = point(q, min(9.9, t + .05))[0]
            c = project(p + (nxt - p).normalized() * back_m)
            if not c:
                continue
            w = max(.8, s * .62 * (1 + .5 * u) * focal / c[2]) * (1 - .55 * u)
            col = np.array(E.blackbody(2900 - 1500 * min(1, u * 2.2))) * (3.2 * look["plasma"] * math.exp(-3.4 * u))
            e = w / max(1.0, w)
            y0, y1, x0, x1 = int(c[1] - 4 * w - 3), int(c[1] + 4 * w + 4), int(c[0] - 4 * w - 3), int(c[0] + 4 * w + 4)
            if x1 < 0 or y1 < 0 or x0 >= W or y0 >= H:
                continue
            ys, xs = np.mgrid[max(0, y0):min(H, y1), max(0, x0):min(W, x1)]
            if ys.size:
                flick = .8 + .4 * rnd.random()
                glow[max(0, y0):min(H, y1), max(0, x0):min(W, x1)] += (np.exp(-((xs - c[0]) ** 2 + (ys - c[1]) ** 2) / (w * w * .8)) * e * flick * .35 * min(1.0, 260 / n))[..., None] * col
    img += glow
    img = img * (1 - alpha) + front * alpha
    # The hot skins and the fire bleed a little light into the lens.
    # Dust of pieces that struck in the last seconds, in front of what stands behind it.
    burst = []
    soil = np.array((.40, .32, .25) if dusk else (.55, .43, .32))
    for q in falls:
        age = -q["left"]
        if q["rides"] or not 0 <= age < 4.5:
            continue
        burst += landing_dust(rnd, q["at"], size(q), age, wind)
    burst = sorted((e for e in ((project(a), r, c, g) for a, r, c, g in burst) if e[0]), key=lambda e: -e[0][2])
    dust = puffs(12, light, .22)
    grit = soil * .5
    for c, r, cover, dark in burst:
        stamp(img, dust[rnd.integers(12)], c[0], c[1], r * focal / c[2], soil * (1 - dark) + grit * dark, cover)
    bright = np.clip(img - .9, 0, 6)
    img = img + .28 * cv2.GaussianBlur(bright, (0, 0), W / 260) + .16 * cv2.GaussianBlur(bright, (0, 0), W / 60)
    img = img / (1 + np.clip(img - .75, 0, None) * .55)
    img = np.clip(img, 0, 1) ** (1 / 2.2) * 255 + rnd.normal(0, 1.4, img.shape)
    cv2.imwrite(out, np.clip(img, 0, 255).astype(np.uint8)[:, :, ::-1], [cv2.IMWRITE_JPEG_QUALITY, 90])
    for f in (".front.png", ".sky.png"):
        os.remove(out + f)


if __name__ == "__main__":
    main()
