"""The film and the pictures of the dungeon monsters (docs/design/dungeon-monsters.md): the game's own bodies, sheets and movements on plain ground, a
person for size, their fall by the game's own rule for loose things (limp.py's run of it), their own sounds.

  python3 tools/monsters/film_den.py <folder of body folders> frames <shot> <part> <parts> <out folder> [WxH samples]
  ... still <shot> <seconds> <out.jpg> [WxH samples]
  ... look <who[:coat]> <clip> <seconds> <out.jpg> <WxH> <samples> "eye;look;lens" ...      one body from any sides
  ... cut <out folder> <out.mp4> <shot> ...                                                 with sound

A body that falls limp needs <folder>/<who>/limp.out (limp.py)."""
import glob
import json
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(HERE, "../party_line"))
from drool import Wet  # noqa: E402
from rig import Rig  # noqa: E402

FPS, OWN = 24, 60
ROOT, JOB = sys.argv[1:3]
MODEL = {"Huntsman": "SpiderHuntsman", "Widow": "SpiderWidow", "Pale": "SpiderPale"}
# How the light goes through a metre of each slime: its colour, how much it takes away, how cloudy, how it bends.
SLIME = {"SlimeCube": ((0.50, 0.93, 0.58), 0.9, 0.08, 1.12), "SlimeOoze": ((0.86, 0.72, 0.16), 2.6, 0.4, 1.14),
         "SlimeCube:amber": ((0.96, 0.62, 0.20), 1.0, 0.1, 1.12), "SlimeOoze:rose": ((0.92, 0.36, 0.42), 2.4, 0.4, 1.14), "SlimeOoze:blue": ((0.24, 0.58, 0.92), 2.2, 0.4, 1.14)}


