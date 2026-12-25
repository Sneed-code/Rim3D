"""Lays a cave the sim made (simrun --dress-json) out in Blender with the cave kit, for preview pictures and films.
    import cave_scene; cave_scene.build(land_json, kit_folder, (x0, y0, x1, y1))
The world's origin is the map's (x0, y0, water level); left and right are the sim's (the game's view is mirrored)."""
import json
import math
import os

import bpy
import mathutils

CEILING = 4.0


def _import(kit, name, cache):
    if name not in cache:
        path = os.path.join(kit, name, name + ".glb")
        if not os.path.isfile(path):
            cache[name] = None
            return None
        had = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        new = [o for o in bpy.data.objects if o not in had]
        o = next(q for q in new if q.type == "MESH")
        me = o.data
        me.transform(o.matrix_world)
        for q in new:
            bpy.data.objects.remove(q)
        cache[name] = me
    return cache[name]


class Cave:
    def __init__(self, path, kit, box):
        with open(path, encoding="utf-8") as f:
            self.d = json.load(f)
        self.x0, self.y0, self.x1, self.y1 = box
        self.hollow = {tuple(q) for q in self.d["hollow"]}
        self.base = self.cell(self.x0 + (self.x1 - self.x0) // 2, self.y0 + (self.y1 - self.y0) // 2)[0]
        self.kit, self.cache, self.missing = kit, {}, set()

    def cell(self, x, y):
        return self.d["cells"][(y - self.d["y"]) * self.d["w"] + x - self.d["x"]]

    def rock(self, x, y):
        c = self.cell(x, y)
        return c[2] == 3

    def ground(self, x, y):
        """The floor's height at a world place, smooth between cells (metres, from the scene's zero)."""
        gx, gy = x + self.x0 - 0.5, y + self.y0 - 0.5
        ix, iy = math.floor(gx), math.floor(gy)
        fx, fy = gx - ix, gy - iy
        total = weight = 0.0
        for dx, wx in ((0, 1 - fx), (1, fx)):
            for dy, wy in ((0, 1 - fy), (1, fy)):
                if not self.rock(ix + dx, iy + dy):
                    w = wx * wy + 1e-6
                    total += w * self.cell(ix + dx, iy + dy)[0]
                    weight += w
        return total / weight - self.base if weight else 0.0

    def shell(self, material):
        """The plain walls, floor and ceiling the game draws behind the kit."""
        vs, fs = [], []

        def quad(*p):
            fs.append(tuple(range(len(vs), len(vs) + 4)))
            vs.extend(p)
        for y in range(self.y0, self.y1):
            for x in range(self.x0, self.x1):
                if self.rock(x, y):
                    continue
                u, v = x - self.x0, y - self.y0
                g = [self.ground(u + a, v + b) for a, b in ((0, 0), (1, 0), (1, 1), (0, 1))]
                c = [(u, v), (u + 1, v), (u + 1, v + 1), (u, v + 1)]
                quad(*[(q[0], q[1], h) for q, h in zip(c, g)])
                roofed = (x, y) in self.hollow
                if roofed:
                    quad(*[(q[0], q[1], h + CEILING) for q, h in list(zip(c, g))[::-1]])
                for i, (dx, dy) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))):
                    j = (i + 1) % 4
                    side = self.rock(x + dx, y + dy)
                    top = CEILING if roofed else max(CEILING + 0.5, self.cell(x + dx, y + dy)[1] - self.cell(x, y)[0])
                    if side:
                        quad((*c[i], g[i]), (*c[j], g[j]), (*c[j], g[j] + top), (*c[i], g[i] + top))
                    elif not roofed and (x + dx, y + dy) in self.hollow:
                        quad((*c[i], g[i] + CEILING), (*c[j], g[j] + CEILING), (*c[j], g[j] + CEILING + 5), (*c[i], g[i] + CEILING + 5))
        me = bpy.data.meshes.new("shell")
        me.from_pydata(vs, [], fs)
        me.materials.append(material)
        o = bpy.data.objects.new("shell", me)
        bpy.context.scene.collection.objects.link(o)

    def pieces(self, skip=()):
        n = self.d["procNames"]
        count = 0
        for p in self.d["proc"]:
            name = n[p[0]]
            x, y = p[6] - self.x0, p[7] - self.y0
            if name in skip or not (-1 < x < self.x1 - self.x0 + 1 and -1 < y < self.y1 - self.y0 + 1):
                continue
            me = _import(self.kit, name, self.cache)
            if me is None:
                self.missing.add(name)
                continue
            o = bpy.data.objects.new(name, me)
            bpy.context.scene.collection.objects.link(o)
            turn = mathutils.Matrix.Rotation(math.radians(p[9]), 4, "Z") @ mathutils.Matrix.Rotation(math.radians(p[11]), 4, "Y") @ mathutils.Matrix.Rotation(math.radians(p[10]), 4, "X")
            o.matrix_world = mathutils.Matrix.Translation((x, y, p[8] - self.base)) @ turn @ mathutils.Matrix.Diagonal((p[12] * (-1 if p[1] & 1 else 1), p[13], p[14], 1))
            count += 1
        return count

    def water(self, material):
        for y in range(self.y0, self.y1):
            for x in range(self.x0, self.x1):
                if self.cell(x, y)[2] in (0, 7):
                    u, v = x - self.x0, y - self.y0
                    z = self.cell(x, y)[0] - self.base + 0.16
                    me = bpy.data.meshes.new("water")
                    me.from_pydata([(u, v, z), (u + 1, v, z), (u + 1, v + 1, z), (u, v + 1, z)], [], [(0, 1, 2, 3)])
                    me.materials.append(material)
                    bpy.context.scene.collection.objects.link(bpy.data.objects.new("water", me))
