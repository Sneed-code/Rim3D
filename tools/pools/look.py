"""Swimming pools: previews (Blender's Python; docs/design/pools.md "Models").

    python3 tools/pools/look.py <textures> <sources> sheet <out folder> <width> <samples> [piece ...]
    python3 tools/pools/look.py <textures> <sources> garden|glass|moves <out folder> <width> <samples> <view> [...]

`garden` is a 12 x 5 m pool in the open, `glass` the same in a glass house. `moves`: people getting in and out. Shell, edge stones and fittings are laid by
UPoolSubsystem's rules. The swimmers are the preview people of tools/mocap/pair in their real swimwear, on the game's own clips
(PAIR_WORK set up by its setup.sh, the clips by its extract.py; SUITS: the folder swimwear.py painted into).
"""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
for part in ("mocap/pair", "robotics", "oil", "pools"):
    sys.path.insert(0, os.path.join(TOOLS, part))
import importlib.util  # noqa: E402


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    sys.modules[name] = m
    spec.loader.exec_module(m)
    return m


oil = load("oil_look", os.path.join(TOOLS, "oil", "look.py"))
import pieces  # noqa: E402

rflib = pieces.rflib
LONG, WIDE, WATER = 12, 5, -.12
CELLS = {(x, y) for x in range(LONG) for y in range(WIDE)}


def depth(x, y=0, cell=None):
    return 1.1 + 1.2 * min(1, max(0, (x / LONG - .35) / .35))


def node(nt, kind, **inputs):
    n = nt.nodes.new(kind)
    for k, v in inputs.items():
        n.inputs[k].default_value = v
    return n


def pool(coll):
    p = rflib.Piece("Shell")
    pieces.shell(p, CELLS, depth)
    for o in p.build(coll).values():
        for f in o.data.polygons:
            f.use_smooth = False
    fits = {(0, 2): ("PL_Steps", (1, 0)), (LONG - 1, 2): ("PL_Ladder", (-1, 0))}
    for x, y in sorted(CELLS):
        for k, (ox, oy) in enumerate(((1, 0), (0, 1), (-1, 0), (0, -1))):
            if (x + ox, y + oy) in CELLS:
                continue
            pick = (x * 73856093) ^ (y * 19349663) ^ (k * 83492791)
            at = (x + .5 + .5 * ox, -(y + .5 + .5 * oy))
            yaw = math.degrees(math.atan2(oy, -ox)) + 90            # the piece's -Y points into the water
            oil.place("PL_Coping_" + "ABC"[(pick >> 7) % 3], *at, yaw, 0, coll)
            if (x, y) in fits and fits[(x, y)][1] == (-ox, -oy):
                oil.place(fits[(x, y)][0], *at, yaw, 0, coll)
            if (oy == -1 and x == 4) or (oy == 1 and x == 7):
                oil.place("PL_Skimmer" if oy < 0 else "PL_Inlet", *at, yaw, 0, coll)
    for cx, cy, yaw in ((0, 0, 90), (LONG, 0, 0), (LONG, -WIDE, 270), (0, -WIDE, 180)):
        oil.place("PL_Corner_Out", cx, cy, yaw, 0, coll)
    oil.place("PL_Drain", LONG - .5, -2.5, 0, -2.3, coll)


