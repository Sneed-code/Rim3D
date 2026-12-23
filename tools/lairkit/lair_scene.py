"""Lays the insect lair the sim made (simrun --lair-json) out in Blender with the lair kit, for preview pictures and films
(docs/design/insect-lair.md). What is drawn is what the game draws: the sim's own skin, pieces, boulders and creatures.
    import lair_scene; lair = lair_scene.Lair(json, kit); lair.skin(material); lair.pieces(...)
The world's axes are the map's, metres; the hole's middle is the origin across, heights are the map's."""
import json
import math
import os
import random

import bpy
import mathutils


class Lair:
    def __init__(self, path, kit):
        with open(path, encoding="utf-8") as f:
            self.d = json.load(f)
        self.ox, self.oy = (q + 0.5 for q in self.d["hole"])
        self.kit, self.cache, self.missing = kit, {}, set()

    def room(self, kind, nth=0):
        """Middle x, y, z, half length, half width and height of a chamber."""
        r = [q for q in self.d["rooms"] if q[0] == kind][nth]
        return (r[1] - self.ox, r[2] - self.oy, *r[3:7])

    def mesh(self, name, vs, fs, material, smooth=True):
        me = bpy.data.meshes.new(name)
        me.from_pydata(vs, [], fs)
        me.materials.append(material)
        me.polygons.foreach_set("use_smooth", [smooth] * len(fs))
        me.validate()
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o

    def skin(self, material, near=None, reach=60.0):
        for n, b in enumerate(self.d["blocks"]):
            p, i = b["p"], b["i"]
            if not i or (near and math.dist((p[0] - self.ox, p[1] - self.oy), near[:2]) > reach):
                continue
            vs = [(p[k] - self.ox, p[k + 1] - self.oy, p[k + 2]) for k in range(0, len(p), 3)]
            self.mesh(f"lair{n}", vs, [tuple(i[k:k + 3]) for k in range(0, len(i), 3)], material)

    def ground(self, soil, rock=None):
        g = self.d["ground"]
        side = g["w"] + 1
        z = lambda x, y: g["z"][y * side + x]
        at = lambda x, y, h: (x + g["x"] - self.ox, y + g["y"] - self.oy, h)
        vs = [at(x, y, z(x, y)) for y in range(g["h"] + 1) for x in range(side)]
        fs, rs, rf = [], [], []
        high = lambda x, y: g["rock"][y * g["w"] + x] if 0 <= x < g["w"] and 0 <= y < g["h"] else 0.0
        for y in range(g["h"]):
            for x in range(g["w"]):
                if high(x, y) == 0.0 or (rock is None and high(x, y) > 0.0):
                    fs.append((y * side + x, y * side + x + 1, (y + 1) * side + x + 1, (y + 1) * side + x))
        # Rock: tops smooth over the cells round a corner, sides down to the ground where the next cell is open.
        def top(x, y):
            near = [z(cx, cy) + high(cx, cy) for cx in (x - 1, x) for cy in (y - 1, y) if high(cx, cy) > 0]
            return sum(near) / len(near)
        for y in range(g["h"]):
            for x in range(g["w"]):
                if high(x, y) <= 0.0:
                    continue
                base = len(rs)
                rs += [at(cx, cy, top(cx, cy)) for cx, cy in ((x, y), (x + 1, y), (x + 1, y + 1), (x, y + 1))]
                rf.append((base, base + 1, base + 2, base + 3))
                for nx, ny, a, b in ((x - 1, y, (x, y + 1), (x, y)), (x + 1, y, (x + 1, y), (x + 1, y + 1)), (x, y - 1, (x, y), (x + 1, y)), (x, y + 1, (x + 1, y + 1), (x, y + 1))):
                    if high(nx, ny) != 0.0:
                        continue
                    low = [z(*q) for q in (a, b)]
                    base = len(rs)
                    rs += [at(*a, low[0]), at(*b, low[1]), at(*b, top(*b)), at(*a, top(*a))]
                    rf.append((base, base + 1, base + 2, base + 3))
        lid = self.d["lid"]
        lv = [(lid[k] - self.ox, lid[k + 1] - self.oy, lid[k + 2]) for k in range(0, len(lid), 3)]
        self.mesh("lid", lv, [(k, k + 1, k + 2) for k in range(0, len(lv), 3)], soil, False)
        self.mesh("ground", vs, fs, soil)
        if rock:
            self.mesh("rock", rs, rf, rock)

    def load(self, name, path):
        if name not in self.cache:
            self.cache[name] = None
            if os.path.isfile(path):
                had = set(bpy.data.objects)
                bpy.ops.import_scene.gltf(filepath=path)
                new = [o for o in bpy.data.objects if o not in had]
                o = next(q for q in new if q.type == "MESH")
                me = o.data
                me.transform(o.matrix_world)
                for q in new:
                    bpy.data.objects.remove(q)
                self.cache[name] = me
            else:
                self.missing.add(name)
        return self.cache[name]

    def put(self, me, x, y, z, yaw, across, up):
        o = bpy.data.objects.new(me.name, me)
        bpy.context.scene.collection.objects.link(o)
        o.location = (x, y, z)
        o.rotation_euler = (0, 0, math.radians(yaw))
        o.scale = (across, across, up)
        return o

    def pieces(self, near=None, reach=40.0, lamp=22.0, colour=(1.0, 0.62, 0.22), lamps=14):
        """The kit's pieces, and a lamp in the pods nearest to `near`, as the game has them."""
        n, pods = 0, []
        for name, x, y, z, yaw, across, up, _ in self.d["pieces"]:
            x, y = x - self.ox, y - self.oy
            if near and math.dist((x, y), near[:2]) > reach:
                continue
            me = self.load(name, os.path.join(self.kit, name, name + ".glb"))
            if me:
                self.put(me, x, y, z, yaw, across, up)
                n += 1
            if "_glow_" in name:
                r = math.radians(yaw)
                pods.append((x + 0.45 * math.sin(r), y - 0.45 * math.cos(r), z + 0.25))
        if near:
            pods.sort(key=lambda p: math.dist(p[:len(near)], near))
        for p in pods[:lamps]:
            light = bpy.data.lights.new("pod", "POINT")
            light.energy, light.color, light.shadow_soft_size = lamp, colour, 0.14
            o = bpy.data.objects.new("pod", light)
            o.location = p
            bpy.context.scene.collection.objects.link(o)
        return n

    def boulders(self, meshes):
        for i, (_, x, y, z, yaw, across, up, _room) in enumerate(self.d["boulders"]):
            me = meshes[i % len(meshes)]
            co = [v.co for v in me.vertices]
            lo = mathutils.Vector(min(c[a] for c in co) for a in range(3))
            hi = mathutils.Vector(max(c[a] for c in co) for a in range(3))
            fit = 1.0 / max(hi.x - lo.x, hi.y - lo.y)
            o = self.put(me, x - self.ox, y - self.oy, z, yaw, fit * across, fit * up)
            o.location.z -= (lo.z + hi.z) / 2 * fit * up
            o.rotation_euler = (random.Random(i).uniform(-0.5, 0.5), random.Random(i + 50).uniform(-0.5, 0.5), math.radians(yaw))
