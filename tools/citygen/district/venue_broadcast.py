"""The picture on the stadium's screens: tonight's fight as the arena's own feed shows it.

    python3 venue_broadcast.py --faces --people DIR --bodies .../MakeHuman --out DIR      one portrait per fighter (Blender)
    python3 venue_broadcast.py --sheet --out DIR --emblem DIR                             VN_Screen_col, _orm, _nor, _emit.jpg

Who fights stands in data/city/arena_bouts.json. The sheet has two views, by the UVs WIDE and TALL below: the wide feed and the score table.
It is drawn at the screen's own coarse rows of lamps and then blown up lamp by lamp, with modules that have aged differently, stuck and dead ones.
The slot is VN_SCREEN: its emissive picture is one texture parameter, so a video can take its place later.
"""
import argparse
import json
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "..", "data", "city", "arena_bouts.json")
SIDE = 2048
CELL = 4                                 # texture pixels to a lamp
WIDE = (0, 0, 512, 220)                  # in lamps: x, y from the top, width, height
TALL = (0, 224, 344, 220)
CARD = (348, 224, 164, 220)
ROWS = 512
COLOURS = {"ClanFierce": (226, 70, 38), "Pirate": (232, 176, 52), "Concord": (214, 206, 186), "ClanSavage": (150, 190, 70), "FreeHold": (90, 190, 200), "OldCrews": (120, 150, 230)}


def uv(area, u, v):
    """0..1 on a view (v from its foot) to the sheet's UV."""
    x, y, w, h = area
    return (x + w * u) / ROWS, 1 - (y + h * (1 - v)) / ROWS


# ---- the portraits -------------------------------------------------------------------------------------------------------------------------

def faces(a, bout):
    import bpy
    from mathutils import Vector
    sys.path.insert(0, HERE)
    import materials
    for k, who in enumerate(bout["fighters"]):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        materials.people(a.bodies)
        with bpy.data.libraries.load(os.path.join(a.people, who["figure"] + ".blend")) as (src, dst):
            dst.objects = src.objects
        ob = dst.objects[0]
        sc = bpy.context.scene
        sc.collection.objects.link(ob)
        for s in ob.material_slots:
            own = bpy.data.materials.get(s.material.name.split(".")[0])
            s.material = own or s.material
        me = ob.data
        names = [s.material.name if s.material else "" for s in ob.material_slots]
        eye = {v for p in me.polygons if names[p.material_index].startswith("P_EYE") for v in p.vertices}
        pts = [me.vertices[v].co for v in eye]
        mid = sum(pts, Vector()) / len(pts)
        far = max(pts, key=lambda p: (p - mid).length)
        axis = (far - mid).normalized()
        two = [[p for p in pts if (p - mid).dot(axis) * s > 0] for s in (1, -1)]
        two = [sum(q, Vector()) / len(q) for q in two]
        hair = [me.vertices[v].co for v in {v for p in me.polygons if names[p.material_index].startswith("P_HAIR") for v in p.vertices}]
        ahead = mid - sum(hair, Vector()) / len(hair)
        side = (two[0] - two[1]).normalized()
        flat_ = Vector((0, 0, 1)).cross(side).normalized()  # level and square to the line of the eyes, on the face's side
        ahead = flat_ if flat_.dot(ahead) > 0 else -flat_
        up = Vector((0, 0, 1)) - side * side.z
        up = (up - ahead * up.dot(ahead)).normalized()
        right = ahead.cross(up)
        two.sort(key=lambda p: p.dot(right))
        mat = lambda n, col, rough=.4, metal=0.0, emit=0.0: made(bpy, n, col, rough, metal, emit)
        if who.get("paint"):  # a hand's breadth of clan colour across the eyes, worn off where she sweats
            paint(bpy, next(s.material for s in ob.material_slots if s.material.name.startswith("P_SKIN")), mid, up, right)
        if who.get("eye"):  # the bought eye: a ring screwed to the bone, a lens in it, a plate at the temple
            c = two[1] + ahead * .012
            ring(bpy, sc, c, ahead, up, right, mat)
        for q in ob.material_slots:  # dressed for the sand: scorched padding, no market shirt
            if "_G_" in q.material.name:
                q.material = mat("padding", ((.055, .018, .012), (.05, .043, .032))[k], .75)
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        sc.collection.objects.link(cam)
        turn = .42 if k == 0 else -.42
        look = (ahead * math.cos(turn) + right * math.sin(turn) - up * .10).normalized()
        aim = mid - up * .035
        cam.location = aim + look * .92
        cam.rotation_euler = (aim - cam.location).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 85
        cam.data.clip_start = .3
        sc.camera = cam
        for d, watts, col, size in ((look * 1.0 + right * 1.1 * (1 if k else -1) + up * .8, 34, (1, .80, .60), .5), (-ahead * .9 + right * .9 + up * .5, 60, (1, .42, .16), .35),
                                    (-ahead * .9 - right * .9 + up * .3, 60, (.35, .55, 1), .35), (up * 1.3 - ahead * .2, 20, (1, .9, .8), .3)):
            la = bpy.data.lights.new("l", "AREA")
            la.energy, la.color, la.size = watts, col, size
            lo = bpy.data.objects.new("l", la)
            lo.location = mid + d
            lo.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
            sc.collection.objects.link(lo)
        w = bpy.data.worlds.new("w")
        w.use_nodes = True
        w.node_tree.nodes["Background"].inputs[0].default_value = (.012, .014, .02, 1)
        sc.world = w
        sc.render.engine = "CYCLES"
        sc.cycles.samples, sc.cycles.use_denoising, sc.render.film_transparent = 48, True, True
        sc.render.resolution_x, sc.render.resolution_y = 820, 620
        sc.view_settings.view_transform = "Filmic"
        sc.render.filepath = os.path.join(a.out, "face_%d.png" % k)
        bpy.ops.render.render(write_still=True)
        from bpy_extras.object_utils import world_to_camera_view
        bpy.context.view_layer.update()
        q = world_to_camera_view(sc, cam, two[k] + up * .03)
        json.dump([q.x, 1 - q.y], open(os.path.join(a.out, "face_%d.json" % k), "w"))
        print("FACE", who["name"], tuple(round(q, 2) for q in ahead), flush=True)


