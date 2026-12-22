"""Eye-level pictures of the places to explore (docs/design/explore-sites.md), in Blender (Cycles, CPU).

  siteplan Bunker 7 --json > plan.json          (built with the sim, game/Plugins/ColonySim/Tools/siteplan)
  python3 render_sites.py plan.json out.jpg --room vault [--eye X Y --look X Y] [--fast]

Rooms, walls, doors, furniture, traps, loot and clues stand where the generator put them. The game draws them with its
own models; here they are free Poly Haven scans (tools/procgen/render/assetlib.py says where those are looked for), and
plain shapes in scanned metal, concrete and stone where no scan fits. Only a preview: nothing in the game reads it.
"""
import argparse
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "render"))
import assetlib as A  # noqa: E402
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

OUTSIDE, WALL, FLOOR, DOOR, GAP = range(5)
EYE = 1.65

LOOKS = {
    "Bunker": dict(high=3.1, wall=["concrete_wall_006", "concrete_wall_003"], floor=["damaged_concrete_floor", "hangar_concrete_floor"], roof="concrete_moss",
                   trim="green_metal_rust", grime=0.75, moss=0.25, lamp=(1.0, 0.76, 0.5), power=130, pipes=True),
    "HiddenLab": dict(high=3.1, wall=["peeling_painted_wall", "peeling_painted_wall"], hues=[(0.0, 0.42), (0.58, 0.55)], floor=["large_grey_tiles", "dirty_tiles"], roof="concrete_wall_008",
                      trim="blue_metal_plate", grime=0.7, moss=-0.12, lamp=(0.78, 0.92, 1.0), power=110, pipes=True),
    "CrashedShip": dict(high=3.3, wall=["green_metal_rust", "metal_plate_02"], floor=["metal_plate", "rusty_metal_grid"], roof="metal_plate_02",
                        trim="rusty_metal_04", grime=0.6, moss=0.3, lamp=(1.0, 0.6, 0.36), power=110, pipes=True),
    "Temple": dict(high=4.6, wall=["mossy_stone_wall", "large_sandstone_blocks_01"], floor=["monastery_stone_floor", "patterned_slate_tiles"], roof="mossy_sandstone",
                   trim="large_sandstone_blocks_01", grime=0.5, moss=0.8, lamp=(1.0, 0.55, 0.22), power=150, pipes=False),
}


