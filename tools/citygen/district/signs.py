"""Hangs the shop signs, awnings and street paint that ColonySim/ShopFronts chose onto the district's shop fronts.

Reads `simrun --shopfronts` output plus the faces tools/signs/bake.py drew for it. Same mounting rules as
tools/signs/blender_street.py; only the look of the boards (rust, wear, light) is tuned for the district renders.
"""
import glob
import json
import math
import os

import bpy

import kit
import materials


def safe(fid):
    return "".join(c if c.isalnum() else "_" for c in fid)


def lin(h, default=(.5, .5, .5)):
    if not h or len(h) != 7:
        return default
    c = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return tuple(((v + .055) / 1.055) ** 2.4 if v > .04045 else v / 12.92 for v in c)


def face_material(colour, emission, strength, rough, metal=0.0):
    name = "sg_%s_%.2f" % (os.path.basename(colour), strength)
    if name in bpy.data.materials:
        return name
    n = materials.Nodes(name)
    uv = n.new("ShaderNodeUVMap")

    def tex(path, data=False):
        t = n.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(path, check_existing=True)
        if data:
            t.image.colorspace_settings.name = "Non-Color"
        n.link(uv.outputs[0], t.inputs[0])
        return t
    c = tex(colour)
    g = n.new("ShaderNodeNewGeometry")
    grime = n.ramp(n.noise(g.outputs["Position"], 5.0, 7, .7, (1, 1, .4)), .42, .72)
    col = n.mix(n.math("MULTIPLY", grime, .7), c.outputs[0], (.22, .17, .12), "MULTIPLY")
    glow = None
    if strength > 0:
        glow = n.mix(1.0, c.outputs[0], tex(emission, True).outputs[0], "MULTIPLY") if emission else c.outputs[0]
        glow = n.mix(n.math("MULTIPLY", grime, .5), glow, (.3, .25, .2), "MULTIPLY")
    n.bsdf(col, rough, metal, alpha=c.outputs[1], emit=glow, strength=strength)
    n.mat.cycles.emission_sampling = "NONE"
    return name