def water(coll):
    """A closed body of clear water: its top ripples, light goes through it as through the game's (no caustics to wait for)."""
    n, m, e = 220, 92, .004
    v = [(e + (LONG - 2 * e) * i / n, -e - (WIDE - 2 * e) * j / m, WATER) for i in range(n + 1) for j in range(m + 1)]
    f = [(i * (m + 1) + j, i * (m + 1) + j + 1, (i + 1) * (m + 1) + j + 1, (i + 1) * (m + 1) + j) for i in range(n) for j in range(m)]
    v = [(x, y, z + .006 * noise.noise(Vector((x * 2.1, y * 2.1, 0))) + .003 * noise.noise(Vector((x * 6, y * 6, 4)))) for x, y, z in v]
    me = bpy.data.meshes.new("Water")
    me.from_pydata(v, [], f)
    for q in me.polygons:
        q.use_smooth = True
    if me.polygons[0].normal.z < 0:
        me.flip_normals()
    mat = bpy.data.materials.new("Water")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    lk = nt.links.new
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    # Bent light for the camera, a clear pane for the sun; the pools' colour by how far one looks through.
    refr = node(nt, "ShaderNodeBsdfRefraction", IOR=1.33, Roughness=0.0)
    refr.inputs["Color"].default_value = (.80, .955, .97, 1)
    gloss = node(nt, "ShaderNodeBsdfGlossy", Roughness=.02)
    clear = nt.nodes.new("ShaderNodeBsdfTransparent")
    clear.inputs[0].default_value = (.82, .95, .97, 1)
    fres = node(nt, "ShaderNodeFresnel", IOR=1.33)
    a, b = nt.nodes.new("ShaderNodeMixShader"), nt.nodes.new("ShaderNodeMixShader")
    path = nt.nodes.new("ShaderNodeLightPath")
    lk(fres.outputs[0], a.inputs[0]), lk(refr.outputs[0], a.inputs[1]), lk(gloss.outputs[0], a.inputs[2])
    far = nt.nodes.new("ShaderNodeMath")
    far.operation = "MAXIMUM"
    lk(path.outputs["Is Shadow Ray"], far.inputs[0]), lk(path.outputs["Is Diffuse Ray"], far.inputs[1])
    lk(far.outputs[0], b.inputs[0]), lk(a.outputs[0], b.inputs[1]), lk(clear.outputs[0], b.inputs[2])
    wave = node(nt, "ShaderNodeTexNoise", Scale=5.0, Detail=3.0)
    bump = node(nt, "ShaderNodeBump", Strength=.16, Distance=.05)
    lk(nt.nodes.new("ShaderNodeNewGeometry").outputs["Position"], wave.inputs["Vector"])
    lk(wave.outputs[0], bump.inputs["Height"])
    for s in (refr, gloss, fres):
        lk(bump.outputs[0], s.inputs["Normal"])
    lk(b.outputs[0], out.inputs[0])
    me.materials.append(mat)
    coll.objects.link(bpy.data.objects.new("Water", me))


def caustics():
    """The net of light the ripples throw on the tiles, laid into the tiles' own colour below the water."""
    for name in ("PL_Tile", "PL_Mosaic"):
        nt = rflib.material(name).node_tree
        b = nt.nodes["Principled BSDF"]
        src = b.inputs["Base Color"].links[0].from_socket
        pos = nt.nodes.new("ShaderNodeNewGeometry").outputs["Position"]
        warp = node(nt, "ShaderNodeTexNoise", Scale=1.7, Detail=2.0)
        add = nt.nodes.new("ShaderNodeVectorMath")
        add.operation = "MULTIPLY_ADD"
        add.inputs[1].default_value = (.55, .55, .55)
        nt.links.new(pos, warp.inputs["Vector"])
        nt.links.new(warp.outputs["Color"], add.inputs[0]), nt.links.new(pos, add.inputs[2])
        cell = node(nt, "ShaderNodeTexVoronoi", Scale=3.9)
        cell.feature = "DISTANCE_TO_EDGE"
        nt.links.new(add.outputs[0], cell.inputs["Vector"])
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.interpolation = "EASE"
        ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (1.22, 1.22, 1.18, 1), (.66, .67, .69, 1)
        ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0, .13
        nt.links.new(cell.outputs["Distance"], ramp.inputs[0])
        mul = nt.nodes.new("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        patch = node(nt, "ShaderNodeTexNoise", Scale=.9, Detail=1.0)    # strong here, faint there, as the ripples pass
        span = node(nt, "ShaderNodeMapRange", **{"From Min": .35, "From Max": .65, "To Min": .45, "To Max": 1.0})
        nt.links.new(pos, patch.inputs["Vector"]), nt.links.new(patch.outputs[0], span.inputs["Value"])
        nt.links.new(span.outputs[0], mul.inputs["Factor"])
        nt.links.new(src, mul.inputs["A"]), nt.links.new(ramp.outputs[0], mul.inputs["B"])
        nt.links.new(mul.outputs["Result"], b.inputs["Base Color"])


def scan(src, name, size, coll, z, x0, x1, y0, y1, hole=None, value=1.0, hue=.5, sat=1.0):
    """A flat piece of land in a photo scan, with the pool's hole left out."""
    xs, ys = sorted({x0, x1, *(hole[:2] if hole else ())}), sorted({y0, y1, *(hole[2:] if hole else ())})
    v, f = [], []
    for a, b in zip(xs, xs[1:]):
        for c, d in zip(ys, ys[1:]):
            if hole and a >= hole[0] and b <= hole[1] and c >= hole[2] and d <= hole[3]:
                continue
            f.append(tuple(range(len(v), len(v) + 4)))
            v += [(a, c, z), (b, c, z), (b, d, z), (a, d, z)]
    me = bpy.data.meshes.new(name)
    me.from_pydata(v, [], f)
    uv = me.uv_layers.new()
    for lp in me.loops:
        q = me.vertices[lp.vertex_index].co
        uv.data[lp.index].uv = (q.x / size, q.y / size)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]

    def img(k, nc=True):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(f"{src}/ph/{name}/{k}.jpg", check_existing=True)
        if nc:
            n.image.colorspace_settings.name = "Non-Color"
        return n.outputs[0]
    hsv = node(nt, "ShaderNodeHueSaturation", Value=value, Hue=hue, Saturation=sat)
    nt.links.new(img("diff", False), hsv.inputs["Color"])
    nt.links.new(hsv.outputs[0], bs.inputs["Base Color"])
    nt.links.new(img("rough"), bs.inputs["Roughness"])
    bs.inputs["Specular IOR Level"].default_value = .15 if "grass" in name else .5     # blades, not a sheet: no sheen at a low angle
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(img("nor"), nm.inputs["Color"])
    nt.links.new(nm.outputs[0], bs.inputs["Normal"])
    me.materials.append(m)
    coll.objects.link(bpy.data.objects.new(name, me))