def made(bpy, name, col, rough, metal, emit):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value = rough, metal
    b.inputs["Emission Color"].default_value, b.inputs["Emission Strength"].default_value = (*col, 1), emit
    if not emit:
        t, n, r = m.node_tree, m.node_tree.nodes.new("ShaderNodeTexNoise"), m.node_tree.nodes.new("ShaderNodeValToRGB")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 60, 8
        r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (*(q * .35 for q in col), 1), (*col, 1)
        r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .38, .6
        t.links.new(n.outputs[0], r.inputs[0])
        t.links.new(r.outputs[0], b.inputs["Base Color"])
    return m


def turned(bpy, sc, profile, o, z, x, y, mat, n=40, share=1.0, start=0.0):
    """A turned part about axis z through o."""
    me = bpy.data.meshes.new("t")
    vs = [o + x * (q * math.cos(start + 2 * math.pi * share * i / n)) + y * (q * math.sin(start + 2 * math.pi * share * i / n)) + z * h for q, h in profile for i in range(n + 1)]
    me.from_pydata(vs, [], [(j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i) for j in range(len(profile) - 1) for i in range(n)])
    me.materials.append(mat)
    ob = bpy.data.objects.new("t", me)
    sc.collection.objects.link(ob)
    if share < 1:
        ob.modifiers.new("s", "SOLIDIFY").thickness = .004
    b = ob.modifiers.new("b", "BEVEL")
    b.width, b.segments = .0008, 2
    return ob


