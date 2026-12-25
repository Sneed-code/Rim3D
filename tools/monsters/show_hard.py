"""Pictures of the three that aren't flesh where one would meet them, a person beside each for size: the Clatter on a wall in a back
street, the Widow Fig among jungle trees, the Tollgate across a track.

  python3 tools/monsters/show_hard.py <Clatter|WidowFig|Tollgate> <shape.npz> <out.jpg> "eye" "look" lens WxH samples
Folders as in show.py. A shape is shown as it stands; film_hard.py shows the moving body."""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

import made_of
import show
import town_set
from flesh import N
from show import SCANS, ground, light, mesh, plant, sky


def body(who, path):
    g = np.load(path)
    root = town_set.link(who, None)
    if "P" in g.files:
        mesh("skin", g["P"], g["F"], made_of.SKIN[who](), {k: g[k] for k in g.files if k.startswith("M_")}).parent = root
    for k in map(str, g["kinds"]):
        mesh(k, g[f"H_{k}_P"], g[f"H_{k}_F"], made_of.HARD[k](), {q[len(k) + 3:]: g[q] for q in g.files if q.startswith(f"H_{k}_M_")}).parent = root
    return root


def again(root, at, turn):
    """Another of them."""
    new = town_set.link("again", None)
    for c in root.children:
        o = town_set.link(c.name, c.data)
        o.parent = new
    new.matrix_world = Matrix.Translation(at) @ turn.to_4x4()
    return new


def scan(name, tile, tint=(1, 1, 1), swap=False, wet=0.0):
    """A scanned surface laid by the way a face looks. `swap`: the picture runs the other way."""
    m = N(name)
    m.m.name = name
    tc = m.new("ShaderNodeMapping", Vector=m.at, Scale=(1 / tile,) * 3)
    if swap:
        tc.inputs["Rotation"].default_value = (0, 0, math.pi / 2)

    def tex(part, data):
        i = m.new("ShaderNodeTexImage", Vector=tc.outputs[0])
        i.projection, i.projection_blend = "BOX", 0.1
        i.image = bpy.data.images.load(f"{SCANS}/t/{name}_{part}.jpg", check_existing=True)
        if data:
            i.image.colorspace_settings.name = "Non-Color"
        return i.outputs[0]
    base = m.mix(1.0, tex("Diffuse", False), tint, "MULTIPLY")
    dirt = m.ramp(m.noise(1.1, 6, 0.7), (0.42, 0.0), (0.68, 0.7))
    base = m.mix(dirt, base, (0.055, 0.046, 0.036))
    rough = m.new("ShaderNodeSeparateColor", Color=tex("arm", True)).outputs[1]
    grey = m.new("ShaderNodeRGBToBW", Color=tex("Diffuse", False)).outputs[0]
    m.set(Base_Color=base, Roughness=m.math("MULTIPLY", rough, 1.0 - 0.6 * wet), Normal=m.bump(grey, 0.02, 0.9))
    return m.m