def garden(src, coll, paved=1.6):
    scan(src, "leafy_grass", 2.4, coll, -.012, -90, 100, -90, 90, (0, LONG, -WIDE, 0), .5, .575, 1.15)
    scan(src, "concrete_pavement", 2.6, coll, .004, -paved, LONG + paved, -WIDE - paved, paved, (-.2, LONG + .2, -WIDE - .2, .2), .8)
    import scene as robotics                                # tools/robotics
    rnd = random.Random(5)

    def scatter(name, count, near, far, size, low=.6, keep=None):
        _, new, _ = robotics.model(src, name)
        tops = [o for o in new if o.type == "MESH"]
        if name.startswith("grass"):                    # the scan is of dry shade grass: a watered lawn is lighter and greener
            for m in {m for o in tops for m in o.data.materials if m and "lawn" not in m}:
                m["lawn"] = 1
                nt = m.node_tree
                b = next(k for k in nt.nodes if k.type == "BSDF_PRINCIPLED")
                if b.inputs["Base Color"].links:
                    hsv = node(nt, "ShaderNodeHueSaturation", Value=2.6, Hue=.53, Saturation=1.1)
                    nt.links.new(b.inputs["Base Color"].links[0].from_socket, hsv.inputs["Color"])
                    nt.links.new(hsv.outputs[0], b.inputs["Base Color"])
        done = 0
        for _ in range(count * 12):
            if done >= count:
                break
            x, y = rnd.uniform(-far, LONG + far), rnd.uniform(-WIDE - far, far)
            d = max(-x, x - LONG, y, -WIDE - y)
            if d < near or (keep and not keep(x, y)):
                continue
            o = tops[done % len(tops)]
            q = bpy.data.objects.new(name, o.data)
            s = size / max(o.dimensions) * rnd.uniform(low, 1.25)
            t = o.matrix_world.copy()
            t.translation = (0, 0, 0)
            q.matrix_world = Matrix.Translation((x, y, -.03)) @ Matrix.Rotation(rnd.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(s, 4) @ t
            coll.objects.link(q)
            done += 1
    tufts = lambda x, y: noise.noise(Vector((x * .22, y * .22, 3))) * .8 + noise.noise(Vector((x * .9, y * .9, 9))) * .5 > rnd.uniform(-.8, .3)
    scatter("grass_medium_01", 15000, paved + .15, 24, .34, .35, tufts)
    scatter("grass_medium_01", 60000, paved, 9, .20, .5)          # the mown lawn round it, over the edge of the paving
    scatter("fern_02", 170, 4.5, 22, .9, .5, tufts)
    scatter("calathea_orbifolia_01", 90, 4.0, 18, .9)
    scatter("shrub_02", 90, 7, 34, 2.0)
    trees = lambda x, y: y > 6 or x < -7 or x > LONG + 7
    scatter("island_tree_01", 46, 11, 60, 10, .6, trees)
    scatter("island_tree_02", 46, 10, 60, 9, .6, trees)


def glasshouse(coll):
    """Steel posts, rails and rafters every two metres, real glass between: as the game's glass walls and roofs stand round a room."""
    p = rflib.Piece("House")
    x0, x1, y0, y1, h, top = -2.0, LONG + 2.0, -WIDE - 2.0, 2.0, 3.0, 4.3
    mid = (y0 + y1) / 2
    n, m = round((x1 - x0) / 2), 3

    def bar(a, b, w=.05):
        p.cyl(a, b, w, "PL_Steel", 14, ch=.004)

    def pane(q):
        p.add(q, [(0, 1, 2, 3)], "RF_Glass")
    for i in range(n + 1):
        x = x0 + 2 * i
        for y in (y0, y1):
            p.box((x, y, h / 2), (.08, .10, h), "PL_Steel", .006)
            p.box((x, y, .06), (.18, .20, .012), "PL_Steel", .003)
        for y in (y0, y1):
            bar((x, y, h), (x, mid, top), .035)
        bar((x, y0, h - .15), (x, y1, h - .15), .016)
        if i < n:
            for y in (y0, y1):
                for k in range(m):
                    a, b = .10 + (h - .1) * k / m, .10 + (h - .1) * (k + 1) / m
                    pane([(x + .05, y, a), (x + 1.95, y, a), (x + 1.95, y, b), (x + .05, y, b)])
                for k in range(m + 1):
                    p.box((x + 1, y, .10 + (h - .1) * k / m), (1.92, .055, .045), "PL_Steel", .004)
                pane([(x + .05, y, h + .03), (x + 1.95, y, h + .03), (x + 1.95, mid, top + .03), (x + .05, mid, top + .03)])
                q = (y + mid) / 2
                bar((x, q, (h + top) / 2), (x + 2, q, (h + top) / 2), .02)
    for y in (y0, y1):
        p.box(((x0 + x1) / 2, y, h), (x1 - x0, .10, .10), "PL_Steel", .006)
        p.box(((x0 + x1) / 2, y, .05), (x1 - x0, .16, .10), "RF_Concrete", .008)
    bar((x0, mid, top), (x1, mid, top), .045)
    for x in (x0, x1):
        k = 5
        for i in range(k):
            a, b = y0 + (y1 - y0) * i / k, y0 + (y1 - y0) * (i + 1) / k
            roof = lambda y: h + (top - h) * (1 - abs(y - mid) / (y1 - mid))
            for lo, hi in ((.1, 1.55), (1.6, None)):
                pane([(x, a + .04, lo), (x, b - .04, lo), (x, b - .04, hi or roof(b - .04)), (x, a + .04, hi or roof(a + .04))])
            if i:
                p.box((x, a, roof(a) / 2), (.07, .07, roof(a)), "PL_Steel", .005)
        p.box((x, mid, 1.575), (.055, y1 - y0, .05), "PL_Steel", .004)
        p.box((x, mid, .05), (.16, y1 - y0, .10), "RF_Concrete", .008)
    p.build(coll)
    g = bpy.data.materials["RF_Glass"].node_tree
    b = g.nodes["Principled BSDF"]
    out = next(k for k in g.nodes if k.type == "OUTPUT_MATERIAL")
    mix, path, clear = g.nodes.new("ShaderNodeMixShader"), g.nodes.new("ShaderNodeLightPath"), g.nodes.new("ShaderNodeBsdfTransparent")
    thin, gloss, fres = g.nodes.new("ShaderNodeMixShader"), node(g, "ShaderNodeBsdfGlossy", Roughness=.02), node(g, "ShaderNodeFresnel", IOR=1.5)
    clear.inputs[0].default_value = (.93, .96, .95, 1)
    side = node(g, "ShaderNodeMapRange", **{"To Min": 1.5, "To Max": 1 / 1.5})       # a pane is thin: the same mirror from both sides
    g.links.new(g.nodes.new("ShaderNodeNewGeometry").outputs["Backfacing"], side.inputs["Value"]), g.links.new(side.outputs[0], fres.inputs["IOR"])
    g.links.new(fres.outputs[0], thin.inputs[0]), g.links.new(clear.outputs[0], thin.inputs[1]), g.links.new(gloss.outputs[0], thin.inputs[2])
    g.links.new(path.outputs["Is Shadow Ray"], mix.inputs[0]), g.links.new(thin.outputs[0], mix.inputs[1]), g.links.new(clear.outputs[0], mix.inputs[2])
    g.links.new(mix.outputs[0], out.inputs[0])
    g.nodes.remove(b)


# ---- people

COLOURS = {"teal": (18, 104, 98), "red": (150, 30, 36), "blue": (20, 60, 120), "orange": (196, 92, 24), "plum": (92, 44, 110), "yellow": (214, 170, 40), "black": (34, 34, 38)}
# h, body, hair, skin, colour
CAST = {"ana": (.95, dict(gender=0., muscle=.55, weight=.45, height=.42, prop=.65, cup=.5), "ponytail01", "young_lightskinned_female_diffuse.png", "teal"),
        "ivy": (.93, dict(gender=0., muscle=.45, weight=.75, height=.42, prop=.6, cup=.65), "bob01", "young_darkskinned_female_diffuse.png", "red"),
        "tom": (1.0, dict(gender=1., muscle=.65, weight=.5, height=.5, prop=.65, cup=.5), "short02", "young_lightskinned_male_diffuse.png", "blue"),
        "ben": (1.03, dict(gender=1., muscle=.6, weight=.85, height=.5, prop=.65, cup=.5), "short04", "young_darkskinned_male_diffuse.png", "yellow")}


def swimmer(who, work):
    import body as mh
    import swimwear
    from PIL import Image
    h, macro, hair, skin, colour = CAST[who]
    b = mh.body(h, skin, hair, **macro)
    s = b["parts"][0]
    f, u = s["f"], s["uv"]
    T = np.concatenate([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
    U = np.concatenate([u[:, [0, 1, 2]], u[:, [0, 2, 3]]])
    at = np.zeros((len(s["v"]), 2))
    at[T.ravel()[::-1]] = s["tc"][U.ravel()[::-1]]
    J = {n: b["head"][i] for i, n in enumerate(mh.BONES)}
    cut = "Swimsuit" if macro["gender"] < .5 else "SwimTrunks"
    g = swimwear.build(s["v"], T, J, None, at, cut)
    quads = np.array([q if len(q) == 4 else (*q, q[0]) for q in g["f"]])
    near = np.empty(len(g["p"]), int)
    body = np.unique(T)
    for i in range(0, len(near), 400):
        near[i:i + 400] = body[((g["p"][i:i + 400, None] - s["v"][body][None]) ** 2).sum(-1).argmin(1)]
    sheets = os.environ["SUITS"]
    k = np.array(COLOURS[colour], np.float32) / 255
    grey = np.asarray(Image.open(f"{sheets}/{cut}_BaseColor.jpg"), np.float32) / 255
    name = f"{cut}_{who}"
    os.makedirs(work, exist_ok=True)
    Image.fromarray((np.clip(grey * k * 1.6, 0, 1) * 255).astype(np.uint8)).save(f"{work}/{name}_diffuse.png")
    Image.open(f"{sheets}/{cut}_Normal.png").save(f"{work}/{name}_normal.png")
    # Like the game (the garments' cover masks): skin well under the cloth is not drawn.
    edges = np.sort(np.concatenate([quads[:, [i, j]] for i, j in ((0, 1), (1, 2), (2, 3), (3, 0))]), axis=1)
    edges, many = np.unique(edges[edges[:, 0] != edges[:, 1]], axis=0, return_counts=True)
    rim = g["p"][np.unique(edges[many == 1])]
    off = lambda pts: np.concatenate([np.sqrt(((s["v"][i:i + 400, None] - pts[None]) ** 2).sum(-1).min(1)) for i in range(0, len(s["v"]), 400)])
    under = (off(g["p"]) < .03) & (off(rim) > .03)
    keep = ~under[s["f"]].all(1)
    s["f"], s["uv"] = s["f"][keep], s["uv"][keep]
    b["parts"].append(dict(v=g["p"], W=s["W"][near], f=quads, uv=quads, tc=g["uv"], dir=work + "/", name=name))
    return b


def stand(b, clip, frame, at, yaw, rend, wet=True):
    """at: x, y and the hips' height, or None to stand on the clip's own ground."""
    from pose import BONES, Clip, Retarget, place
    D, X = Retarget(b, Clip(clip)).at(frame)
    z = at[2] - X[BONES.index("pelvis")][2] if at[2] is not None else at[3]
    D, X = place(D, X, (at[0], at[1], z), math.radians(yaw))
    fig = rend.Fig(b)
    fig.set(D, X)
    for o in fig.o:
        if wet and o.name.startswith("skin"):
            o.data.materials[0].node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .34
    return fig


def people(work):
    import rend
    rend.sc = bpy.context.scene
    who = {k: swimmer(k, work) for k in CAST}
    lie = WATER - .13
    # A clip's head points to -Y; +90 turns it to +X, up the pool.
    stand(who["tom"], "SwimCrawl", 22, (6.4, -1.3, lie), 90, rend)
    stand(who["ana"], "SwimBreast", 40, (4.6, -3.7, lie), -90, rend)
    stand(who["ben"], "SwimTread", 30, (10.4, -2.9, WATER - .62), -60, rend)
    stand(who["ivy"], "EdgeSitKick", 12, (3.3, .06, .115), 0, rend, False)       # on the edge stones, feet in the water


def movers(work):
    """People half way through getting in and out, with hands and feet put where the game puts them."""
    import check_moves as moves
    import rend
    from pose import Clip, Retarget, place
    rend.sc = bpy.context.scene
    for who, clip, second, at, yaw in (("ana", "PoolSitIn", 2.4, (7.7, -moves.NOSE), 0), ("tom", "PoolPullOut", 2.3, (9.6, -moves.NOSE), 180),
                                       ("ivy", "PoolLadderOut", 1.5, (LONG, -2.5), 90)):
        b = swimmer(who, work)
        D, X, _, _ = moves.pose(b, Retarget(b, Clip(clip)), moves.MOVES[clip], round(second * 30))
        fig = rend.Fig(b)
        fig.set(*place(D, X, (*at, .018), math.radians(yaw)))
    stand(swimmer("ben", work), "SwimBackFloat", 60, (9.2, -2.3, WATER - .13), 60, rend)


VIEWS = {"moves": ((6.6, -3.9, 1.25), (10.0, -.75, .1), 27), "climb": ((9.7, -4.1, .95), (11.95, -2.4, .1), 34), "far": ((-4.6, -10.6, 3.1), (6.2, -2.2, -.5), 27), "mid": ((13.6, 3.6, 1.75), (5.2, -2.9, -.4), 28), "steps": ((-1.45, -.9, 1.35), (.7, -2.6, -.30), 30),
         "ladder": ((9.6, .85, 1.3), (11.9, -2.6, -.1), 32), "swim": ((6.2, .9, 1.55), (6.6, -1.9, -.2), 30), "in": ((-1.75, 1.75, 1.75), (8.0, -3.6, .1), 21), "edge": ((6.0, -2.2, .75), (3.1, .1, .05), 40)}


def main():
    tex, src, mode, out = sys.argv[1:5]
    width, samples = int(sys.argv[5]), int(sys.argv[6])
    rest = sys.argv[7:]
    os.makedirs(out, exist_ok=True)
    if mode == "sheet":
        sc, cam = oil.setup(tex, src, width, int(width * .8), samples)
        ground = rflib.Piece("G")
        ground.box((0, 0, -3.05), (40, 40, .1), "RF_Concrete", 0)
        ground.build()
        stage = oil.new("Stage")
        for name in rest or sorted(pieces.PIECES):
            for o in list(stage.objects):
                bpy.data.objects.remove(o)
            oil.place(name, 0, 0, 0, 0, stage)
            box = [ob.matrix_world @ Vector(c) for ob in stage.objects for c in ob.bound_box]
            lo, hi = [min(b[i] for b in box) for i in range(3)], [max(b[i] for b in box) for i in range(3)]
            lo[2] = max(lo[2], -1.8)
            t, r = Vector([(a + b) / 2 for a, b in zip(lo, hi)]), max(b - a for a, b in zip(lo, hi))
            oil.aim(cam, t + Vector((-.55, -1.0, .75 if r < 1.2 else .45)).normalized() * r * 2.1, t, 42)
            sc.render.filepath = f"{out}/{name}.jpg"
            bpy.ops.render.render(write_still=True)
            print("PIECE", name, flush=True)
        return
    sc, cam = oil.setup(tex, src, width, round(width * .5625), samples, sun=(44, 0, 38))
    sc.cycles.max_bounces, sc.cycles.transmission_bounces, sc.cycles.transparent_max_bounces = 7, 5, 16
    pool(oil.new("Pool"))
    caustics()
    water(oil.new("Water"))
    garden(src, oil.new("Land"), 2.0 if mode == "glass" else 1.6)
    if mode == "glass":
        glasshouse(oil.new("House"))
    (movers if mode == "moves" else people)(os.path.join(out, "suits"))
    for v in rest:
        at, to, lens = VIEWS[v]
        oil.aim(cam, at, to, lens)
        sc.render.filepath = f"{out}/{mode}_{v}.jpg"
        bpy.ops.render.render(write_still=True)
        print("VIEW", v, flush=True)


if __name__ == "__main__":
    main()