def ring(bpy, sc, c, ahead, up, right, mat):
    steel, dark = mat("steel", (.52, .5, .47), .3, 1), mat("dark", (.05, .05, .055), .35, .6)
    turned(bpy, sc, [(.013, -.012), (.022, -.010), (.023, .003), (.020, .007), (.015, .007), (.014, .001)], c, ahead, right, up, steel)
    turned(bpy, sc, [(.0145, .002), (.010, .006), (.0065, .004)], c, ahead, right, up, dark)
    turned(bpy, sc, [(.0065, .003), (.004, .005), (.0, .0055)], c, ahead, right, up, mat("lens", (1, .16, .03), .1, 0, 7))
    for i in range(5):
        g = 2 * math.pi * i / 5
        turned(bpy, sc, [(.0, .009), (.0018, .0085), (.002, .005)], c + right * (.0215 * math.cos(g)) + up * (.0215 * math.sin(g)), ahead, right, up, dark, 8)


def paint(bpy, m, mid, up, right):
    t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    old = b.inputs["Base Color"].links[0].from_socket
    new = lambda k, **q: (lambda n: ([setattr(n, a, v) for a, v in q.items()], n)[1])(t.nodes.new(k))
    geo = new("ShaderNodeNewGeometry")
    rel = new("ShaderNodeVectorMath", operation="SUBTRACT")
    t.links.new(geo.outputs["Position"], rel.inputs[0])
    rel.inputs[1].default_value = mid
    dot = new("ShaderNodeVectorMath", operation="DOT_PRODUCT")
    t.links.new(rel.outputs[0], dot.inputs[0])
    dot.inputs[1].default_value = up
    n = new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = 85, 6
    wob = new("ShaderNodeMath", operation="MULTIPLY_ADD")
    t.links.new(n.outputs[0], wob.inputs[0])
    wob.inputs[1].default_value, wob.inputs[2].default_value = .03, -.013
    s = new("ShaderNodeMath", operation="ADD")
    t.links.new(dot.outputs["Value"], s.inputs[0])
    t.links.new(wob.outputs[0], s.inputs[1])
    ab = new("ShaderNodeMath", operation="ABSOLUTE")
    t.links.new(s.outputs[0], ab.inputs[0])
    r = new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .017, .021
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (.85, .85, .85, 1), (0, 0, 0, 1)
    t.links.new(ab.outputs[0], r.inputs[0])
    mix = new("ShaderNodeMix", data_type="RGBA")
    t.links.new(r.outputs[0], mix.inputs[0])
    t.links.new(old, mix.inputs[6])
    mix.inputs[7].default_value = (.22, .018, .012, 1)
    t.links.new(mix.outputs[2], b.inputs["Base Color"])


# ---- the feed ------------------------------------------------------------------------------------------------------------------------------