def slab(a, b, mat, name="slab"):
    (x0, y0, z0), (x1, y1, z1) = a, b
    p = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    return mesh(name, np.array(p, float), np.array([(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]), mat)


def person(at, yaw):
    try:
        town_set.man(at, yaw, gear=False)
    except Exception as e:                                                          # no MakeHuman data on this machine
        print("no person:", e)


def alley(root):
    """A back street after rain. The wall is on the left, x = -1.6; three of them are on it."""
    r = random.Random(3)
    brick, stone, tile = scan("castle_brick_07", 1.9, (0.95, 0.80, 0.68)), scan("cobblestone_floor_08", 2.2, (0.62, 0.60, 0.58), wet=0.85), scan("clay_roof_tiles_02", 2.0, (0.9, 0.72, 0.6))
    wood = made_of.old_wood()
    slab((-12, -14, -0.2), (12, 22, 0.0), stone)
    slab((-6.0, -14, 0), (-1.6, 2.6, 3.5), brick), slab((-6.0, 4.4, 0), (-1.6, 20, 4.4), brick)
    slab((1.9, -14, 0), (7, 20, 4.8), brick), slab((-9, 20, 0), (9, 21, 5), brick)
    slab((-6.2, -14, 3.5), (-1.32, 2.75, 3.62), tile), slab((-6.2, 4.3, 4.4), (-1.35, 20, 4.52), tile)
    for y, z in ((-0.9, 1.0), (7.0, 1.1), (10.5, 1.1), (14.0, 1.1)):                  # shutters
        slab((-1.62, y - 0.55, z), (-1.555, y - 0.02, z + 1.35), wood), slab((-1.62, y + 0.02, z), (-1.55, y + 0.55, z + 1.35), wood)
        slab((-1.62, y - 0.68, z - 0.10), (-1.47, y + 0.68, z), stone), slab((-1.62, y - 0.68, z + 1.35), (-1.50, y + 0.68, z + 1.47), stone)
    for y in ():
        for k in range(2):
            c = r.uniform(0.26, 0.36)
            slab((1.85 - 2 * c, y + k * 0.8, 0), (1.85, y + k * 0.8 + 2 * c, 2 * c), wood)
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

    def lie(ahead, up):
        """Facing `ahead` (its -Y), its back along `up`."""
        ahead, up = Vector(ahead).normalized(), Vector(up)
        up = (up - ahead * up.dot(ahead)).normalized()
        return Matrix((ahead.cross(up) * -1, -ahead, up)).transposed() if True else None
    again(root, (-1.6, -0.15, 2.15), lie((0, -1, -0.30), X))
    again(root, (-1.6, 1.55, 2.75), lie((0, -1, 0.12), X))
    again(root, (-1.6, 4.9, 1.7), lie((0, -1, 0.5), X))
    again(root, (-0.10, -0.75, 1.15), lie((0.45, -1, -0.25), (-0.55, 0, 1)))          # one that has let go
    root.matrix_world = Matrix.Translation((0.55, 1.3, 0)) @ Matrix.Rotation(0.25, 4, "Z")
    person((0.75, -1.55, 0), 200)
    sky("satara_night_no_lamps", 1.0, 100, (0.55, 0.72, 1.0))
    light("SUN", (3, -6, 9), (0, 0, 0), 0.55, (0.60, 0.74, 1.0), 0.02)
    slab((-1.6, -2.75, 2.62), (-1.10, -2.70, 2.66), wood)
    for at, p in (((-0.95, -2.9, 2.55), 95), ((1.35, 4.4, 2.8), 120), ((-1.2, 12.5, 3.0), 160)):
        light("POINT", at, (0, 0, 0), p, (1.0, 0.60, 0.28), 0.06)
    return 0.9


def fig(root, eye):
    """A clearing: jungle behind and at both sides, the view kept open."""
    return track(root, eye, open_=True)


def track(root, eye, open_=False, alone=False):
    r = random.Random(8)
    way = (lambda x, y: np.maximum(np.hypot(x, y) - 1.4, 0) * (0.6 + 0.4 * (y > 0)) if np.ndim(x) == 0 and y > -1.5 else np.abs(x) * 0.62) if open_ else lambda x, y: np.abs(x - 0.35 * np.sin(y * 0.22))

    def z(x, y):
        return 0.16 * np.clip(way(x, y) - 1.7, 0, 1.4) ** 1.5 + 0.05 * np.sin(x * 1.3 + y) * np.clip(way(x, y) - 1.5, 0, 1) - 0.035 * np.exp(-((way(x, y) - 0.72) / 0.20) ** 2)
    if open_:
        z = lambda x, y: 0.05 * np.sin(x * 0.9 + y * 0.4) * np.clip(np.hypot(x, y) / 3 - 0.8, 0, 1)
    ground("brown_mud_leaves_01" if open_ else "brown_mud_dry", 2.6, (0.80, 0.74, 0.66), z, wet=lambda m: m.ramp(m.noise(0.8, 5, 0.6), (0.50, 0.0), (0.62, 0.8)))
    have = {f[3:-9] for f in os.listdir(show.PLANTS + "/meshes")}
    sets = ([t for t in ("Kapok_grown_0", "CanopyHardwood_grown_1", "RainTree_grown_1", "CanopyHardwood_old_1", "Cecropia_grown_0") if t in have], 34, 26, 4.2, 0.8, 1.2), \
        ([t for t in ("ThicketShrub_grown_0", "ShrubRoundleaf_grown_1", "UnderstoreySapling_grown_1", "ThicketShrub_old_0") if t in have], 120, 18, 2.7, 0.6, 1.2), \
        ([t for t in ("SeedlingCarpet_old_1", "SeedlingCarpet_grown_0", "MeadowHerbs_grown_1", "SeedlingCarpet_young_1") if t in have], 620, 13, 1.35, 0.5, 1.2)
    for names, count, far, room, lo, hi in sets:
        for _ in range(count):
            x, y = r.uniform(-far, far), r.uniform(-9, far)
            if way(x, y) < room or (abs(x) < 2.6 and abs(y) < 0.8) or math.dist((x, y), eye[:2]) < 2.6:
                continue
            away = math.dist((x, y), eye[:2])
            plant(r.choice(names), x, y, float(z(np.float64(x), np.float64(y))) - 0.03, r.uniform(0, 6.283), r.uniform(lo, hi), 0 if away < 5 else 1 if away < 12 else 2)
    if open_:
        if not alone:
            person((1.95, -2.4, 0), 140)
        sky("kloofendal_48d_partly_cloudy_puresky", 0.75, 60, (0.85, 0.95, 0.92))
        light("SUN", (-6, -9, 9), (0, 0, 1.5), 4.4, (1.0, 0.89, 0.72), 0.012)
        return 0.5
    if not alone:
        person((0.45, -2.7, 0), 170)
    sky("belfast_sunset_puresky", 0.8, 200, (0.95, 0.95, 1.0))
    light("SUN", (-8, -6, 6), (0, 0, 1), 3.4, (1.0, 0.80, 0.56), 0.012)
    return 0.45


def main():
    who, shape, out, eye, to = sys.argv[1:6]
    eye, to = eval(eye), eval(to)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    root = body(who, shape)
    exposure = alley(root) if who == "Clatter" else fig(root, eye) if who == "WidowFig" else track(root, eye)
    cam = bpy.data.cameras.new("c")
    c = town_set.link("c", cam)
    cam.lens = float(sys.argv[6])
    eye, to = Vector(eye), Vector(to)
    c.location, c.rotation_euler, s.camera = eye, (to - eye).to_track_quat("-Z", "Y").to_euler(), c
    r = s.render
    r.engine, s.cycles.samples, s.cycles.use_denoising, s.cycles.transparent_max_bounces = "CYCLES", int(sys.argv[8]), True, 20
    s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold, s.cycles.max_bounces = True, 0.05, 5
    s.cycles.caustics_reflective = s.cycles.caustics_refractive = False
    r.use_simplify, s.cycles.texture_limit_render = True, "2048"
    r.resolution_x, r.resolution_y = map(int, sys.argv[7].split("x"))
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", "AgX - Medium High Contrast", exposure
    r.image_settings.file_format, r.image_settings.quality, r.filepath = "JPEG", 93, out
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