def hang(dress, bakes, origin, scene, eye, reach, night):
    signs, paint = {}, {}
    for folder in sorted(glob.glob(bakes)):
        b = json.load(open(os.path.join(folder, "bake.json")))
        for s in b["signs"]:
            signs[(s["frontage"], s["index"])] = (folder, s)
        for p in b["paint"]:
            paint[(p["frontage"], p["index"])] = (folder, p)
    count = 0
    lamps = []
    for f in json.load(open(dress))["frontages"]:
        if math.hypot(f["x"] - eye[0], f["y"] - eye[1]) > reach:
            continue
        lane = f["street"].endswith(".lane")
        m = kit.Mesh()
        c, s_ = math.cos(math.radians(f["yawDeg"])), math.sin(math.radians(f["yawDeg"]))
        world = lambda x, y: (f["x"] + x * c - y * s_, f["y"] + x * s_ + y * c)
        for i, s in enumerate(f["signs"]):
            key = (safe(f["id"]), i)
            if key not in signs or s["mount"] in ("window",) or (lane and s["mount"] in ("ground", "awning")):
                continue
            folder, tex = signs[key]
            strength = {"neon": 7, "backlit": 1.1, "led": 4, "bulbs": 5, "halo": 1.5, "lantern": 1.5}.get(s["light"], 0) * night if s["lit"] else 0
            x, z, out, w, h, d = s["x"], s["z"], s["out"], s["w"], s["h"], max(.03, s["d"])
            if s["style"] == "PaperLanterns":
                for g, glyph in enumerate(tex.get("glyphs", [])):
                    mat = face_material(os.path.join(folder, glyph), None, strength * .6, .8)
                    m.ball(x + (g - (len(tex["glyphs"]) - 1) / 2) * .62, -out, z, w / 2, w / 2, h / 2, mat, 20, 12)
                continue
            mat = face_material(os.path.join(folder, tex["colour"]), os.path.join(folder, tex["emission"]) if tex.get("emission") else None, strength,
                                .3 if "Lightbox" in s["style"] or s["style"] == "BrassPlaque" else .6, .8 if s["style"] == "BrassPlaque" else 0)
            board = bool(s["bg"]) and s["background"] != "none"
            uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
            if abs(s["yawDeg"] - 90) < 1:
                cy = -out - .1
                if board or "Blade" in s["style"]:
                    m.box(x - d / 2, x + d / 2, cy - w / 2 - .02, cy + w / 2 + .02, z - h / 2 - .02, z + h / 2 + .02, "SIGNFRAME")
                e = d / 2 + .004
                m.face([(x + e, cy - w / 2, z - h / 2), (x + e, cy + w / 2, z - h / 2), (x + e, cy + w / 2, z + h / 2), (x + e, cy - w / 2, z + h / 2)], mat, uv=uv)
                m.face([(x - e, cy + w / 2, z - h / 2), (x - e, cy - w / 2, z - h / 2), (x - e, cy - w / 2, z + h / 2), (x - e, cy + w / 2, z + h / 2)], mat, uv=uv)
                for q in (-.36, .36):
                    m.tube([(x, 0, z + q * h), (x, cy + w / 2, z + q * h)], .014, "RUST", 6)
            elif s["mount"] == "ground":
                for q in (1, -1):
                    p = [(x - q * w / 2, -out - q * .18, .12), (x + q * w / 2, -out - q * .18, .12), (x + q * w / 2, -out, .12 + h), (x - q * w / 2, -out, .12 + h)]
                    m.face(p, mat if q > 0 else "PLANKS", uv=uv)
            else:
                y = -out - (d / 2 if board else 0) - .16  # clear of columns and pipes
                if board:
                    m.box(x - w / 2 - .025, x + w / 2 + .025, y + .004, y + .05 + d, z - h / 2 - .025, z + h / 2 + .025, "SIGNFRAME")
                    for q in (-.4, .4):
                        m.bar((x + q * w, y + .05 + d, z), (x + q * w, .05, z), .015, "RUST")
                m.face([(x - w / 2, y, z - h / 2), (x + w / 2, y, z - h / 2), (x + w / 2, y, z + h / 2), (x - w / 2, y, z + h / 2)], mat, uv=uv)
            if strength > 0 and s["light"] in ("backlit", "neon", "bulbs", "led"):
                tint = lin(s["fg"] if s["light"] == "neon" else (s["bg"] or s["fg"]))
                lamps.append((*world(x, -out - .7), z, tuple(min(1, v * 1.4 + .12) for v in tint), 30 * (w * h) ** .5 * night))
        for i, p in enumerate(f["paint"]):
            key = (safe(f["id"]), i)
            if key not in paint or p["surface"] in ("glass",):
                continue
            folder, tex = paint[key]
            mat = face_material(os.path.join(folder, tex["file"]), None, 0, .8)
            a = math.radians(p["rotDeg"])
            y = -.118 - .0012 * i if p["surface"] == "pier" else -.012 - .0012 * i
            pts = []
            for u, v in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5)):
                u, v = u * p["w"], v * p["h"]
                pts.append((p["x"] + u * math.cos(a) - v * math.sin(a), y, p["z"] + u * math.sin(a) + v * math.cos(a)))
            m.face(pts, mat, uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
        if f["awning"] not in ("", "None") and f["awningDropM"] > 0 and not lane:
            w, dep, drop = f["widthM"], f["awningDepthM"], f["awningDropM"]
            stripe = lin(f["awningStripe"]) if f["awningStripe"] else None
            base = lin(f["awningColour"])
            fabric = f["awning"] in ("FabricStriped", "FabricPlain", "Scalloped", "Canvas")
            n = max(4, int(w / .3))
            mat = "AWNING" if fabric else "SHEET"
            for k in range(n):
                u0, u1 = .12 + (w - .24) * k / n, .12 + (w - .24) * (k + 1) / n
                col = stripe if stripe and k % 2 else base
                m.grid(lambda u, v: (u0 + (u1 - u0) * u, -.12 - dep * v, 2.95 - drop * v - .07 * math.sin(math.pi * v) + .012 * math.sin((u0 + (u1 - u0) * u) * 13)), 3, 8, mat, col)
                if fabric:
                    m.grid(lambda u, v: (u0 + (u1 - u0) * u, -.12 - dep - .02 * math.sin((u0 + (u1 - u0) * u) * 9), 2.95 - drop - .24 * v + (.05 * math.cos(2 * math.pi * u) - .05) * v), 6, 2, mat, col)
            for x in (.2, w - .2):
                m.tube([(x, 0, 2.95 - drop), (x, -.1 - dep, 2.94 - drop)], .015, "RUST", 6)
        if not m.f:
            continue
        ob = m.build("sign_" + f["id"])
        ob.location = (f["x"] - origin[0], f["y"] - origin[1], f["z"])
        ob.rotation_euler = (0, 0, math.radians(f["yawDeg"]))
        scene.collection.objects.link(ob)
        count += 1
    for x, y, z, colour, watts in lamps:
        la = bpy.data.lights.new("signspill", "POINT")
        la.energy, la.color, la.shadow_soft_size = watts, colour, .3
        o = bpy.data.objects.new("signspill", la)
        o.location = (x - origin[0], y - origin[1], z)
        o.visible_glossy = False
        scene.collection.objects.link(o)
    return count