def surface(name, tex, metres=2.2, grime=0.0, moss=0.0, high=3.0, dirt=0.0, val=1.0, metal=0.0, hue=0.5, sat=1.0):
    """A scanned surface laid over the world: darker low down and in streaks, moss in patches, dirt over floors."""
    if name in A._mats:
        return A._mats[name]
    maps = A.ph_tex_maps(tex)
    m = bpy.data.materials.new(name)
    n = A.Nodes(m)
    geo = n.new("ShaderNodeNewGeometry")
    mp = n.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / metres,) * 3
    n.link(geo.outputs["Position"], mp.inputs["Vector"])
    vec = mp.outputs[0]
    pos = geo.outputs["Position"]
    sep = n.new("ShaderNodeSeparateXYZ")
    n.link(pos, sep.inputs[0])
    col = n.hsv(n.tex(maps["BaseColor"], vec=vec, box=True), hue, sat, val)
    # The same scan at another size underneath, so that it does not repeat in rows.
    big = n.new("ShaderNodeMapping")
    big.inputs["Scale"].default_value = (0.37 / metres,) * 3
    big.inputs["Rotation"].default_value = (0, 0, 0.6)
    n.link(pos, big.inputs["Vector"])
    col = n.mix(n.math("MULTIPLY", n.ramp(n.noise(0.45, 3, pos), 0.4, 0.62), 0.5), col, n.hsv(n.tex(maps["BaseColor"], vec=big.outputs[0], box=True), hue, 0.9 * sat, val * 0.9))
    rough = n.tex(maps["Roughness"], True, vec, True)
    if grime > 0:
        streak = n.new("ShaderNodeMapping")
        streak.inputs["Scale"].default_value = (2.6, 2.6, 0.22)
        n.link(pos, streak.inputs["Vector"])
        runs = n.ramp(n.noise(1.0, 5, streak.outputs[0], 0.65), 0.48, 0.72)
        low = n.math("SUBTRACT", 1.0, n.ramp(sep.outputs[2], 0.0, 1.1))
        dark = n.math("MULTIPLY", n.math("ADD", n.math("MULTIPLY", runs, 0.7), n.math("MULTIPLY", low, n.noise(1.7, 5, pos)), True), grime)
        col = n.mix(dark, col, n.mix(1.0, col, (0.2, 0.15, 0.1), "MULTIPLY"))
        rough = n.mix(dark, rough, (0.75, 0.75, 0.75))
    if dirt > 0:
        d = A.ph_tex_maps("brown_mud_leaves_01")
        dv = n.new("ShaderNodeMapping")
        dv.inputs["Scale"].default_value = (0.45,) * 3
        n.link(pos, dv.inputs["Vector"])
        fac = n.ramp(n.math("ADD", n.noise(0.55, 6, pos, 0.62), dirt * 0.28), 0.6, 0.72)
        col = n.mix(fac, col, n.tex(d["BaseColor"], vec=dv.outputs[0], box=True))
        rough = n.mix(fac, rough, (0.9, 0.9, 0.9))
    if moss > 0:
        s2 = n.new("ShaderNodeSeparateXYZ")
        n.link(geo.outputs["Normal"], s2.inputs[0])
        low = n.math("SUBTRACT", 1.0, n.ramp(sep.outputs[2], 0.0, high))
        up = n.math("ADD", n.math("ADD", n.noise(0.9, 7, pos, 0.68), n.math("MULTIPLY", low, 0.13)), n.math("MULTIPLY", s2.outputs[2], 0.16))
        fac = n.math("MULTIPLY", n.ramp(up, 0.84 - moss * 0.22, 0.95 - moss * 0.22), 0.85)
        col = n.mix(fac, col, n.mix(n.noise(26, 4, pos), (0.022, 0.034, 0.006), (0.1, 0.135, 0.022)))
        rough = n.mix(fac, rough, (0.95, 0.95, 0.95))
    p = n.new("ShaderNodeBsdfPrincipled")
    n.link(col, p.inputs["Base Color"])
    n.link(rough, p.inputs["Roughness"])
    p.inputs["Metallic"].default_value = metal
    bp = n.new("ShaderNodeBump")
    bp.inputs["Distance"].default_value = 0.03
    bp.inputs["Strength"].default_value = 0.9
    n.link(n.tex(maps["Displacement"], True, vec, True), bp.inputs["Height"])
    n.link(bp.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    A._mats[name] = m
    return m


def casing(name, colour, rough):
    """Painted machine casing: scratched to the metal and grimy in patches (the scan is the wear, not the paint)."""
    if name not in A._mats:
        maps = A.ph_tex_maps("rusty_painted_metal")
        m = bpy.data.materials.new(name)
        n = A.Nodes(m)
        geo = n.new("ShaderNodeNewGeometry")
        pos = geo.outputs["Position"]
        wear = n.tex(maps["Roughness"], True, pos, True)
        dirt = n.ramp(n.noise(2.3, 7, pos, 0.7), 0.42, 0.7)
        col = n.mix(n.math("MULTIPLY", dirt, 0.6), colour, tuple(c * 0.35 + 0.02 for c in colour))
        rust = n.ramp(n.noise(5.0, 8, pos, 0.75), 0.64, 0.72)
        col = n.mix(rust, col, n.tex(maps["BaseColor"], vec=pos, box=True))
        p = n.new("ShaderNodeBsdfPrincipled")
        n.link(col, p.inputs["Base Color"])
        n.link(n.math("ADD", n.math("MULTIPLY", wear, 0.5), rough - 0.2), p.inputs["Roughness"])
        p.inputs["Metallic"].default_value = 0.25
        bp = n.new("ShaderNodeBump")
        bp.inputs["Distance"].default_value = 0.004
        n.link(rust, bp.inputs["Height"])
        n.link(bp.outputs[0], p.inputs["Normal"])
        n.link(p.outputs[0], n.out.inputs[0])
        A._mats[name] = m
    return A._mats[name]


def hull_skin():
    """Outer plating: scuffed paint, plate seams, scorched along the belly and in long streaks, moss on top."""
    if "hull" not in A._mats:
        maps = A.ph_tex_maps("green_metal_rust")
        m = bpy.data.materials.new("hull")
        n = A.Nodes(m)
        geo = n.new("ShaderNodeNewGeometry")
        pos = geo.outputs["Position"]
        uv = n.new("ShaderNodeUVMap").outputs[0]
        seams = n.new("ShaderNodeTexBrick")
        for k, v in (("Scale", 1.0), ("Mortar Size", 0.012), ("Brick Width", 2.3), ("Row Height", 1.15), ("Mortar Smooth", 0.3)):
            seams.inputs[k].default_value = v
        seams.inputs["Color1"].default_value = (0.42, 0.42, 0.42, 1)
        seams.inputs["Color2"].default_value = (0.58, 0.58, 0.58, 1)
        seams.inputs["Mortar"].default_value = (0, 0, 0, 1)
        n.link(uv, seams.inputs["Vector"])
        line = seams.outputs["Fac"]
        half = n.new("ShaderNodeMapping")
        half.inputs["Scale"].default_value = (0.5,) * 3
        n.link(pos, half.inputs["Vector"])
        scan = n.tex(maps["BaseColor"], vec=half.outputs[0], box=True)
        paint = n.mix(1.0, (0.44, 0.43, 0.39), n.hsv(seams.outputs["Color"], 0.5, 0, 1.7), "MULTIPLY")
        col = n.mix(n.ramp(n.noise(1.1, 8, pos, 0.72), 0.5, 0.6), paint, scan)
        st = n.new("ShaderNodeMapping")
        st.inputs["Scale"].default_value = (0.25, 2.2, 1.0)
        n.link(uv, st.inputs["Vector"])
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(pos, sep.inputs[0])
        low = n.math("SUBTRACT", 1.0, n.ramp(sep.outputs[2], 0.1, 2.4))
        burn = n.math("MULTIPLY", n.ramp(n.math("ADD", n.noise(1.0, 6, st.outputs[0], 0.65), n.math("MULTIPLY", low, 0.25)), 0.52, 0.75), 0.85)
        col = n.mix(burn, col, (0.022, 0.019, 0.017))
        col = n.mix(n.math("MULTIPLY", line, 0.8), col, (0.02, 0.018, 0.015))
        ns = n.new("ShaderNodeSeparateXYZ")
        n.link(geo.outputs["Normal"], ns.inputs[0])
        moss = n.math("MULTIPLY", n.ramp(n.math("ADD", n.noise(0.8, 8, pos, 0.7), n.math("MULTIPLY", ns.outputs[2], 0.2)), 0.6, 0.72), 0.9)
        col = n.mix(moss, col, n.mix(n.noise(24, 4, pos), (0.02, 0.032, 0.006), (0.09, 0.12, 0.02)))
        p = n.new("ShaderNodeBsdfPrincipled")
        n.link(col, p.inputs["Base Color"])
        p.inputs["Roughness"].default_value = 0.62
        p.inputs["Metallic"].default_value = 0.15
        bp = n.new("ShaderNodeBump")
        bp.inputs["Distance"].default_value = 0.02
        n.link(n.math("SUBTRACT", n.math("MULTIPLY", n.noise(0.9, 3, pos), 1.6), line), bp.inputs["Height"])
        n.link(bp.outputs[0], p.inputs["Normal"])
        n.link(p.outputs[0], n.out.inputs[0])
        A._mats["hull"] = m
    return A._mats["hull"]


def murk(name, colour, strength, thick):
    """Lit cloudy fluid."""
    if name not in A._mats:
        m = bpy.data.materials.new(name)
        n = A.Nodes(m)
        co = n.new("ShaderNodeNewGeometry").outputs["Position"]
        e = n.new("ShaderNodeEmission")
        e.inputs[0].default_value = (*colour, 1)
        n.link(n.math("MULTIPLY", n.ramp(n.noise(2.0, 5, co), 0.3, 0.75), strength), e.inputs[1])
        t = n.new("ShaderNodeBsdfTransparent")
        t.inputs[0].default_value = (*[0.6 + 0.4 * c for c in colour], 1)
        mx = n.new("ShaderNodeMixShader")
        mx.inputs[0].default_value = thick
        n.link(t.outputs[0], mx.inputs[1])
        n.link(e.outputs[0], mx.inputs[2])
        n.link(mx.outputs[0], n.out.inputs[0])
        A._mats[name] = m
    return A._mats[name]


def glow(name, colour, strength):
    if name not in A._mats:
        m = bpy.data.materials.new(name)
        n = A.Nodes(m)
        e = n.new("ShaderNodeEmission")
        e.inputs[0].default_value = (*colour, 1)
        e.inputs[1].default_value = strength
        n.link(e.outputs[0], n.out.inputs[0])
        A._mats[name] = m
    return A._mats[name]


def thin(name, colour):
    """A thin sheet of glass: what is behind it, and what it mirrors."""
    if name not in A._mats:
        m = bpy.data.materials.new(name)
        n = A.Nodes(m)
        t = n.new("ShaderNodeBsdfTransparent")
        t.inputs[0].default_value = (*colour, 1)
        g = n.new("ShaderNodeBsdfGlossy")
        g.inputs["Roughness"].default_value = 0.06
        f = n.new("ShaderNodeFresnel")
        f.inputs[0].default_value = 1.45
        mx = n.new("ShaderNodeMixShader")
        n.link(f.outputs[0], mx.inputs[0])
        n.link(t.outputs[0], mx.inputs[1])
        n.link(g.outputs[0], mx.inputs[2])
        n.link(mx.outputs[0], n.out.inputs[0])
        A._mats[name] = m
    return A._mats[name]


def flame_material():
    if "flame" not in A._mats:
        m = bpy.data.materials.new("flame")
        n = A.Nodes(m)
        co = n.new("ShaderNodeTexCoord")
        s = n.new("ShaderNodeSeparateXYZ")
        n.link(co.outputs["Generated"], s.inputs[0])
        nz = n.noise(3.2, 4, co.outputs["Object"])
        body = n.math("SUBTRACT", n.math("ADD", nz, 0.45), s.outputs[2])
        lw = n.new("ShaderNodeLayerWeight")
        lw.inputs[0].default_value = 0.35
        fac = n.math("MULTIPLY", n.ramp(body, 0.12, 0.5), n.math("SUBTRACT", 1.0, lw.outputs["Facing"]), True)
        e = n.new("ShaderNodeEmission")
        n.link(n.mix(n.ramp(body, 0.15, 0.75), (1.0, 0.12, 0.01), (1.0, 0.55, 0.12)), e.inputs[0])
        e.inputs[1].default_value = 14
        t = n.new("ShaderNodeBsdfTransparent")
        mx = n.new("ShaderNodeMixShader")
        n.link(fac, mx.inputs[0])
        n.link(t.outputs[0], mx.inputs[1])
        n.link(e.outputs[0], mx.inputs[2])
        n.link(mx.outputs[0], n.out.inputs[0])
        A._mats["flame"] = m
    return A._mats["flame"]


class Builder:
    def __init__(self, plan, seed):
        self.p = plan
        self.rng = random.Random(seed)
        self.look = LOOKS[plan["kind"]]
        self.kind = plan["kind"]
        self.w, self.h = plan["width"], plan["height"]
        self.cells = [[int(c) for c in row] for row in plan["cells"]]
        self.lamps = 0
        k = self.look
        self.wall_mats = [surface(f"wall{i}", t, 2.4, k["grime"], k["moss"], k["high"], hue=k.get("hues", [(0.5, 1), (0.5, 1)])[i][0], sat=k.get("hues", [(0.5, 1), (0.5, 1)])[i][1])
                          for i, t in enumerate(k["wall"])]
        self.floor_mats = [surface(f"floor{i}", t, 2.6, 0.0, k["moss"] * 0.5, 9, dirt=0.55 if self.kind in ("Temple", "CrashedShip") else 0.18) for i, t in enumerate(k["floor"])]
        self.roof_mat = surface("roof", k["roof"], 2.8, 0.4, k["moss"] * 0.6, 3)
        self.trim = surface("trim", k["trim"], 1.3, 0.3, 0.0, 3)
        self.steel = surface("steel", "rusty_metal_02", 1.1, 0.2)
        self.plate = casing("plate", (0.33, 0.35, 0.36), 0.45)
        self.dark = casing("dark", (0.045, 0.05, 0.055), 0.5)
        self.stone = surface("stone", "large_sandstone_blocks_01", 2.3, 0.4, 0.55, 2.0)
        self.holes = set()

    def at(self, x, y):
        return self.cells[y][x] if 0 <= x < self.w and 0 <= y < self.h else OUTSIDE

    def room_of(self, x, y):
        for r in self.p["rooms"]:
            a, b, c, d = r["rect"]
            if a <= x < a + c and b <= y < b + d:
                return r
        return None

    def covered(self, x, y):
        """Under a roof: the rooms and corridors, not a forecourt or the burnt gap between two halves of a ship."""
        c = self.at(x, y)
        if c in (OUTSIDE, GAP):
            return False
        r = self.room_of(x, y)
        return not (r and r["role"] == "court")

    # ---- shapes ----
    def mesh(self, name, boxes, mat, bevel=0.0, coll=None):
        """Boxes (x0,y0,z0,x1,y1,z1) as one object, faces between touching boxes left in (they are never seen)."""
        bm = bmesh.new()
        for b in boxes:
            x0, y0, z0, x1, y1, z1 = b
            v = [bm.verts.new(c) for c in ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
            for f in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
                bm.faces.new([v[i] for i in f])
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=2, affect="EDGES")
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me)
        bm.free()
        me.materials.append(mat)
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o

    def lathe(self, name, profile, mat, at, seg=28, smooth=True):
        bm = bmesh.new()
        rings = []
        for r, z in profile:
            rings.append([bm.verts.new((r * math.cos(2 * math.pi * i / seg), r * math.sin(2 * math.pi * i / seg), z)) for i in range(seg)])
        for a, b in zip(rings, rings[1:]):
            for i in range(seg):
                bm.faces.new((a[i], a[(i + 1) % seg], b[(i + 1) % seg], b[i]))
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me)
        bm.free()
        for f in me.polygons:
            f.use_smooth = smooth and len(f.vertices) == 4
        me.materials.append(mat)
        return A.place(me, at)

    def light(self, at, colour, power, size=0.12):
        l = bpy.data.lights.new("L", "POINT")
        l.energy = power
        l.color = colour
        l.shadow_soft_size = size
        o = bpy.data.objects.new("L", l)
        o.location = at
        bpy.context.scene.collection.objects.link(o)
        self.lamps += 1

    def model(self, name, x, y, z=0.0, yaw=0.0, scale=1.0, tilt=(0, 0), whole=True, pick=None):
        ms = A.ph_model(name, split=not whole)
        me = ms[0] if whole else ms[(self.rng.randrange(len(ms)) if pick is None else pick) % len(ms)]
        return A.place(me, (x, y, z), yaw, scale, tilt)

    # ---- the shell ----
    def shell(self):
        k = self.look
        high = k["high"]
        walls = {0: [], 1: []}
        broken = []
        floors = {0: [], 1: []}
        roofs = []
        for y in range(self.h):
            for x in range(self.w):
                c = self.at(x, y)
                if c == WALL:
                    near_room = [self.room_of(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)]
                    inner = any(self.covered(x + dx, y + dy) and self.at(x + dx, y + dy) == FLOOR for dx in (-1, 0, 1) for dy in (-1, 0, 1))
                    if self.kind == "Temple" and not inner:
                        # The precinct wall: broken off at all heights.
                        t = 1.0 + 2.3 * abs(math.sin(x * 0.45 + y * 0.31)) + self.rng.uniform(-0.35, 0.35)
                        broken.append((x, y, 0, x + 1, y + 1, t))
                    else:
                        i = 1 if any(r and r["depth"] % 2 for r in near_room) and self.kind != "Temple" else 0
                        walls[i].append((x, y, 0, x + 1, y + 1, high + (0.0 if self.kind != "Temple" else self.rng.uniform(0, 0.25))))
                elif c in (FLOOR, DOOR):
                    r = self.room_of(x, y)
                    i = (r["depth"] % 2) if r and self.kind != "Temple" else (1 if r and r["role"] in ("sanctum", "vault") else 0)
                    floors[i].append((x, y, -0.3, x + 1, y + 1, 0.0))
                    if c == DOOR:
                        self.door(x, y, high)
                if c in (FLOOR, DOOR) and self.covered(x, y) and (x, y) not in self.holes:
                    roofs.append((x, y, high, x + 1, y + 1, high + 0.35))
        for i in (0, 1):
            if walls[i]:
                self.mesh(f"walls{i}", walls[i], self.wall_mats[i])
            if floors[i]:
                self.mesh(f"floors{i}", floors[i], self.floor_mats[i])
        for b in broken:
            self.mesh("broken", [b], self.wall_mats[0], 0.05)
        if roofs:
            self.mesh("roof", roofs, self.roof_mat)
        self.fittings(high)

    def door(self, x, y, high):
        across = self.at(x - 1, y) == WALL or self.at(x + 1, y) == WALL  # the wall runs east and west
        t = self.trim if self.kind != "Temple" else self.stone
        head = 2.35
        if across:
            parts = [(x, y + 0.02, 0, x + 0.1, y + 0.98, head), (x + 0.9, y + 0.02, 0, x + 1, y + 0.98, head), (x, y - 0.04, head, x + 1, y + 1.04, head + 0.16)]
            lintel = (x, y + 0.02, head + 0.16, x + 1, y + 0.98, high)
        else:
            parts = [(x + 0.02, y, 0, x + 0.98, y + 0.1, head), (x + 0.02, y + 0.9, 0, x + 0.98, y + 1, head), (x - 0.04, y, head, x + 1.04, y + 1, head + 0.16)]
            lintel = (x + 0.02, y, head + 0.16, x + 0.98, y + 1, high)
        self.mesh("frame", parts, t, 0.015)
        self.mesh("lintel", [lintel], self.wall_mats[0])
        # The leaf stands open, or half open.
        a = self.rng.choice((68, 80, 95, 40))
        leaf = self.mesh("leaf", [(0, -0.035, 0.02, 0.8, 0.035, head - 0.02)] + [(0.06, -0.055, z, 0.74, 0.055, z + 0.07) for z in (0.25, 1.1, 1.95)],
                         self.trim if self.kind != "Temple" else surface("wood", "wood_floor_worn", 1.2, 0.5, val=0.7), 0.01)
        leaf.location = (x + 0.1, y + 0.5, 0) if across else (x + 0.5, y + 0.1, 0)
        leaf.rotation_euler[2] = math.radians(a if across else 90 - a)

    def fittings(self, high):
        """Skirting, ceiling beams, pipes and lamps: what makes a room of plain walls look used."""
        k = self.look
        beams, skirts, pipes = [], [], []
        for r in self.p["rooms"]:
            x, y, w, h = r["rect"]
            if r["role"] == "court":
                continue
            cells = [(cx, cy) for cx in range(x, x + w) for cy in range(y, y + h) if self.at(cx, cy) == FLOOR]
            if not cells:
                continue
            step = 3 if self.kind != "Temple" else 4
            if w >= h:
                for bx in range(x + step // 2, x + w, step):
                    ys = [cy for cx, cy in cells if cx == bx]
                    if ys:
                        beams.append((bx + 0.35, min(ys), high - 0.28, bx + 0.65, max(ys) + 1, high))
                        for e in (min(ys), max(ys) + 0.88):
                            beams.append((bx + 0.35, e, 0, bx + 0.65, e + 0.12, high - 0.28))
            else:
                for by in range(y + step // 2, y + h, step):
                    xs = [cx for cx, cy in cells if cy == by]
                    if xs:
                        beams.append((min(xs), by + 0.35, high - 0.28, max(xs) + 1, by + 0.65, high))
                        for e in (min(xs), max(xs) + 0.88):
                            beams.append((e, by + 0.35, 0, e + 0.12, by + 0.65, high - 0.28))
            for cx, cy in cells:
                if self.at(cx, cy + 1) == WALL:
                    skirts.append((cx, cy + 0.96, 0, cx + 1, cy + 1, 0.16))
                    if k["pipes"]:
                        pipes.append((cx, cy + 0.8, "x"))
                if self.at(cx, cy - 1) == WALL:
                    skirts.append((cx, cy, 0, cx + 1, cy + 0.04, 0.16))
                if self.at(cx - 1, cy) == WALL:
                    skirts.append((cx, cy, 0, cx + 0.04, cy + 1, 0.16))
                if self.at(cx + 1, cy) == WALL:
                    skirts.append((cx + 0.96, cy, 0, cx + 1, cy + 1, 0.16))
            self.room_lamps(r, cells, high)
        if beams:
            self.mesh("beams", beams, self.trim if self.kind != "Temple" else self.stone, 0.012)
        if skirts and self.kind != "Temple":
            self.mesh("skirts", skirts, self.dark)
        for off, rad, mat in ((0.0, 0.07, self.steel), (-0.2, 0.045, self.plate), (-0.32, 0.03, self.dark)):
            bm = bmesh.new()
            for cx, py, _ in pipes:
                bmesh.ops.create_cone(bm, segments=10, radius1=rad, radius2=rad, depth=1.0, cap_ends=False,
                                      matrix=Matrix.Translation((cx + 0.5, py, high - 0.42 + off)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
            if pipes:
                me = bpy.data.meshes.new("pipes")
                bm.to_mesh(me)
                for f in me.polygons:
                    f.use_smooth = True
                me.materials.append(mat)
                A.place(me, (0, 0, 0))
            bm.free()

    def room_lamps(self, r, cells, high):
        k = self.look
        if self.kind == "Temple":
            return  # its fires are props
        x, y, w, h = r["rect"]
        nx, ny = max(1, round(w / 5)), max(1, round(h / 5))
        for i in range(nx):
            for j in range(ny):
                cx, cy = x + w * (i + 0.5) / nx, y + h * (j + 0.5) / ny
                if (int(cx), int(cy)) not in cells:
                    continue
                dead = self.rng.random() < 0.3 and nx * ny > 1
                long = w >= h
                bx, by = (0.55, 0.07) if long else (0.07, 0.55)
                z = high - 0.36
                self.mesh("lampbody", [(cx - bx - 0.03, cy - by - 0.03, z, cx + bx + 0.03, cy + by + 0.03, z + 0.09)], self.plate, 0.01)
                tube = glow("tube", k["lamp"], 9) if not dead else self.plate
                self.mesh("tube", [(cx - bx, cy - by, z - 0.035, cx + bx, cy + by, z)], tube)
                if not dead:
                    self.light((cx, cy, z - 0.16), k["lamp"], k["power"], 0.25)

    def hull(self):
        """The ship's skin over its rooms, open where it broke."""
        flip = self.h > self.w  # the ship lies north to south
        at = (lambda a, c: self.at(c, a)) if flip else self.at
        length, across = (self.h, self.w) if flip else (self.w, self.h)
        spans = []
        for a in range(length):
            ys = [c for c in range(across) if at(a, c) == WALL]
            inner = [c for c in range(across) if at(a, c) in (FLOOR, DOOR)]
            spans.append((min(ys), max(ys)) if ys and (inner or len(ys) > 3) and max(ys) - min(ys) >= 3 else None)
        pieces, run = [], []
        for a in range(length + 1):
            s = spans[a] if a < length else None
            if run and (s is None or abs((s[0] + s[1]) - (run[-1][1][0] + run[-1][1][1])) > 2):
                pieces.append(run)
                run = []
            if s:
                run.append((a, s))
        r = self.rng
        seg = 44
        for piece in pieces:
            if len(piece) < 4:
                continue
            bm = bmesh.new()
            uvl = bm.loops.layers.uv.new()
            rings = []
            stations = []
            for a, (lo, hi) in piece:
                stations.append((a, (lo + hi + 1) / 2, (hi - lo + 1) / 2))
            stations.append((piece[-1][0] + 1, *stations[-1][1:]))
            mids = [s[1] for s in stations]
            widths = [s[2] for s in stations]
            for i, (a, _, _) in enumerate(stations):
                w = sum(widths[max(0, i - 2):i + 3]) / len(widths[max(0, i - 2):i + 3])
                w = max(w, widths[i])
                mid = sum(mids[max(0, i - 2):i + 3]) / len(mids[max(0, i - 2):i + 3])
                ring = []
                for k in range(seg + 1):
                    th = math.pi * k / seg
                    cx, cz = math.cos(th), math.sin(th)
                    y = math.copysign(abs(cx) ** 0.62, cx) * (w + 0.95)
                    z = abs(cz) ** 0.62 * min(4.9, 3.75 + 0.18 * w) - 0.15
                    end = i in (0, len(stations) - 1)
                    da = r.uniform(-0.9, 0.9) if end else 0.0
                    dents = 0.05 * math.sin(a * 1.7 + k) * math.sin(k * 0.6)
                    ring.append(bm.verts.new((a + da, mid + y * (1 + dents * 0.3), z + dents)))
                rings.append(ring)
            doors = {(a, c) for a in range(length) for c in range(across) if at(a, c) == DOOR}
            for i in range(len(rings) - 1):
                a = piece[i][0]
                lo, hi = piece[i][1]
                for k in range(seg):
                    q = (rings[i][k], rings[i + 1][k], rings[i + 1][k + 1], rings[i][k + 1])
                    zmid = sum(v.co.z for v in q) / 4
                    side = hi if k < seg / 2 else lo
                    if zmid < 2.5 and (a, side) in doors:
                        continue
                    if i in (0, len(rings) - 2) and r.random() < 0.16:
                        continue
                    if r.random() < 0.006:
                        continue
                    f = bm.faces.new(q)
                    f.smooth = True
                    for loop, (u, v) in zip(f.loops, ((a, k), (a + 1, k), (a + 1, k + 1), (a, k + 1))):
                        loop[uvl].uv = (u, v * 0.36)
            nose = min((0, len(rings) - 1), key=lambda i: stations[i][2])
            if stations[nose][2] < 3.2:
                tip = rings[nose]
                step = -1 if nose == 0 else 1
                c = Vector((stations[nose][0] + step * 1.7, stations[nose][1], 1.1))
                prev = tip
                for s in (0.45, 0.8, 1.0):
                    now = [bm.verts.new(v.co.lerp(c, s * 0.98) + Vector((step * 1.5 * math.sin(s * math.pi) * 0.5, 0, 0))) for v in tip]
                    for k in range(seg):
                        f = bm.faces.new((prev[k], now[k], now[k + 1], prev[k + 1]))
                        f.smooth = True
                        for loop in f.loops:
                            loop[uvl].uv = (loop.vert.co.x, k * 0.36)
                    prev = now
            if flip:
                for v in bm.verts:
                    v.co.x, v.co.y = v.co.y, v.co.x
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
            me = bpy.data.meshes.new("hull")
            bm.to_mesh(me)
            bm.free()
            me.materials.append(hull_skin())
            o = A.place(me, (0, 0, 0))
            sol = o.modifiers.new("s", "SOLIDIFY")
            sol.thickness = 0.07
            # Ribs showing at the torn ends.
            for i in (0, len(rings) - 1):
                if i == nose and stations[nose][2] < 3.2:
                    continue
                a, mid, w = stations[i]
                cu = bpy.data.curves.new("rib", "CURVE")
                cu.dimensions = "3D"
                cu.bevel_depth = 0.09
                for inn in (0.35, 1.2):
                    sp = cu.splines.new("POLY")
                    pts = []
                    for k in range(3, seg - 2):
                        th = math.pi * k / seg
                        cx, cz = math.cos(th), math.sin(th)
                        y = mid + math.copysign(abs(cx) ** 0.62, cx) * (w + 0.8)
                        z = abs(cz) ** 0.62 * (min(4.9, 3.75 + 0.18 * w) - 0.15) - 0.15
                        ax = a + (inn if i == 0 else -inn)
                        pts.append((y, ax, z) if flip else (ax, y, z))
                    sp.points.add(len(pts) - 1)
                    for q, pt in zip(sp.points, pts):
                        q.co = (*pt, 1)
                cu.materials.append(self.steel)
                bpy.context.scene.collection.objects.link(bpy.data.objects.new("rib", cu))

    # ---- props ----
    def props(self):
        for q in self.p["props"]:
            x, y = q["at"]
            w, h = q["size"]
            self.prop(q["def"], x + w / 2, y + h / 2, w, h, q["rot"], x, y)
        for l in self.p["loot"]:
            self.loot(l["table"], l["at"][0] + 0.5, l["at"][1] + 0.5)
        for c in self.p["clues"]:
            x, y = c[0] + self.rng.uniform(0.35, 0.65), c[1] + self.rng.uniform(0.35, 0.65)
            self.model(self.rng.choice(("clipboard", "binder_notebook")), x, y, 0.0, self.rng.uniform(0, 360))

    def seat(self, x, y, z, yaw):
        self.model("metal_stool_02", x, y, z, yaw)

    def on_top(self, x, y, z, names, spread=0.35):
        for n in names:
            self.model(n, x + self.rng.uniform(-spread, spread), y + self.rng.uniform(-0.12, 0.12), z, self.rng.uniform(-40, 40))

    def fire(self, x, y, z, size):
        for i in range(5):
            s = size * self.rng.uniform(0.55, 1.0)
            o = self.lathe("flame", [(0.02 * s, 0), (0.2 * s, 0.15 * s), (0.23 * s, 0.35 * s), (0.14 * s, 0.75 * s), (0.02 * s, 1.15 * s)], flame_material(),
                           (x + self.rng.uniform(-0.1, 0.1) * size, y + self.rng.uniform(-0.1, 0.1) * size, z), 12)
            o.rotation_euler = (self.rng.uniform(-0.15, 0.15), self.rng.uniform(-0.15, 0.15), self.rng.uniform(0, 6))
        self.light((x, y, z + 0.45 * size), self.look["lamp"], self.look["power"] * size * 1.6, 0.14)

    def prop(self, d, x, y, w, h, rot, cx, cy):
        r = self.rng
        yaw = -90 * rot  # north is +y and turns clockwise
        jit = r.uniform(-5, 5)
        if d in ("Bed", "HospitalBed", "Bedroll"):
            if d == "Bedroll":
                self.mesh("roll", [(x - 0.35, y - 0.9, 0.0, x + 0.35, y + 0.9, 0.07)], surface("cloth", "clay_plaster" if os.path.isdir(f"{A.PH}/t/clay_plaster") else "coral_stone_wall", 0.8, 0.6, val=0.45), 0.03)
                return
            self.model("old_bed_frame", x, y, 0, yaw + jit * 0.5)
            if d == "HospitalBed":
                self.model("medical_box", x + 0.75, y, 0, r.uniform(0, 360))
        elif d in ("WS_P_Crate", "SP_P_CrateLarge", "SP_P_CrateSmall"):
            if d == "SP_P_CrateSmall":
                n = r.choice(("wooden_military_crate", "plastic_crate_01", "cardboard_box_01", "ammo_box", "old_military_crate"))
                self.model(n, x, y, 0, yaw + jit * 3)
                if r.random() < 0.6:
                    self.model(r.choice(("cardboard_box_01", "plastic_crate_01")), x + r.uniform(-0.1, 0.1), y, A.dims(A.ph_model(n, False)[0]).z, r.uniform(-30, 30))
            else:
                n = r.choice(("wooden_crate_02", "old_military_crate", "wooden_military_crate"))
                size = A.dims(A.ph_model(n, False)[0])
                for lay in range(r.choice((1, 2, 2, 3))):
                    self.model(n, x + r.uniform(-0.05, 0.05), y + r.uniform(-0.05, 0.05), lay * size.z, yaw + r.uniform(-7, 7), 1.05)
        elif d in ("Shelf", "ShelfSmall"):
            n = "steel_frame_shelves_01" if max(w, h) < 2 else "steel_frame_shelves_03"
            if r.random() < 0.3:
                n = "worn_metal_rack"
            along = w >= h
            self.model(n, x, y, 0, 0 if along else 90, 0.92)
            for z in (0.13, 0.75, 1.36):
                for _ in range(2 if max(w, h) < 2 else 4):
                    t = r.uniform(-0.4, 0.4) * max(w, h) * 0.8
                    self.model(r.choice(("cardboard_box_01", "metal_jerrycan_green", "long_life_food", "plastic_crate_01", "ammo_box", "metal_toolbox")),
                               x + (t if along else 0), y + (0 if along else t), z, r.uniform(-15, 15) + (0 if along else 90), 0.8)
        elif d in ("ServerRack", "GeneBank", "ShipComputerCore", "CommsConsole", "MultiAnalyzer", "SubcoreSoftscanner", "VitalsMonitor"):
            self.rack(x, y, w, h, 1.35 if d in ("VitalsMonitor", "MultiAnalyzer") else 2.1, rot, d)
        elif d in ("Battery", "ChemfuelTankSmall", "OxygenPump"):
            if d == "Battery":
                self.model("utility_box_01" if min(w, h) <= 1 else "utility_box_02", x, y, 0, yaw)
            else:
                for i in range(2):
                    self.model(r.choice(("small_lpg_tank", "propane_tank", "Barrel_01")), x + (i - 0.5) * 0.45, y + r.uniform(-0.1, 0.1), 0, r.uniform(0, 360))
        elif d == "SP_P_GasBottles":
            for i in range(3):
                self.model("propane_tank", x + (i - 1) * 0.3, y + r.uniform(-0.15, 0.15), 0, r.uniform(0, 360), 1.35)
        elif d == "ChemfuelGenerator":
            self.model("old_military_compressor" if max(w, h) >= 2 else "portable_generator", x, y, 0, yaw, 1.15)
        elif d == "VanometricPowerCell":
            self.model("old_military_compressor", x, y, 0, yaw)
            self.light((x, y, 1.4), (0.3, 0.8, 1.0), 14)
        elif d in ("Dresser", "ToolCabinet"):
            self.model("metal_tool_chest" if d == "ToolCabinet" else "drawer_cabinet", x, y, 0, yaw + 180)
        elif d == "Bookcase":
            self.model("wooden_bookshelf_worn", x, y, 0, yaw + 180)
        elif d == "EndTable":
            self.model("wooden_crate_01", x, y, 0, yaw)
            self.model("vintage_oil_lamp", x, y, 0.33, 0)
        elif d in ("DiningChair", "Stool"):
            self.seat(x, y, 0, yaw + r.uniform(-25, 25))
        elif d in ("DeskComputer", "MachiningTable", "SimpleResearchBench", "HiTechResearchBench", "DrugLab", "ElectricStove", "PilotConsole", "Lectern"):
            along = w >= h
            long = max(w, h)
            for i in range(max(1, round(long / 1.7))):
                t = (i + 0.5) * long / max(1, round(long / 1.7)) - long / 2
                self.model("metal_office_desk", x + (t if along else 0), y + (0 if along else t), 0, yaw + 180)
            top = A.dims(A.ph_model("metal_office_desk", False)[0]).z
            things = {"DeskComputer": ["vintage_radio_transceiver", "binder_notebook"], "MachiningTable": ["metal_toolbox", "circuit_board"],
                      "PilotConsole": ["vintage_spacecraft_instrument", "vintage_radio_transceiver", "circuit_board"], "ElectricStove": ["russian_food_cans_01", "long_life_food"],
                      "Lectern": ["book_encyclopedia_set_01"]}.get(d, ["chemistry_set", "industrial_microscope", "binder_notebook", "vintage_microscope"])
            for i, n in enumerate(things):
                t = (i + 0.5) * long * 0.85 / len(things) - long * 0.425
                self.model(n, x + (t if along else r.uniform(-0.1, 0.1)), y + (r.uniform(-0.1, 0.1) if along else t), top, yaw + r.uniform(-20, 20))
            if d in ("DeskComputer", "PilotConsole"):
                self.light((x, y, top + 0.55), (0.35, 0.9, 0.75), 6)
        elif d in ("CryptosleepCasket", "ShipCryptosleepCasket", "GrowthVat", "BiosculpterPod", "HoldingPlatform"):
            self.pod(d, x, y, w, h)
        elif d in ("TorchLamp", "StandingLamp"):
            if d == "StandingLamp":
                self.model("caged_hanging_light", x, y, 0.0, r.uniform(0, 360))
                self.light((x, y, 0.8), self.look["lamp"], 25)
                return
            self.lathe("pole", [(0.17, 0), (0.17, 0.06), (0.035, 0.1), (0.035, 1.15), (0.13, 1.25), (0.15, 1.38), (0.12, 1.36)], self.steel, (x, y, 0), 14)
            self.fire(x, y, 1.33, 0.42)
        elif d in ("Brazier", "DarklightBrazier"):
            self.lathe("bowl", [(0.3, 0), (0.24, 0.08), (0.1, 0.16), (0.1, 0.5), (0.3, 0.62), (0.42, 0.85), (0.44, 0.88), (0.36, 0.84)], self.steel, (x, y, 0), 24)
            self.fire(x, y, 0.8, 0.75)
        elif d == "Column":
            hi = self.look["high"]
            fallen = r.random() < 0.14
            top = r.uniform(1.0, 2.2) if fallen else hi
            prof = [(0.5, 0), (0.5, 0.22), (0.43, 0.27), (0.4, 0.4)]
            z = 0.4
            while z < top - 0.6:
                step = r.uniform(0.55, 0.8)
                z = min(top - 0.45, z + step)
                prof += [(0.385, z - 0.02), (0.372, z), (0.385, z + 0.02)]
            if not fallen:
                prof += [(0.38, hi - 0.42), (0.47, hi - 0.3), (0.5, hi - 0.24), (0.5, hi)]
            self.lathe("column", prof, self.stone, (x, y, 0), 26)
            if fallen:
                o = self.lathe("drum", [(0.36, 0), (0.38, 0.05), (0.38, 0.9), (0.36, 0.95)], self.stone, (x + 0.75, y + 0.3, 0.38), 22)
                o.rotation_euler = (math.pi / 2, 0, r.uniform(0, 3))
        elif d in ("SculptureSmall", "SculptureLarge", "Reliquary"):
            hh = 0.62 if d != "SculptureLarge" else 0.4
            half = min(w, h) * 0.36
            self.mesh("plinth", [(x - half, y - half, 0, x + half, y + half, hh)], self.stone, 0.03)
            if d == "SculptureLarge":
                self.model("gothic_statue", x, y, hh, yaw + 180, 0.8)
            elif d == "Reliquary":
                self.model("treasure_chest", x, y, hh, yaw + 180, 0.8)
            else:
                self.model(r.choice(("marble_bust_01", "lion_head", "horse_statue_01")), x, y, hh, yaw + 180, 1.4)
        elif d in ("AltarSmall", "Sarcophagus"):
            a, b = w / 2 - 0.08, h / 2 - 0.08
            top = 0.85 if d == "AltarSmall" else 0.75
            self.mesh("block", [(x - a, y - b, 0, x + a, y + b, 0.12), (x - a + 0.08, y - b + 0.08, 0.12, x + a - 0.08, y + b - 0.08, top - 0.14)], self.stone, 0.02)
            lid = self.mesh("lid", [(-a, -b, 0, a, b, 0.15)], self.stone, 0.035)
            lid.location = (x, y, top - 0.14)
            if d == "Sarcophagus" and r.random() < 0.5:
                lid.location.x += 0.22
                lid.rotation_euler[2] = 0.14
            if d == "AltarSmall":
                self.model("brass_candleholders", x, y, top, yaw)
                self.light((x, y, top + 0.9), self.look["lamp"], 14, 0.05)
        elif d == "Pew":
            along = w >= h
            n = max(1, round(max(w, h) / 1.2))
            for i in range(n):
                t = (i + 0.5) * max(w, h) / n - max(w, h) / 2
                if r.random() < 0.9:
                    px, py, g = x + (t if along else 0), y + (0 if along else t), 0.55
                    a, b = (g, 0.2) if along else (0.2, g)
                    self.mesh("bench", [(px - a, py - b, 0.36, px + a, py + b, 0.48)] +
                              [(px + s * a * 0.7 - 0.1, py + s * b * 0.7 - 0.1, 0, px + s * a * 0.7 + 0.1, py + s * b * 0.7 + 0.1, 0.36) for s in (-1, 1)], self.stone, 0.02)
        elif d == "Skullspike":
            self.lathe("spike", [(0.03, 0), (0.025, 1.35), (0.004, 1.6)], self.steel, (x, y, 0), 8)
            self.model("bull_head", x, y, 1.15, yaw + 180, 0.9)
        elif d == "ChunkGranite":
            self.model(r.choice(("boulder_01", "rock_moss_set_02")), x, y, -0.12, r.uniform(0, 360), r.uniform(0.4, 0.6), whole=False)
        elif d in ("ChunkSlagSteel", "ShipChunk"):
            self.wreckage(x, y, 0.55 if d == "ChunkSlagSteel" else 1.25)
        elif d in ("ThrusterLarge", "ShipEngine"):
            o = self.lathe("engine", [(0.35, -1.5), (0.9, -1.45), (1.05, -1.0), (1.0, -0.2), (0.55, 0.1), (0.75, 0.6), (1.1, 1.25), (1.02, 1.26), (0.6, 0.62), (0.3, 0.3)],
                           self.plate, (x, y, 1.1), 40)
            o.scale = (min(w, h) / 2.4,) * 3
            o.rotation_euler = (0, -math.pi / 2, 0)
            self.mesh("cradle", [(x - 0.7, y - 0.6, 0, x - 0.45, y + 0.6, 0.5), (x + 0.3, y - 0.6, 0, x + 0.55, y + 0.6, 0.5)], self.trim, 0.02)
        elif d == "TrapSpike":
            self.mesh("tile", [(cx + 0.06, cy + 0.06, 0, cx + 0.94, cy + 0.94, 0.025)], self.dark, 0.008)
            for i in range(4):
                for j in range(4):
                    self.lathe("s", [(0.022, 0), (0.002, r.uniform(0.2, 0.32))], self.steel, (cx + 0.2 + i * 0.2, cy + 0.2 + j * 0.2, 0.02), 6)
        elif d.startswith("TrapIED"):
            self.model("small_lpg_tank", x, y, 0, r.uniform(0, 360), 0.7)
            self.model("circuit_board", x + 0.25, y - 0.15, 0, r.uniform(0, 360), 0.6)
        elif d == "Turret_Mini":
            self.lathe("base", [(0.42, 0), (0.4, 0.08), (0.14, 0.16), (0.12, 0.62), (0.22, 0.66), (0.22, 0.72)], self.trim, (x, y, 0), 20)
            self.mesh("gun", [(x - 0.17, y - 0.26, 0.72, x + 0.17, y + 0.26, 1.02)], self.plate, 0.03)
            b = self.lathe("barrel", [(0.035, 0), (0.035, 0.6), (0.05, 0.61), (0.05, 0.7)], self.dark, (x, y, 0.88), 12)
            b.rotation_euler = (math.pi / 2, 0, math.radians(yaw + 180))
            self.mesh("eye", [(x + 0.1, y - 0.275, 0.92, x + 0.14, y - 0.25, 0.96)], glow("eye", (1, 0.05, 0.02), 30))
        elif d in ("Sandbags", "Barricade"):
            self.bags(cx, cy)
        else:
            self.mesh("thing", [(x - w * 0.4, y - h * 0.4, 0, x + w * 0.4, y + h * 0.4, 1.0)], self.plate, 0.03)

    def bags(self, cx, cy):
        m = surface("sack", "forest_ground_04", 0.5, 0.3, val=1.1)
        for z, off in ((0, 0.0), (0.17, 0.25), (0.34, 0.0), (0.5, 0.25)):
            for i in range(2):
                bm = bmesh.new()
                bmesh.ops.create_uvsphere(bm, u_segments=20, v_segments=12, radius=1)
                for v in bm.verts:
                    v.co = Vector((math.copysign(abs(v.co.x) ** 0.6, v.co.x) * 0.29, math.copysign(abs(v.co.y) ** 0.7, v.co.y) * 0.19, math.copysign(abs(v.co.z) ** 0.8, v.co.z) * 0.105))
                me = bpy.data.meshes.new("bag")
                bm.to_mesh(me)
                bm.free()
                for f in me.polygons:
                    f.use_smooth = True
                me.materials.append(m)
                A.place(me, (cx + 0.25 + i * 0.5 + off - 0.12, cy + 0.5 + self.rng.uniform(-0.03, 0.03), z + 0.1), self.rng.uniform(-7, 7))

    def rack(self, x, y, w, h, high, rot, d):
        a, b = w / 2 - 0.06, h / 2 - 0.06
        self.mesh("rack", [(x - a, y - b, 0, x + a, y + b, high)], self.dark, 0.015)
        faces = []
        lights = {0: [], 1: [], 2: []}
        z = 0.14
        while z < high - 0.2:
            s = self.rng.choice((0.09, 0.09, 0.18, 0.27))
            for side in (-1, 1):
                if w >= h:
                    faces.append((x - a + 0.05, min(side * (b + 0.012), side * b) + y, z, x + a - 0.05, max(side * (b + 0.012), side * b) + y, z + s - 0.015))
                    for i in range(self.rng.randrange(2, 7)):
                        lx = x + a - 0.1 - i * 0.035
                        lights[self.rng.choice((0, 0, 1, 2))].append((lx, y + side * (b + 0.013) - 0.003, z + 0.03, lx + 0.012, y + side * (b + 0.013) + 0.003, z + 0.042))
                else:
                    faces.append((min(side * (a + 0.012), side * a) + x, y - b + 0.05, z, max(side * (a + 0.012), side * a) + x, y + b - 0.05, z + s - 0.015))
                    for i in range(self.rng.randrange(2, 7)):
                        ly = y + b - 0.1 - i * 0.035
                        lights[self.rng.choice((0, 0, 1, 2))].append((x + side * (a + 0.013) - 0.003, ly, z + 0.03, x + side * (a + 0.013) + 0.003, ly + 0.012, z + 0.042))
            z += s
        self.mesh("units", faces, self.plate, 0.004)
        for i, c in enumerate(((0.1, 1.0, 0.3), (1.0, 0.5, 0.05), (0.15, 0.5, 1.0))):
            if lights[i]:
                self.mesh("leds", lights[i], glow(f"led{i}", c, 25))

    def pod(self, d, x, y, w, h):
        if d in ("GrowthVat", "HoldingPlatform"):
            rad = min(w, h) * 0.4
            self.lathe("foot", [(rad + 0.12, 0), (rad + 0.12, 0.3), (rad + 0.04, 0.42), (rad, 0.42)], self.plate, (x, y, 0), 36)
            self.lathe("cap", [(rad, 2.15), (rad + 0.06, 2.16), (rad + 0.1, 2.45), (rad * 0.6, 2.62)], self.plate, (x, y, 0), 36)
            full = self.rng.random() < 0.7
            self.lathe("tube", [(rad - 0.02, 0.42), (rad - 0.02, 2.16)], thin("vat", (0.75, 1.0, 0.85)), (x, y, 0), 40)
            if full:
                self.lathe("fluid", [(rad - 0.05, 0.44), (rad - 0.05, 1.95)], murk("fluid", (0.12, 0.8, 0.35), 1.1, 0.45), (x, y, 0), 40)
                self.lathe("glowring", [(rad - 0.08, 0.43), (rad - 0.08, 0.45)], glow("vatglow", (0.25, 1.0, 0.55), 12), (x, y, 0), 30)
                self.light((x, y, 1.2), (0.3, 1.0, 0.6), 26, 0.3)
            for i in range(4):
                a = math.pi / 2 * i + 0.4
                self.lathe("rod", [(0.03, 0.4), (0.03, 2.2)], self.steel, (x + math.cos(a) * (rad + 0.05), y + math.sin(a) * (rad + 0.05), 0), 8)
            return
        # A sleeper's casket: a long shell on a bed of machinery with a window over the face.
        along = w >= h
        long, wide = max(w, h) - 0.12, min(w, h) - 0.16
        parts = []
        base = [(-long / 2, -wide / 2, 0, long / 2, wide / 2, 0.32), (-long / 2 + 0.05, -wide / 2 + 0.06, 0.32, long / 2 - 0.05, wide / 2 - 0.06, 0.45)]
        parts.append(self.mesh("casket", base, self.dark, 0.03))
        bm = bmesh.new()
        bmesh.ops.create_uvsphere(bm, u_segments=36, v_segments=18, radius=1)
        for v in bm.verts:
            v.co = Vector((math.copysign(abs(v.co.x) ** 0.45, v.co.x) * long * 0.48, math.copysign(abs(v.co.y) ** 0.7, v.co.y) * wide * 0.44, max(0.0, v.co.z) ** 0.75 * 0.5))
        me = bpy.data.meshes.new("shell")
        bm.to_mesh(me)
        bm.free()
        for f in me.polygons:
            f.use_smooth = True
        opened = self.rng.random() < 0.35
        me.materials.append(casing("shell", (0.55, 0.57, 0.56), 0.35))
        parts.append(A.place(me, (0, 0, 0.45)))
        win = self.mesh("window", [(long * 0.12, -wide * 0.2, 0.86, long * 0.36, wide * 0.2, 0.955)],
                        glow("podlight", (0.35, 0.8, 1.0), 5) if not opened else self.dark, 0.04)
        parts.append(win)
        for o in parts:
            o.rotation_euler[2] = 0 if along else math.pi / 2
            o.location = (x, y, o.location.z)
        if not opened:
            self.light((x, y, 1.15), (0.35, 0.8, 1.0), 7)

    def wreckage(self, x, y, size):
        """Torn hull: bent plates, ribs and pipe."""
        r = self.rng
        for i in range(3 + int(size * 4)):
            bm = bmesh.new()
            bmesh.ops.create_grid(bm, x_segments=9, y_segments=7, size=0.5)
            lx, ly = r.uniform(0.6, 1.5) * size, r.uniform(0.4, 1.0) * size
            bend, twist, ph = r.uniform(-0.8, 0.8), r.uniform(-0.6, 0.6), r.uniform(0, 6)
            torn = [v for v in bm.verts if (abs(v.co.x) > 0.49 or abs(v.co.y) > 0.49) and r.random() < 0.45]
            for v in bm.verts:
                u, t = v.co.x * 2, v.co.y * 2
                j = 0.12 if v in torn else 0.0
                v.co = Vector((v.co.x * lx + r.uniform(-j, j) * size, v.co.y * ly + r.uniform(-j, j) * size, (bend * u * u + twist * u * t + 0.09 * math.sin(3 * u + ph)) * 0.4 * size))
            ext = bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=0.025)
            del ext
            me = bpy.data.meshes.new("plate")
            bm.to_mesh(me)
            bm.free()
            me.materials.append(r.choice((self.wall_mats[0], self.steel, self.plate)))
            A.place(me, (x + r.uniform(-0.45, 0.45) * size, y + r.uniform(-0.45, 0.45) * size, r.uniform(0.05, 0.5) * size), r.uniform(0, 360), 1, (r.uniform(-60, 60), r.uniform(-60, 60)))
        if size > 1:
            self.model("modular_industrial_pipes_01", x, y, 0.1, r.uniform(0, 360), 1.0, (r.uniform(-60, 60), 0), whole=False)

    def loot(self, table, x, y):
        r = self.rng
        names = {"SiteFood": ("long_life_food", "russian_food_cans_01", "cardboard_box_01"), "SiteMedical": ("medical_box",), "SiteParts": ("metal_toolbox", "circuit_board"),
                 "SiteArms": ("ammo_box", "old_military_crate"), "SiteVault": ("treasure_chest",), "SiteOffering": ("brass_candleholders", "treasure_chest"),
                 "SitePapers": ("book_encyclopedia_set_01", "binder_notebook"), "SitePersonal": ("old_gas_mask", "cardboard_box_01")}.get(table, ("plastic_crate_01", "cardboard_box_01"))
        n = r.choice(names)
        if n == "book_encyclopedia_set_01":
            n = "binder_notebook"
        if n == "old_gas_mask":
            n = "metal_jerrycan_green"
        self.model(n, x, y, 0, r.uniform(0, 360))

    def litter(self):
        """Papers, crumbs of concrete and tins on the floors, most of it along the walls."""
        r = self.rng
        paper = casing("paper", (0.62, 0.58, 0.48), 0.9)
        crumb = surface("crumb", "concrete_wall_008", 0.7, 0.2)
        for y in range(self.h):
            for x in range(self.w):
                if self.at(x, y) != FLOOR:
                    continue
                edge = any(self.at(x + dx, y + dy) == WALL for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
                for _ in range(r.choice((0, 1, 2, 4)) if edge else r.choice((0, 0, 0, 1, 2))):
                    s = r.uniform(0.02, 0.075) * (1.5 if edge else 1)
                    me = bpy.data.meshes.new("crumb")
                    bm = bmesh.new()
                    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=s)
                    for v in bm.verts:
                        v.co *= r.uniform(0.6, 1.25)
                        v.co.z *= 0.6
                    bm.to_mesh(me)
                    bm.free()
                    me.materials.append(crumb)
                    A.place(me, (x + r.random(), y + r.random(), s * 0.3), r.uniform(0, 360))
                if self.kind in ("Bunker", "HiddenLab") and r.random() < 0.22:
                    for _ in range(r.randrange(1, 4)):
                        o = self.mesh("paper", [(-0.105, -0.148, 0, 0.105, 0.148, 0.002)], paper)
                        o.location = (x + r.random(), y + r.random(), 0.004 + r.random() * 0.004)
                        o.rotation_euler = (r.uniform(-0.03, 0.03), r.uniform(-0.03, 0.03), r.uniform(0, 6))
                if self.kind != "Temple" and edge and r.random() < 0.05:
                    self.model(r.choice(("russian_food_cans_01", "long_life_food", "metal_toolbox")), x + 0.5, y + 0.5, 0, r.uniform(0, 360))

    # ---- outside, and what has grown in ----
    def outside(self, eye):
        r = self.rng
        size = 46
        bm = bmesh.new()
        n = 150
        cx, cy = self.w / 2, self.h / 2
        grid = {}
        for j in range(n + 1):
            for i in range(n + 1):
                x, y = cx + (i / n - 0.5) * 2 * size, cy + (j / n - 0.5) * 2 * size
                out = max(0 - x, x - self.w, 0 - y, y - self.h, 0)
                z = -0.06 + min(1.0, out / 9) * (0.35 * math.sin(x * 0.21 + 1) * math.cos(y * 0.17) + 0.25 * math.sin(x * 0.47 + y * 0.31)) + max(0, out - 10) ** 1.3 * 0.05
                grid[i, j] = bm.verts.new((x, y, z))
        for j in range(n):
            for i in range(n):
                bm.faces.new((grid[i, j], grid[i + 1, j], grid[i + 1, j + 1], grid[i, j + 1]))
        me = bpy.data.meshes.new("ground")
        bm.to_mesh(me)
        bm.free()
        for f in me.polygons:
            f.use_smooth = True
        me.materials.append(surface("ground", "forest_leaves_03" if self.kind != "CrashedShip" else "forest_ground_04", 2.6, 0, 0.05, 99, dirt=0.85))
        A.place(me, (0, 0, 0))

        def free(x, y, gap):
            for dx in (-gap, 0, gap):
                for dy in (-gap, 0, gap):
                    if self.at(int(math.floor(x + dx)), int(math.floor(y + dy))) != OUTSIDE:
                        return False
            return math.hypot(x - eye[0], y - eye[1]) > 1.6 + gap

        def ground(x, y):
            out = max(0 - x, x - self.w, 0 - y, y - self.h, 0)
            return -0.06 + min(1.0, out / 9) * (0.35 * math.sin(x * 0.21 + 1) * math.cos(y * 0.17) + 0.25 * math.sin(x * 0.47 + y * 0.31)) + max(0, out - 10) ** 1.3 * 0.05

        def scatter(count, names, gap, scale, reach, sink=0.0, near=0.0):
            put = 0
            for _ in range(count * 6):
                if put >= count:
                    break
                x, y = r.uniform(-reach, self.w + reach), r.uniform(-reach, self.h + reach)
                if not free(x, y, gap) or math.hypot(x - eye[0], y - eye[1]) < near:
                    continue
                name = r.choice(names)
                ms = A.ph_model(name)
                if name == "jacaranda_tree":
                    ms = ms[1:2]
                elif name == "island_tree_01":
                    ms = ms[:1]
                elif name == "pachira_aquatica_01":
                    ms = ms[:6]
                A.place(r.choice(ms), (x, y, ground(x, y) - sink), r.uniform(0, 360), r.uniform(*scale))
                put += 1
        scatter(38, ["island_tree_01"], 2.6, (1.4, 2.6), 26, 0.1, 9)
        scatter(14, ["jacaranda_tree"], 6, (0.8, 1.15), 30, 0.1, 16)
        scatter(1500, ["fern_02", "calathea_orbifolia_01", "anthurium_botany_01", "shrub_02", "fern_02"], 0.6, (0.9, 2.2), 20, 0, 2.6)
        scatter(420, ["shrub_02", "pachira_aquatica_01"], 1.0, (1.2, 2.8), 24, 0, 5)
        scatter(26, ["rock_moss_set_01", "rock_moss_set_02", "namaqualand_boulder_02"], 1.6, (0.4, 1.0), 20, 0.25, 4)
        scatter(5, ["dead_tree_trunk", "root_cluster_01"], 2.5, (0.9, 1.6), 14, 0.05, 5)

    def growth(self, eye):
        """Ferns and moss stones where the weather comes in: under holes in the roof, in the broken places, by the way in."""
        r = self.rng
        for y in range(self.h):
            for x in range(self.w):
                c = self.at(x, y)
                open_ = c == GAP or (x, y) in self.holes
                near = any((x + dx, y + dy) in self.holes or self.at(x + dx, y + dy) == GAP for dx in (-1, 0, 1) for dy in (-1, 0, 1))
                if c not in (GAP, FLOOR) or not (open_ or near) or math.hypot(x + 0.5 - eye[0], y + 0.5 - eye[1]) < 1.7:
                    continue
                if r.random() < (0.5 if open_ else 0.28) * (0.6 if self.kind == "Temple" and c == GAP else 1):
                    n = r.choice(("fern_02", "fern_02", "calathea_orbifolia_01", "anthurium_botany_01"))
                    self.model(n, x + r.uniform(0.15, 0.85), y + r.uniform(0.15, 0.85), 0, r.uniform(0, 360), r.uniform(0.6, 1.2), whole=False)
        for y in range(self.h):
            for x in range(self.w):
                if self.at(x, y) == GAP and r.random() < 0.05 and math.hypot(x - eye[0], y - eye[1]) > 3:
                    self.model("rock_moss_set_02", x + 0.5, y + 0.5, -0.12, r.uniform(0, 360), r.uniform(0.25, 0.5), whole=False)


def solid_cells(plan):
    out = set()
    low = {"Bed", "Bedroll", "Stool", "DiningChair", "EndTable", "Sandbags", "TrapSpike", "TrapIEDExplosive", "TrapIEDIncendiary", "SP_P_CrateSmall", "Barricade", "Pew", "HospitalBed", "AltarSmall"}
    for q in plan["props"]:
        for x in range(q["at"][0], q["at"][0] + q["size"][0]):
            for y in range(q["at"][1], q["at"][1] + q["size"][1]):
                out.add((x, y, q["def"] in low))
    return out


def best_view(b, role):
    """The spot and way of looking in that room which shows the most of what is in it."""
    rooms = [r for r in b.p["rooms"] if r["role"] == role]
    if not rooms:
        raise SystemExit(f"no room '{role}'; there are {[r['role'] for r in b.p['rooms']]}")
    solid = solid_cells(b.p)
    full = {(x, y) for x, y, _ in solid}
    tall = {(x, y) for x, y, lo in solid if not lo}
    best = (-1, None, None)
    for r in rooms:
        rx, ry, rw, rh = r["rect"]
        for x in range(rx, rx + rw):
            for y in range(ry, ry + rh):
                if b.at(x, y) not in (FLOOR, GAP) or (x, y) in full:
                    continue
                ex, ey = x + 0.5, y + 0.5
                for a in range(0, 360, 15):
                    seen, far = {}, 0.0
                    for da in range(-34, 35, 4):
                        t = math.radians(a + da)
                        d = 0.5
                        while d < 26:
                            cx, cy = math.floor(ex + math.cos(t) * d), math.floor(ey + math.sin(t) * d)
                            if b.at(cx, cy) in (WALL, OUTSIDE):
                                break
                            if (cx, cy) in full and d > 1.4 and (cx, cy) not in seen:
                                seen[cx, cy] = 2.0 if d < 8 else 0.7
                            if (cx, cy) in tall:
                                if d < 1.4:
                                    far -= 6
                                break
                            d += 0.25
                        far += min(d, 11) * 0.12
                    score = sum(seen.values()) + far
                    if score > best[0]:
                        best = (score, (ex, ey), (ex + math.cos(math.radians(a)) * 5, ey + math.sin(math.radians(a)) * 5))
    return best[1], best[2]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("plan")
    ap.add_argument("out")
    ap.add_argument("--room")
    ap.add_argument("--eye", type=float, nargs="+")
    ap.add_argument("--look", type=float, nargs="+")
    ap.add_argument("--lens", type=float, default=21)
    ap.add_argument("--fast", action="store_true")
    ap.add_argument("--outside", action="store_true", help="the jungle round it too (always for ships and temples; heavy)")
    ap.add_argument("--exposure", type=float, default=0.0)
    ap.add_argument("--sky", type=float, default=0.8)
    a = ap.parse_args()
    plan = json.load(open(a.plan))
    A.reset()
    b = Builder(plan, plan["seed"])
    eye, look = (a.eye, a.look) if a.eye else best_view(b, a.room)
    print("eye", eye, "look", look, flush=True)
    if plan["kind"] == "Temple":
        for r in plan["rooms"]:
            if r["role"] in ("hall", "sanctum"):  # the roof has come down in places
                x, y, w, h = r["rect"]
                for _ in range(2 if r["role"] == "hall" else 1):
                    hx, hy, hr = b.rng.uniform(x + 1, x + w - 1), b.rng.uniform(y + 1, y + h - 1), b.rng.uniform(1.3, 2.3)
                    b.holes |= {(i, j) for i in range(x, x + w) for j in range(y, y + h) if math.hypot(i + 0.5 - hx, j + 0.5 - hy) < hr}
    A.setup_render(960 if a.fast else 1600, 540 if a.fast else 900, 24 if a.fast else 110, hdri="rainforest_trail", hdri_strength=a.sky, exposure=a.exposure, look="AgX - Base Contrast")
    b.shell()
    if plan["kind"] == "CrashedShip":
        b.hull()
    b.props()
    b.litter()
    b.growth(eye)
    if a.outside or plan["kind"] in ("Temple", "CrashedShip"):
        b.outside(eye)
    A.sun((0.42, 0.5, -0.75), 5.0 * a.sky)
    z = eye[2] if len(eye) > 2 else EYE
    A.camera((eye[0], eye[1], z), (look[0], look[1], look[2] if len(look) > 2 else 1.35), a.lens)
    A.render(a.out)


if __name__ == "__main__":
    main()