def sheet(a, bout):
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    r = random.Random(7)
    S = 4  # drawn four times too big and scaled to the lamps, so that small type keeps its shape
    bold, mono = "/usr/share/fonts/truetype/liberation/LiberationSansNarrow-Bold.ttf", "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-ExtraBold.ttf"
    if not os.path.exists(bold):
        bold = mono
    font = lambda f, q: ImageFont.truetype(f, round(q * S))
    AMBER, PALE, DIM, RED, INK = (255, 168, 54), (232, 222, 200), (130, 116, 92), (232, 52, 28), (9, 9, 11)
    faces_ = [Image.open(os.path.join(a.out, "face_%d.png" % k)).convert("RGBA") for k in range(2)]
    medal = os.path.join(a.emblem, "IS_Medal_col.jpg")

    def canvas(w, h):
        im = Image.new("RGB", (w * S, h * S), INK)
        return im, ImageDraw.Draw(im)

    def say(d, x, y, t, q, col, f=bold, anchor="la"):
        d.text((x * S, y * S), t, font=font(f, q), fill=col, anchor=anchor)

    def sign(d, im, x, y, R, faction):
        """The factions' marks: hand-cut tusks for the clans, a crossed anchor for pirates, the orbit star for the Concord."""
        c = COLOURS.get(faction, PALE)
        p = lambda *q: [((x + u * R) * S, (y + v * R) * S) for u, v in q]
        if faction.startswith("Clan"):
            d.polygon(p((-.1, -1), (.15, -.95), (.75, -.1), (.62, .55), (.2, .95), (.42, .3), (.3, -.2)), c)
            d.polygon(p((-.25, -.8), (-.8, 0), (-.62, .6), (-.2, 1), (-.4, .3), (-.3, -.15)), c)
            for v in (-.35, 0, .35):
                d.polygon(p((-.16, v - .07), (.16, v - .12), (.13, v + .06), (-.18, v + .09)), c)
        elif faction == "Pirate":
            for s in (-1, 1):
                d.line(p((-.8 * s, -.8), (.8 * s, .8)), c, round(.2 * R * S))
                d.arc((*p((-.8, -.35))[0], *p((.8, .95))[0]), 20, 160, c, round(.18 * R * S))
            d.ellipse((*p((-.36, -.62))[0], *p((.36, .1))[0]), c)
            for s in (-1, 1):
                d.ellipse((*p((s * .16 - .1, -.34))[0], *p((s * .16 + .1, -.12))[0]), INK)
        elif os.path.exists(medal):
            m = Image.open(medal).convert("RGB").resize((round(2 * R * S),) * 2)
            im.paste(m, tuple(round(q) for q in p((-1, -1))[0]))

    brows = {}

    def pic(im, k, box, flip=False, zoom=1.0, tint=None):
        """A fighter in their corner: the live picture, their colours behind it, scan lines and a torn row or two."""
        x0, y0, x1, y1 = (round(q * S) for q in box)
        w, h = x1 - x0, y1 - y0
        who = bout["fighters"][k]
        c = np.array(COLOURS.get(who["faction"], PALE), np.float32)
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        glow = np.exp(-(((xx - w * .5) / (w * .5)) ** 2 + ((yy - h * .42) / (h * .55)) ** 2))
        back = (c * .34)[None, None] * glow[..., None] + np.array([10, 11, 15], np.float32)
        for q in range(-h, w, max(4, round(9 * S))):  # the pit's fence out of focus behind them
            band = np.abs(xx - yy * .6 - q) < 1.3 * S
            back[band] *= 1.35
        im.paste(Image.fromarray(np.clip(back, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(S * .8)), (x0, y0))
        f = faces_[k].transpose(Image.FLIP_LEFT_RIGHT) if flip else faces_[k]
        fh = round(h * zoom)
        f = f.resize((round(f.width * fh / f.height), fh))
        layer = Image.new("RGBA", (w, h))
        fx, fy = (w - f.width) // 2, h - fh if zoom <= 1 else round((h - fh) * .22)
        layer.paste(f, (fx, fy))
        brow = json.load(open(os.path.join(a.out, "face_%d.json" % k)))
        brows[k] = (x0 + fx + brow[0] * f.width) / S, (y0 + fy + brow[1] * f.height) / S
        px = np.asarray(layer).astype(np.float32)
        rgb = px[..., :3] * 1.18 + 6
        layer = Image.fromarray(np.dstack([np.clip(rgb, 0, 255), px[..., 3:]]).astype(np.uint8), "RGBA")
        im.paste(layer, (x0, y0), layer)
        cut = np.asarray(im.crop((x0, y0, x1, y1))).copy()
        for _ in range(3):  # torn rows
            a0, tall_ = r.randrange(0, h - 6 * S), r.randrange(1, 3) * S
            cut[a0:a0 + tall_] = np.roll(cut[a0:a0 + tall_], r.choice((-1, 1)) * r.randrange(3, 9) * S, 1)
        im.paste(Image.fromarray(cut), (x0, y0))

    def bar(d, x, y, w, h, share, col, back=(44, 38, 32), left=True, cells=0):
        d.rectangle([x * S, y * S, (x + w) * S, (y + h) * S], back)
        n = cells or 1
        for i in range(n):
            if (i + .5) / n <= share or not cells:
                a0, a1 = (i / n, (i + .82) / n) if cells else (0, share)
                if not left:
                    a0, a1 = 1 - a1, 1 - a0
                d.rectangle([(x + w * a0) * S, y * S, (x + w * a1) * S, (y + h) * S], col)

    def beat(d, x, y, w, h, col, rate):
        pts = []
        for i in range(w * 2):
            t = i / (w * 2) * rate * 1.7 % 1
            v = 0 if t < .3 else (t - .3) * -2.2 if t < .36 else (-.14 + (t - .36) * 28) if t < .4 else (1 - (t - .4) * 36) if t < .44 else (-.42 + (t - .44) * 8) if t < .5 else .16 * math.sin((t - .5) * 12) if t < .75 else 0
            pts.append(((x + i / 2) * S, (y + h * (.62 - .55 * v)) * S))
        d.line(pts, col, round(.9 * S))

    def wide():
        W, H = WIDE[2:]
        im, d = canvas(W, H)
        L, R = bout["fighters"]
        pic(im, 0, (0, 18, 188, 158), zoom=1.12)
        pic(im, 1, (W - 188, 18, W, 158), flip=False, zoom=1.12)
        d = ImageDraw.Draw(im)
        d.rectangle([0, 0, W * S, 17 * S], (24, 20, 17))
        d.rectangle([0, 17 * S, W * S, 18 * S], AMBER)
        d.rectangle([4 * S, 4 * S, 31 * S, 14 * S], RED)
        say(d, 17.5, 9, "LIVE", 9, PALE, anchor="mm")
        say(d, 36, 9, bout["channel"], 9.5, DIM, anchor="lm")
        say(d, W - 5, 9, "SEATS %d  STAKE %d" % (bout["crowd"], bout["stake"]), 9.5, AMBER, mono, "rm")
        # the middle: round, clock, score, chances
        d.rectangle([188 * S, 18 * S, (W - 188) * S, 158 * S], (15, 13, 13))
        for x in (188, W - 189):
            d.rectangle([x * S, 18 * S, (x + 1) * S, 158 * S], AMBER)
        say(d, W / 2, 24, bout["title"], 15, PALE, anchor="mt")
        say(d, W / 2, 41, "ROUND %d OF %d" % (bout["round"], bout["rounds"]), 9.5, DIM, anchor="mt")
        for i in range(bout["rounds"]):
            d.rectangle([(W / 2 - 30 + 12.5 * i) * S, 53 * S, (W / 2 - 20 + 12.5 * i) * S, 55.5 * S], AMBER if i < bout["round"] else (60, 48, 34))
        say(d, W / 2, 60, bout["clock"], 34, AMBER, mono, "mt")
        for k, s in ((0, -1), (1, 1)):
            who = bout["fighters"][k]
            say(d, W / 2 + s * 37, 98, str(who["score"]), 31, COLOURS[who["faction"]], mono, "mt")
            say(d, W / 2 + s * 37, 132, "PAYS " + who["odds"], 11, PALE, bold, "mt")
        say(d, W / 2, 108, "PTS", 9, DIM, anchor="mt")
        d.rectangle([(W / 2 - .7) * S, 122 * S, (W / 2 + .7) * S, 150 * S], (70, 56, 38))
        # names
        for k, who in enumerate((L, R)):
            c = COLOURS[who["faction"]]
            x0 = 0 if k == 0 else W - 254
            d.rectangle([x0 * S, 158 * S, (x0 + 254) * S, 206 * S], tuple(int(q * .17) for q in c))
            d.rectangle([x0 * S, 158 * S, (x0 + 254) * S, 160 * S], c)
            e = "la" if k == 0 else "ra"
            x = 40 if k == 0 else W - 40
            sign(d, im, 20 if k == 0 else W - 20, 182, 15, who["faction"])
            say(d, x, 161, who["name"], 17, PALE, bold, e)
            say(d, x, 185, '"%s"' % who["called"], 9.5, c, bold, e)
            say(d, x, 195, "%s   %d-%d" % (who["from"], who["won"], who["lost"]), 9.5, PALE, bold, e)
            bx = 168 if k == 0 else W - 248
            say(d, bx, 163.5, "BODY", 7, DIM)
            bar(d, bx, 172, 80, 7, who["life"], (110, 200, 90) if who["life"] > .6 else AMBER, left=k == 0, cells=16)
            say(d, bx, 181, "BLOOD LOST", 7, DIM)
            bar(d, bx, 189, 80, 4, who["blood"], RED, left=k == 0)
            beat(d, bx, 193, 56, 12, c, who["pulse"] / 70)
            say(d, bx + 80, 195, str(who["pulse"]), 9, PALE, mono, "ra")
        d.rectangle([0, 206 * S, W * S, H * S], (30, 10, 8))
        say(d, 5, 208, "  +++  ".join(bout["feed"]), 9.5, AMBER)
        # hurt parts drawn over the picture: thin leaders, as the medics see it
        for q, t, k in ((16, "CLEAR", 0), (-14, "CUT", 1)):
            x, y = brows[k]
            c = (110, 200, 90) if k == 0 else RED
            d.ellipse([(x - 7) * S, (y - 7) * S, (x + 7) * S, (y + 7) * S], outline=c, width=round(.9 * S))
            d.line([((x + (7 if q > 0 else -7)) * S, y * S), ((x + q * 2.2) * S, (y - 22) * S), ((x + q * 3.6) * S, (y - 22) * S)], c, round(.9 * S))
            say(d, x + q * 2.3, y - 32, t, 8, c, anchor="la" if q > 0 else "ra")
        return im

    def tall():
        W, H = TALL[2:]
        im, d = canvas(W, H)
        d.rectangle([0, 0, W * S, 26 * S], (24, 20, 17))
        say(d, 8, 4, bout["title"], 19, PALE)
        say(d, W - 8, 5, bout["clock"], 17, AMBER, mono, "ra")
        d.rectangle([0, 26 * S, W * S, 27.5 * S], AMBER)
        for k, who in enumerate(bout["fighters"]):
            c, y = COLOURS[who["faction"]], 31 + 62 * k
            d.rectangle([4 * S, y * S, (W - 4) * S, (y + 58) * S], tuple(int(q * .15) for q in c))
            pic(im, k, (4, y, 74, y + 58), zoom=1.05)
            d = ImageDraw.Draw(im)
            d.rectangle([74 * S, y * S, 76 * S, (y + 58) * S], c)
            say(d, 82, y + 2, who["name"], 21, PALE)
            say(d, 82, y + 26, "%s  %d-%d" % (who["from"], who["won"], who["lost"]), 10, c)
            bar(d, 82, y + 42, 150, 8, who["life"], (110, 200, 90) if who["life"] > .6 else AMBER, cells=26)
            say(d, W - 12, y + 3, str(who["score"]), 33, c, mono, "ra")
            say(d, W - 12, y + 40, "PAYS " + who["odds"], 12, PALE, bold, "ra")
        say(d, 8, 158, "AFTER THIS", 10, DIM)
        for i, t in enumerate(bout["next"]):
            say(d, 8, 171 + 12 * i, "%d" % (i + 1), 11, AMBER, mono)
            say(d, 22, 171 + 12 * i, t, 11, PALE)
        d.rectangle([0, 209 * S, W * S, H * S], (30, 10, 8))
        say(d, 6, 209.5, bout["feed"][2] + "  +++  " + bout["feed"][3], 8.5, AMBER)
        return im

    def card():
        W, H = CARD[2:]
        im, d = canvas(W, H)
        pic(im, 0, (0, 0, W, 104), zoom=1.15)
        pic(im, 1, (0, 108, W, 212), zoom=1.15)
        d = ImageDraw.Draw(im)
        for k, y in ((0, 82), (1, 190)):
            who = bout["fighters"][k]
            d.rectangle([0, y * S, W * S, (y + 24) * S], (12, 11, 12))
            d.rectangle([0, y * S, 3 * S, (y + 24) * S], COLOURS[who["faction"]])
            say(d, 8, y + 1, who["name"], 19, PALE)
        say(d, W - 8, 95, "V", 22, AMBER, anchor="rm")
        return im
    low = Image.new("RGB", (ROWS, ROWS), (0, 0, 0))
    for area, make in ((WIDE, wide), (TALL, tall), (CARD, card)):
        im = make()
        im.save(os.path.join(a.out, "feed_%dx%d.png" % area[2:]))
        low.paste(im.resize(area[2:], Image.LANCZOS), area[:2])
    # What age did to it: modules of 32 x 20 lamps, each with its own tone, some with a dead stripe, one gone, single lamps stuck.
    px = np.asarray(low).astype(np.float32) / 255
    px = np.clip((px - .02) * 1.05, 0, 1) ** 1.25
    for my in range(0, ROWS, 20):
        for mx in range(0, ROWS, 32):
            b = px[my:my + 20, mx:mx + 32]
            b *= r.uniform(.80, 1.06) * np.array([1, r.uniform(.93, 1.02), r.uniform(.86, 1.04)], np.float32)
            q = r.random()
            if q < .035:
                b[r.randrange(0, 18):][:r.choice((1, 1, 2))] = .0
            elif q < .06:
                b[:, r.randrange(0, 30):][:, :1] *= np.array([1.6, .2, .2], np.float32)
            elif q < .068 and not (my < 160 and mx not in (192, 224, 256, 288)):
                b *= .06
            elif q < .085:
                b *= np.array([.35, 1, 1], np.float32)
    for _ in range(420):
        y, x = r.randrange(ROWS), r.randrange(ROWS)
        px[y, x] = r.choice(([0, 0, 0], [0, 0, 0], [1, .1, .05], [.1, .9, .3], [.2, .3, 1]))
    big = px.repeat(CELL, 0).repeat(CELL, 1)
    dot = np.array([[.50, .72, .72, .28], [.80, 1.12, 1.12, .34], [.80, 1.12, 1.12, .34], [.26, .34, .34, .12]], np.float32)  # a round-ish lamp, a dark mask between
    lit = np.clip(big * np.tile(dot, (ROWS, ROWS))[..., None] * 1.25, 0, 1)
    glass = np.tile(np.where(dot > .6, .055, .012), (ROWS, ROWS)).astype(np.float32)[..., None] * np.array([1, 1, .96], np.float32) + big * .03  # off, it is a dark grid with pale lamps
    for my in range(0, ROWS, 20):
        glass[my * CELL:my * CELL + 1] = .01
        lit[my * CELL:my * CELL + 1] *= .3
    for mx in range(0, ROWS, 32):
        glass[:, mx * CELL:mx * CELL + 1] = .01
        lit[:, mx * CELL:mx * CELL + 1] *= .3
    # dirt and rain marks on the front pane
    seed = np.random.default_rng(5)
    dirt = np.asarray(Image.fromarray((seed.random((64, 256)) * 255).astype(np.uint8)).resize((SIDE, SIDE), Image.BICUBIC)).astype(np.float32) / 255
    drip = np.asarray(Image.fromarray((seed.random((10, 420)) * 255).astype(np.uint8)).resize((SIDE, SIDE), Image.BICUBIC)).astype(np.float32) / 255
    film = np.clip((dirt * .5 + drip * .7 - .62) * 1.8, 0, 1)
    glass = glass * (1 - .4 * film[..., None]) + np.array([.05, .043, .035], np.float32) * (.4 * film[..., None])
    lit *= (1 - .5 * film)[..., None]
    out = lambda n, q: Image.fromarray((np.clip(q, 0, 1) * 255).astype(np.uint8)).save(os.path.join(a.out, n), quality=88, subsampling=0)
    out("VN_Screen_col.jpg", glass ** (1 / 2.2))
    out("VN_Screen_emit.jpg", lit)
    out("VN_Screen_orm.jpg", np.dstack([np.ones((SIDE, SIDE)), .3 + .45 * film, np.zeros((SIDE, SIDE))]).astype(np.float32))
    h = np.tile(dot, (ROWS, ROWS)) * .5
    gx, gy = np.roll(h, -1, 1) - np.roll(h, 1, 1), np.roll(h, -1, 0) - np.roll(h, 1, 0)
    out("VN_Screen_nor.jpg", np.dstack([.5 - gx * .18, .5 + gy * .18, np.full((SIDE, SIDE), .98)]).astype(np.float32))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--faces", action="store_true")
    ap.add_argument("--sheet", action="store_true")
    ap.add_argument("--people")
    ap.add_argument("--bodies")
    ap.add_argument("--emblem", default="/work/emblem")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    bout = json.load(open(DATA))["bout"]
    if a.faces:
        faces(a, bout)
    if a.sheet:
        sheet(a, bout)


if __name__ == "__main__":
    main()