def ease(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def blend(a, b, k):
    """Between two poses, all bones at once: straight across, then made square again. Good for frames and stances that lie close."""
    m = a * (1 - k) + b * k
    x = m[..., 0] / np.linalg.norm(m[..., 0], axis=-1, keepdims=True)
    y = m[..., 1] - x * (x * m[..., 1]).sum(-1, keepdims=True)
    y /= np.linalg.norm(y, axis=-1, keepdims=True)
    return np.stack((x, y, np.cross(x, y)), -1)


class Beast:
    """One of them in a shot. does: [(from second, clip)]; way: (from, to, seconds) it goes along, or where it stands; yaw: which way it faces, 0 at the viewer."""

    def __init__(self, who, does, at=(0, 0), way=None, yaw=0.0, size=1.0, fall=None, comes=0.0):
        self.key, (self.who, _, self.coat) = who, who.partition(":")
        self.folder = f"{ROOT}/{self.who}"
        self.rig, self.moves = Rig(self.folder, self.who), np.load(f"{self.folder}/Moves.npz")
        self.does, self.at, self.way, self.yaw, self.size, self.fall, self.comes = does, np.array(at, float), way, yaw, size, fall, comes
        self.rows = self.fallen() if fall is not None else None
        places = f"{self.folder}/Drool.json"
        self.wet, self.wet_at = Wet(self.rig, json.load(open(places))["places"], size, 5) if os.path.exists(places) else None, -20.0

    def clip(self, name, t):
        G, J = self.moves[name + "_G"], self.moves[name + "_J"]
        f = t * OWN
        f = f % (len(G) - 1) if name in ("Idle", "Walk", "Run") else min(max(f, 0), len(G) - 1)
        a = int(f)
        b = min(a + 1, len(G) - 1)
        return blend(G[a].astype(float), G[b].astype(float), f - a), J[a] * (1 - f + a) + J[b] * (f - a)

    def pose(self, t):
        i = max(0, sum(q[0] <= t for q in self.does) - 1)
        G, J = self.clip(self.does[i][1], t - self.does[i][0])
        k = ease((t - self.does[i][0]) / 0.18)
        if i and k < 1:
            g, j = self.clip(self.does[i - 1][1], t - self.does[i - 1][0])
            G, J = blend(g, G, k), j * (1 - k) + J * k
        return G, J

    def where(self, t):
        if not self.way:
            return self.at, self.yaw
        a, b, long = np.array(self.way[0], float), np.array(self.way[1], float), self.way[2]
        k = min(max(t / long, 0.0), 1.0)
        d = b - a
        goes = math.degrees(math.atan2(d[0], -d[1]))
        return a + d * k, goes + ((self.yaw - goes + 180) % 360 - 180) * ease((t - long + 0.25) / 0.5)

    def fallen(self):
        """Its fall from Idle's first moment (film_float.py reads the same file)."""
        part_of = json.load(open(self.folder + "/limp.out.parts"))
        order = self.folder + "/limp.out.names"
        place = {n: i for i, n in enumerate(json.load(open(order)))} if os.path.exists(order) else self.rig.at
        rows, worn, on = {}, {}, False
        for line in open(self.folder + "/limp.out"):
            w = line.split()
            if not w:
                continue
            if w[0] == "take":
                on = w[1].endswith(".still")
            elif on and w[0] == "worn":
                worn.setdefault(int(w[1]), {})[int(w[2])] = [float(q) for q in w[3:10]]
            elif on:
                rows.setdefault(int(w[1]), {})[int(w[0].split(".")[1]) if "." in w[0] else 0] = [float(q) for q in w[2:9]]
        out = []
        for f in sorted(rows):
            G, J = np.empty((len(part_of), 3, 3)), np.empty((len(part_of), 3))
            for b, n in enumerate(self.rig.names):
                x, y, z, i, j, k, w = worn.get(f, {}).get(place[n]) or rows[f][part_of[place[n]]]
                G[b] = [[1 - 2 * (j * j + k * k), 2 * (i * j - k * w), 2 * (i * k + j * w)], [2 * (i * j + k * w), 1 - 2 * (i * i + k * k), 2 * (j * k - i * w)], [2 * (i * k - j * w), 2 * (j * k + i * w), 1 - 2 * (i * i + j * j)]]
                J[b] = G[b] @ self.rig.head[b] + (x, y, z)
            out.append((G, J))
        d = self.clip("Idle", 0.0)[0][0] @ out[0][0][0].T                      # limp.py lets it fall facing its own way
        turn = math.atan2(d[1, 0] - d[0, 1], d[0, 0] + d[1, 1])
        Q = np.array([(math.cos(turn), -math.sin(turn), 0), (math.sin(turn), math.cos(turn), 0), (0, 0, 1)])
        off = self.clip("Idle", 0.0)[1][0] - Q @ out[0][1][0]
        return [(Q @ G, J @ Q.T + off * (1, 1, 0)) for G, J in out]

    def moment(self, t):
        at, yaw = self.where(t)
        c, s = math.cos(math.radians(yaw - 90)), math.sin(math.radians(yaw - 90))          # its clips look along x
        Q = np.array([(c, -s, 0), (s, c, 0), (0, 0, 1)])
        if self.fall is not None and t >= self.fall:
            G, J = self.rows[min(round((t - self.fall) * FPS), len(self.rows) - 1)]
            k = ease((t - self.fall) / 0.25)
            if k < 1:
                g, j = self.pose(t)
                G, J = blend(g, G, k), j * (1 - k) + J * k
        else:
            G, J = self.pose(t)
        return Q @ G, (J @ Q.T) * self.size + (*at, 0)

    def make(self):
        import bpy
        d = self.rig
        me = bpy.data.meshes.new(self.key)
        me.from_pydata(d.P.tolist(), [], d.F.tolist())
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.uv_layers.new(name="UV").data.foreach_set("uv", d.d["UV"][d.F.ravel()].astype(np.float32).ravel())
        me.polygons.foreach_set("material_index", d.d["slot"])
        for tag in ("Skin", "Hard"):
            me.materials.append(self.paint(tag))
        self.o = bpy.data.objects.new(self.key, me)
        bpy.context.scene.collection.objects.link(self.o)

    def paint(self, tag):
        import bpy
        m = bpy.data.materials.new(tag)
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")

        def tex(what):
            other = f"{self.folder}/T_{self.who}_{self.coat}_{tag}_{what}.png"
            file = other if self.coat and os.path.exists(other) else f"{self.folder}/T_{self.who}_{tag}_{what}.png"
            if not os.path.exists(file):
                return None
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(file, check_existing=True)
            if what not in ("BaseColor", "Glow"):
                n.image.colorspace_settings.name = "Non-Color"
            return n.outputs[0]
        for what, into in (("BaseColor", "Base Color"), ("Rough", "Roughness"), ("Metal", "Metallic")):
            if tex_ := tex(what):
                t.links.new(tex_, p.inputs[into])
        n = t.nodes.new("ShaderNodeNormalMap")
        t.links.new(tex("Normal"), n.inputs["Color"])
        t.links.new(n.outputs[0], p.inputs["Normal"])
        if tag == "Skin" and self.key in SLIME:                       # the game's own see-through skin (JellyArt.h), with the light followed
            tint, take, cloud, bends = SLIME[self.key]
            p.inputs["Transmission Weight"].default_value, p.inputs["IOR"].default_value = 0.93, bends
            hue = t.nodes.new("ShaderNodeMix")
            hue.data_type, hue.inputs[0].default_value = "RGBA", 0.75
            t.links.new(tex("BaseColor"), hue.inputs[6])
            hue.inputs[7].default_value = (1, 1, 1, 1)
            t.links.new(hue.outputs[2], p.inputs["Base Color"])
            a, b, both = t.nodes.new("ShaderNodeVolumeAbsorption"), t.nodes.new("ShaderNodeVolumeScatter"), t.nodes.new("ShaderNodeAddShader")
            a.inputs["Color"].default_value = b.inputs["Color"].default_value = (*tint, 1)
            a.inputs["Density"].default_value, b.inputs["Density"].default_value = take, cloud
            out = next(q for q in t.nodes if q.type == "OUTPUT_MATERIAL")
            t.links.new(a.outputs[0], both.inputs[0]), t.links.new(b.outputs[0], both.inputs[1]), t.links.new(both.outputs[0], out.inputs["Volume"])
            clear, path, pick = t.nodes.new("ShaderNodeBsdfTransparent"), t.nodes.new("ShaderNodeLightPath"), t.nodes.new("ShaderNodeMixShader")
            clear.inputs[0].default_value = (*[0.45 + 0.5 * x for x in tint], 1)
            t.links.new(path.outputs["Is Shadow Ray"], pick.inputs[0]), t.links.new(p.outputs[0], pick.inputs[1]), t.links.new(clear.outputs[0], pick.inputs[2]), t.links.new(pick.outputs[0], out.inputs["Surface"])
        elif tag == "Skin" and self.who.startswith("Mind"):
            p.inputs["Subsurface Weight"].default_value, p.inputs["Subsurface Scale"].default_value = 0.2, 0.010
            p.inputs["Subsurface Radius"].default_value = (1.0, 0.32, 0.17)
        return m

    def put(self, t):
        self.o.hide_render = t < self.comes
        G, J = self.moment(max(t, self.comes))
        r = self.rig
        p = sum(r.W[:, k, None] * (J[r.I[:, k]] + np.einsum("nij,nj->ni", G[r.I[:, k]], r.P - r.head[r.I[:, k]]) * self.size) for k in range(4))
        self.o.data.vertices.foreach_set("co", p.astype(np.float32).ravel())
        self.o.data.update()

    def slaver(self, t):
        """The drool as it hangs at this moment (docs/design/drool.md), worked out from long before: what lies shut in wait is dry."""
        if self.wet is None:
            return
        import bpy
        while self.wet_at < t - 1e-6:
            self.wet_at = min(t, self.wet_at + 1 / 72)
            now = next((c for q, c in self.does[::-1] if q <= max(self.wet_at, 0)), "Idle")
            self.wet.step(1 / 72, *self.moment(max(self.wet_at, 0.0)), 0.0 if now == "Lurk" or self.fall is not None and self.wet_at >= self.fall else 0.8)
        if getattr(self, "spit", None):
            bpy.data.objects.remove(self.spit)
            self.spit = None
        P, F = self.wet.mesh()
        if len(P):
            me = bpy.data.meshes.new("drool")
            me.from_pydata(P.tolist(), [], F.tolist())
            me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
            m = bpy.data.materials.get("spittle")
            if m is None:
                m = bpy.data.materials.new("spittle")
                p = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED")
                p.inputs["Base Color"].default_value = (0.86, 0.88, 0.80, 1)
                p.inputs["Roughness"].default_value, p.inputs["IOR"].default_value, p.inputs["Transmission Weight"].default_value = 0.04, 1.36, 0.80
            me.materials.append(m)
            self.spit = bpy.data.objects.new("drool", me)
            bpy.context.scene.collection.objects.link(self.spit)


def goes(who, clip="Run"):
    m = np.load(f"{ROOT}/{who}/Moves.npz")
    return dict(zip((str(n) for n in m["names"]), m["paces"]))[clip]


# shot: seconds, who does what, camera from and to, what it looks at (from, to), lens, where somebody stands, cries [(second, cue)]
SHOTS = {
    "chest": lambda: dict(seconds=4.4, who=[Beast("MimicChest", [(-9, "Lurk"), (1.1, "Spring"), (2.55, "Roar")], yaw=24)], eye=((1.5, -3.5, 1.45), (1.2, -3.3, 1.25)), to=((0, 0, 0.55), (0, 0, 0.75)), lens=32, cries=[(2.5, "Mimic_Effort")]),
    "huntsman": lambda: dict(seconds=3.2, who=[Beast("Huntsman", [(0, "Run"), (0.95, "AttackBite"), (2.3, "Idle")], way=((-2.2, 7.4), (0, 0), 7.72 / goes("Huntsman")), yaw=8)], eye=((1.5, -4.2, 0.95), (1.3, -4.1, 0.85)), to=((-0.7, 1.5, 0.5), (0, 0, 0.55)), lens=27, cries=[(0.9, "Spider_Effort")]),
    "widow": lambda: dict(seconds=3.4, who=[Beast("Widow", [(0, "Walk"), (1.5, "AttackL"), (2.6, "Roar")], way=((2.0, 0.7), (0, 0), 2.12 / goes("Widow", "Walk")), yaw=16)], eye=((1.4, -3.6, 1.25), (1.0, -3.7, 1.05)), to=((0.4, 0, 0.6), (0, 0, 0.65)), lens=30, cries=[(1.45, "Spider_Effort")]),
    "cube": lambda: dict(seconds=4.2, who=[Beast("SlimeCube", [(0, "Walk"), (1.9, "AttackBite")], way=((-1.1, 1.8), (0, 0), 2.11 / goes("SlimeCube", "Walk")), yaw=20)], eye=((2.3, -5.4, 1.55), (1.9, -5.2, 1.45)), to=((-0.2, 0.3, 0.95), (0, 0, 0.95)), lens=30, cries=[(0.1, "Slime_Idle"), (1.85, "Slime_Effort")]),
    "ooze": lambda: dict(seconds=2.8, who=[Beast("SlimeOoze:blue", [(0, "Run"), (1.0, "AttackL")], way=((2.3, 2.3), (0, 0), 3.25 / goes("SlimeOoze")), yaw=-14)], eye=((-1.7, -4.4, 1.35), (-1.4, -4.3, 1.2)), to=((0.4, 0.5, 0.55), (0, 0, 0.55)), lens=29, cries=[(0.95, "Slime_Effort")]),
    "leech": lambda: dict(seconds=5.2, who=[Beast("Mindleech", [(-2.0, "Idle"), (1.6, "AttackL"), (3.2, "AttackBite"), (4.2, "Idle")], yaw=16)], eye=((1.35, -3.3, 1.62), (0.75, -2.7, 1.62)), to=((0, 0, 1.12), (0, 0, 1.36)), lens=36, cries=[(0.2, "Leech_Idle"), (3.15, "Leech_Effort")]),
    "elder": lambda: dict(seconds=4.2, who=[Beast("MindElder", [(0, "Walk"), (2.8, "Roar")], way=((-1.5, 2.5), (0, 0), 2.92 / goes("MindElder", "Walk")), yaw=8)], eye=((1.5, -3.9, 1.45), (1.0, -3.3, 1.45)), to=((-0.6, 0.6, 1.0), (0, 0, 1.15)), lens=33, cries=[]),
    "husk": lambda: dict(seconds=2.6, who=[Beast("MindHusk:ashen", [(0, "Run"), (1.7, "AttackL")], way=((-4.6, 2.2), (0, 0), 5.10 / goes("MindHusk")), yaw=30)], eye=((1.2, -4.3, 1.3), (1.3, -3.9, 1.25)), to=((-1.0, 0.6, 0.95), (0, 0, 1.0)), lens=30, cries=[(1.65, "Leech_Effort")]),
    "tar": lambda: dict(seconds=4.4, who=[Beast("SlimeTar", [(0, "Walk"), (2.2, "Attack"), (3.7, "Idle")], way=((0.9, 1.7), (0, 0), 1.92 / goes("SlimeTar", "Walk")), yaw=-16)], eye=((-1.9, -4.7, 1.5), (-1.5, -4.4, 1.35)), to=((0.3, 0.4, 0.8), (0, 0, 0.85)), lens=30, cries=[(2.2, "Slime_Effort")]),
    "crate": lambda: dict(seconds=2.4, who=[Beast("MimicCrate:navy", [(0, "Run"), (1.3, "AttackBite")], way=((3.4, 4.2), (0, 0), 5.40 / goes("MimicCrate")), yaw=-14)], eye=((-1.5, -4.3, 1.4), (-1.3, -4.0, 1.25)), to=((0.7, 0.9, 0.6), (0, 0, 0.65)), lens=30, cries=[(1.25, "Mimic_Effort")]),
    "falls": lambda: dict(seconds=3.4, who=[Beast("Pale", [(0, "Idle")], yaw=22, fall=0.5)], eye=((1.6, -4.3, 1.5), (1.4, -4.2, 1.2)), to=((0, 0, 0.75), (0, 0, 0.35)), lens=29, cries=[(0.45, "Spider_Hurt"), (0.7, "Spider_Death")]),
    "robe": lambda: dict(seconds=3.6, who=[Beast("Mindleech", [(0, "Idle")], yaw=20, fall=0.5)], eye=((1.5, -3.9, 1.6), (1.2, -3.6, 1.2)), to=((0, 0, 0.95), (0, 0, 0.3)), lens=30, cries=[(0.45, "Leech_Hurt"), (0.65, "Leech_Death")]),
    "splits": lambda: dict(seconds=4.6, who=[Beast("SlimeCube:amber", [(0, "Idle"), (0.5, "Death")], yaw=18), Beast("SlimeCube:amber", [(0, "Idle"), (2.5, "Walk")], way=((0.35, 0.1), (1.6, -1.3), 3.6), yaw=40, size=0.5, comes=1.2), Beast("SlimeCube:amber", [(0, "Walk")], way=((-0.4, 0.1), (-1.6, -1.1), 3.4), yaw=-30, size=0.5, comes=1.2)],
                             eye=((1.0, -5.6, 1.8), (0.8, -5.4, 1.6)), to=((0, 0, 0.8), (0, -0.2, 0.45)), lens=30, cries=[(0.45, "Slime_Hurt"), (0.55, "Slime_Death")]),
    "all": lambda: dict(seconds=2.0, who=[Beast("MimicChest", [(0, "Idle")], (-5.6, 0.0), yaw=22), Beast("Huntsman", [(0, "Idle")], (-3.1, 0.9), yaw=14), Beast("Widow:bone", [(0, "Idle")], (-0.4, 0.3), yaw=6), Beast("SlimeCube", [(0, "Idle")], (2.5, 1.2), yaw=-12), Beast("Mindleech", [(0, "Idle")], (4.4, -0.4), yaw=-14), Beast("MindElder", [(1, "Idle")], (5.6, 0.2), yaw=-20),
                                              Beast("SlimeOoze:rose", [(0, "Idle")], (7.5, 0.8), yaw=-24)], man=(-1.9, -1.0), eye=((1.0, -12.5, 1.75),) * 2, to=((1.0, 0, 1.0),) * 2, lens=29, cries=[]),
}


def light_up(size, samples):
    import bpy
    import show_onlooker as show
    show.stage(1.0)
    show.setup(size, samples)
    c = bpy.context.scene.cycles
    c.max_bounces, c.transmission_bounces, c.transparent_max_bounces, c.denoising_prefilter = 8, 8, 8, "FAST"
    c.volume_bounces = 0
    return show


def picture(shot, times, out, size, samples):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = SHOTS[shot]()
    show = light_up(size, samples)
    for b in s["who"]:
        b.make()
    if "man" in s:
        show.person(*s["man"])
    os.makedirs(out, exist_ok=True)
    for t in times:
        file = f"{out}/{shot}_{round(t * FPS):04d}.jpg"
        if os.path.exists(file):
            continue
        for b in s["who"]:
            b.put(t)
            b.slaver(t)
        k = ease(t / s["seconds"])
        eye, to = (tuple(np.array(s[q][0]) * (1 - k) + np.array(s[q][1]) * k) for q in ("eye", "to"))
        show.camera(eye, to, s["lens"])
        bpy.context.scene.render.filepath = file
        bpy.ops.render.render(write_still=True)
        print(file, flush=True)


def looked(who, clip, seconds, out, size, samples, *views):
    import bpy
    from PIL import Image
    bpy.ops.wm.read_factory_settings(use_empty=True)
    b = Beast(who, [(0, clip)])
    show = light_up(size, samples)
    b.make()
    b.put(seconds)
    b.slaver(seconds)
    made = []
    for i, v in enumerate(views):
        eye, to, lens = v.split(";")
        show.camera(tuple(map(float, eye.split(","))), tuple(map(float, to.split(","))), float(lens))
        bpy.context.scene.render.filepath = f"{out}.{i}.jpg"
        bpy.ops.render.render(write_still=True)
        made.append(Image.open(f"{out}.{i}.jpg").convert("RGB"))
    w, h = made[0].size
    across = 2 if len(made) > 2 else len(made)
    sheet = Image.new("RGB", (w * across, h * -(-len(made) // across)))
    for i, im in enumerate(made):
        sheet.paste(im, (w * (i % across), h * (i // across)))
        os.remove(f"{out}.{i}.jpg")
    sheet.save(out, quality=92)


def cut(folder, out, *shots):
    import soundfile as sf
    root, rate = os.path.join(HERE, "../.."), 48000
    imports = {i["model"]: i for i in json.load(open(root + "/assets/animal_art.json"))["imports"]}
    lines, heard, at = [], [], 0.0
    for shot in shots:
        files = sorted(glob.glob(f"{folder}/{shot}_[0-9][0-9][0-9][0-9].jpg"))
        s = SHOTS[shot]()
        lines += [f"file '{os.path.abspath(f)}'\nduration {1 / FPS}" for f in files]
        heard += [(at + t, cue, 0.9) for t, cue in s["cries"]]
        for b in s["who"]:
            sounds, loud = imports[MODEL.get(b.who, b.who)]["sounds"], 0.9 if b.size > 0.7 else 0.5
            for i, (begins, clip) in enumerate(b.does):
                ends = b.does[i + 1][0] if i + 1 < len(b.does) else s["seconds"]
                if b.fall is not None:
                    ends = min(ends, b.fall)
                long = (len(b.moves[clip + "_G"]) - 1) / OWN
                role = "Gallop" if clip == "Run" else clip
                for q in (q for q in sounds if q["role"] == role):
                    t = begins + q["t"]
                    while t < ends:
                        if t >= max(0, b.comes):
                            heard.append((at + t, q["cue"], loud * (0.55 if q["cue"].endswith(("_Step", "_Ooze")) else 1.0)))
                        if clip not in ("Walk", "Run"):
                            break
                        t += long
        at += len(files) / FPS
    track, turn = np.zeros((int((at + 0.2) * rate), 2), np.float32), {}
    for t, name, loud in heard:
        takes = sorted(glob.glob(f"{root}/game/Content/Rim3D/Sounds/cues/{name}/*.wav"))
        assert takes, name
        turn[name] = turn.get(name, -1) + 1
        d, sr = sf.read(takes[turn[name] % len(takes)], dtype="float32", always_2d=True)
        d = d.mean(1)
        d = np.interp(np.arange(round(len(d) * rate / sr)) * sr / rate, np.arange(len(d)), d)[:max(0, len(track) - int(t * rate))]
        track[int(t * rate):int(t * rate) + len(d)] += (d * loud)[:, None]
    track *= 0.9 / max(0.9, np.abs(track).max())
    sf.write(out + ".wav", track, rate)
    open(out + ".txt", "w").write("\n".join(lines))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", out + ".txt", "-i", out + ".wav", "-r", str(FPS), "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags", "+faststart", out], check=True)
    os.remove(out + ".txt"), os.remove(out + ".wav")


if JOB == "frames":
    NAME, PART, PARTS, OUT, *MORE = sys.argv[3:]
    picture(NAME, [f / FPS for f in range(round(SHOTS[NAME]()["seconds"] * FPS))][int(PART)::int(PARTS)], OUT, MORE[0] if MORE else "960x540", int(MORE[1]) if len(MORE) > 1 else 20)
elif JOB == "still":
    NAME, WHEN, OUT, *MORE = sys.argv[3:]
    picture(NAME, [round(float(WHEN) * FPS) / FPS], OUT + ".d", MORE[0] if MORE else "960x540", int(MORE[1]) if len(MORE) > 1 else 20)
    os.replace(glob.glob(OUT + ".d/*.jpg")[0], OUT)
    os.rmdir(OUT + ".d")
elif JOB == "look":
    WHO, CLIP, WHEN, OUT, SIZE, SAMPLES, *VIEWS = sys.argv[3:]
    looked(WHO, CLIP, float(WHEN), OUT, SIZE, int(SAMPLES), *VIEWS)
elif JOB == "cut":
    cut(*sys.argv[3:])
