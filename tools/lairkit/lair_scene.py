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

    def hide(self, folder, tile=2.4):
        """The hive's hide as the game's material draws it: the baked square from three sides, and what each point is (rope, slime)."""
        made = []
        for film in (False, True):
            m = bpy.data.materials.new("film" if film else "hide")
            m.use_nodes = True
            n, link = m.node_tree.nodes, m.node_tree.links.new
            b = n["Principled BSDF"]
            co = n.new("ShaderNodeTexCoord").outputs["Object"]

            def tex(kind, space, size=tile):
                mp, x = n.new("ShaderNodeMapping"), n.new("ShaderNodeTexImage")
                mp.inputs["Scale"].default_value = (1 / size,) * 3
                x.projection, x.projection_blend = "BOX", 0.35
                x.image = bpy.data.images.load(os.path.join(folder, f"Hide_{kind}.png"), check_existing=True)
                x.image.colorspace_settings.name = space
                link(co, mp.inputs[0])
                link(mp.outputs[0], x.inputs[0])
                return x.outputs[0]

            def mix(f, a, c, kind="MIX"):
                q = n.new("ShaderNodeMix")
                q.data_type, q.blend_type = "RGBA", kind
                for k, z in ((0, f), (6, a), (7, c)):
                    if hasattr(z, "links"):
                        link(z, q.inputs[k])
                    else:
                        q.inputs[k].default_value = z
                return q.outputs[2]

            def split(c):
                q = n.new("ShaderNodeSeparateColor")
                link(c, q.inputs[0])
                return q.outputs

            def number(op, a, c):
                q = n.new("ShaderNodeMath")
                q.operation, q.use_clamp = op, True
                for k, z in ((0, a), (1, c)):
                    if hasattr(z, "links"):
                        link(z, q.inputs[k])
                    else:
                        q.inputs[k].default_value = z
                return q.outputs[0]
            at = n.new("ShaderNodeAttribute")
            at.attribute_name = "grown"
            thick, rope, wet = split(at.outputs["Color"])[:3]
            data = split(tex("Data", "Non-Color"))
            fine = split(tex("Data", "Non-Color", tile / 4.3))  # the same grain again, small: pores and threads close by
            colour = tex("Color", "sRGB")
            colour = mix(0.75, colour, mix(1.0, colour, mix(fine[1], (0.55, 0.52, 0.50, 1), (1.45, 1.42, 1.38, 1)), "MULTIPLY"))
            colour = mix(number("MULTIPLY", rope, 0.45), colour, mix(1.0, colour, (2.0, 1.55, 1.35, 1), "MULTIPLY"))
            pool = number("MULTIPLY", wet, number("SUBTRACT", 1.35, data[1]))  # slime lies in the hollows, cords stand out of it
            colour = mix(number("MULTIPLY", pool, 0.62), colour, (0.115, 0.128, 0.040, 1))
            # Where it runs out it is thin, torn and full of earth, so it has no edge.
            low = number("SUBTRACT", 1.0, number("DIVIDE", thick, 0.10))
            end = number("SUBTRACT", number("MULTIPLY", low, 1.9), number("MULTIPLY", data[1], 0.9))
            colour = mix(end, colour, mix(data[1], (0.040, 0.024, 0.014, 1), (0.130, 0.082, 0.050, 1)))
            pool = number("MULTIPLY", pool, number("SUBTRACT", 1.0, end))
            link(colour, b.inputs["Base Color"])
            rough = n.new("ShaderNodeMix")
            link(pool, rough.inputs[0])
            link(data[0], rough.inputs[2])
            rough.inputs[3].default_value = 0.05
            link(number("ADD", rough.outputs[0], number("MULTIPLY", end, 0.40)), b.inputs["Roughness"])
            b.inputs["Subsurface Weight"].default_value = 0.12
            b.inputs["Subsurface Radius"].default_value = (0.05, 0.02, 0.012)
            link(number("MULTIPLY", number("SUBTRACT", 1.0, end), 0.55), b.inputs["Coat Weight"])
            b.inputs["Coat Roughness"].default_value = 0.09
            bump = n.new("ShaderNodeBump")
            bump.inputs["Distance"].default_value = 0.075
            link(number("ADD", number("MULTIPLY", data[1], 0.80), number("MULTIPLY", fine[1], 0.20)), bump.inputs["Height"])
            soft = n.new("ShaderNodeMix")  # slime fills the relief up
            link(pool, soft.inputs[0])
            soft.inputs[2].default_value, soft.inputs[3].default_value = 1.0, 0.35
            link(soft.outputs[0], bump.inputs["Strength"])
            link(bump.outputs[0], b.inputs["Normal"])
            if film:  # a thin skin: the light behind it comes through, and it is worn into holes
                out = n["Material Output"]
                through, both, holes, clear = (n.new(k) for k in ("ShaderNodeBsdfTranslucent", "ShaderNodeMixShader", "ShaderNodeMixShader", "ShaderNodeBsdfTransparent"))
                link(mix(1.0, colour, (5.0, 2.6, 1.7, 1), "MULTIPLY"), through.inputs[0])
                both.inputs[0].default_value = 0.6
                link(b.outputs[0], both.inputs[1])
                link(through.outputs[0], both.inputs[2])
                gone = number("GREATER_THAN", number("ADD", number("MULTIPLY", tex("Data", "Non-Color", tile * 0.6), 1.0), number("MULTIPLY", rope, 0.5)), 0.30)
                link(gone, holes.inputs[0])
                link(clear.outputs[0], holes.inputs[1])
                link(both.outputs[0], holes.inputs[2])
                link(holes.outputs[0], out.inputs[0])
            made.append(m)
        return made

    def growth(self, hide, film, near=None, reach=60.0):
        """What the hive has grown over the earth."""
        for n, b in enumerate(self.d["growth"]):
            p = b["p"]
            if not p or (near and math.dist((p[0] - self.ox, p[1] - self.oy), near[:2]) > reach):
                continue
            vs = [(p[k] - self.ox, p[k + 1] - self.oy, p[k + 2]) for k in range(0, len(p), 3)]
            for key, material in (("i", hide), ("film", film)):
                i = b[key]
                if i:
                    me = self.mesh(f"growth{n}{key}", vs, [tuple(i[k:k + 3]) for k in range(0, len(i), 3)], material).data
                    if len(me.vertices) == len(vs):
                        at = me.color_attributes.new("grown", "FLOAT_COLOR", "POINT")
                        at.data.foreach_set("color", [q for t in zip(b["thick"], b["rope"], b["wet"]) for q in (*t, 1.0)])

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
        o = self.mesh("ground", vs, fs, soil)
        if rock:
            self.mesh("rock", rs, rf, rock)
            # A cliff of bare ground is rock too, with no grass running up it; the crater's own sides stay earth.
            o.data.materials.append(rock)
            for f in o.data.polygons:
                if f.normal.z < 0.72 and math.dist(f.center[:2], (0, 0)) > 14.0:
                    f.material_index = 1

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

    def pieces(self, near=None, reach=40.0, lamp=22.0, colour=(1.0, 0.62, 0.22), lamps=14, cold=(0.42, 1.0, 0.55)):
        """The kit's pieces, and a lamp in the pods nearest to `near`, as the game has them."""
        n, pods = 0, []
        for name, x, y, z, yaw, across, up, _, lean_x, lean_y in self.d["pieces"] + self.d.get("litter", []):
            x, y = x - self.ox, y - self.oy
            if near and math.dist((x, y), near[:2]) > reach:
                continue
            me = self.load(name, os.path.join(self.kit, name, name + ".glb"))
            if me:
                o = self.put(me, x, y, z, yaw, across, up)
                if lean_x or lean_y:  # it lies with the floor
                    level = mathutils.Matrix.Rotation(math.radians(yaw), 3, "Z")
                    o.rotation_euler = (mathutils.Vector((0, 0, 1)).rotation_difference(mathutils.Vector((lean_x, lean_y, 1))).to_matrix() @ level).to_euler()
                n += 1
            if "_glow_" in name or "_sac_" in name:
                r = math.radians(yaw)
                pods.append((x + 0.45 * math.sin(r), y - 0.45 * math.cos(r), z + 0.25, "_sac_" in name))
        if near:
            pods.sort(key=lambda p: math.dist(p[:3][:len(near)], near))
        for p in pods[:lamps]:
            light = bpy.data.lights.new("pod", "POINT")
            light.energy, light.color, light.shadow_soft_size = lamp * (0.7 if p[3] else 1.0), cold if p[3] else colour, 0.14
            o = bpy.data.objects.new("pod", light)
            o.location = p[:3]
            bpy.context.scene.collection.objects.link(o)
        return n

    def boulders(self, meshes):
        for i, (_, x, y, z, yaw, across, up, *_more) in enumerate(self.d["boulders"]):
            me = meshes[i % len(meshes)]
            co = [v.co for v in me.vertices]
            lo = mathutils.Vector(min(c[a] for c in co) for a in range(3))
            hi = mathutils.Vector(max(c[a] for c in co) for a in range(3))
            fit = 1.0 / max(hi.x - lo.x, hi.y - lo.y)
            o = self.put(me, x - self.ox, y - self.oy, z, yaw, fit * across, fit * up)
            o.location.z -= (lo.z + hi.z) / 2 * fit * up
            o.rotation_euler = (random.Random(i).uniform(-0.5, 0.5), random.Random(i + 50).uniform(-0.5, 0.5), math.radians(yaw))
