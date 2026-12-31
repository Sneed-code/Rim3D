"""The light ripples on a pool's floor (docs/design/water.md "Caustics"), off and on, drawn as the game draws them: the block of light of
CausticBake.h and the lines of WaterArtCausticCode, over the pool of tools/pools/look.py.

    build/caustics block.bin                 (tools/water/caustics.cpp)
    python3 tools/water/film.py <textures> <sources> block.bin <out> [--frames 0:60] [--fps 30] [--width 960] [--samples 12] [--off] [--view pool]
"""
import argparse
import math
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "pools"))
a = argparse.ArgumentParser()
a.add_argument("tex"), a.add_argument("src"), a.add_argument("block"), a.add_argument("out")
a.add_argument("--frames", default="0:60"), a.add_argument("--fps", type=float, default=30), a.add_argument("--width", type=int, default=960)
a.add_argument("--samples", type=int, default=12), a.add_argument("--off", action="store_true"), a.add_argument("--view", default="pool"), a.add_argument("--strength", type=float, default=.8)
a = a.parse_args()
sys.argv = sys.argv[:1]
import look  # noqa: E402

rflib, LONG, WIDE, WATER = look.rflib, look.LONG, look.WIDE, look.WATER
TILE, LOOP, MOST = 1.7, 6.4, 5.0
VIEWS = {"pool": ((2.6, .9, 1.75), (6.4, -3.1, -.9), 26), "close": ((3.2, -.4, 1.5), (4.4, -2.4, -1.0), 30)}
RES = 110  # pixels a metre of the picture laid on the floor
OFF = 3    # metres of it past the pool's edges (the point meant is past a wall for a pixel on the wall)


def block():
    b = np.fromfile(a.block, np.uint8)
    n, f, d = b[:12].view(np.int32)
    return b[12:].reshape(f, n, n, d).astype(np.float32) / 255 * MOST


B = block()


def look_up(u, v, w):
    """The block at u, v, w (turns), blended as the graphics card does."""
    f, n = B.shape[0], B.shape[1]
    w = w * f - .5
    k = int(math.floor(w))
    s = B[k % f] * (1 - (w - k)) + B[(k + 1) % f] * (w - k)
    x, y = u * n - .5, v * n - .5
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - ix)[..., None], (y - iy)[..., None]
    g = lambda i, j: s[(iy + j) % n, (ix + i) % n]
    return (g(0, 0) * (1 - fx) + g(1, 0) * fx) * (1 - fy) + (g(0, 1) * (1 - fx) + g(1, 1) * fx) * fy


W, H = (LONG + 2 * OFF) * RES, (WIDE + 2 * OFF) * RES
X = (np.arange(W)[None, :] + .5) / RES - OFF + np.zeros((H, 1))
Y = (np.arange(H)[:, None] + .5) / RES - OFF + np.zeros((1, W))  # the map's y, 0 to WIDE (Blender's is -y)


def light(t):
    ta, tb = (t / LOOP) % 1, (t / (LOOP * 1.13) + .41) % 1
    m = look_up(X / TILE, Y / TILE, ta)
    n = look_up((.766 * X - .643 * Y) / (TILE * 1.31) + .37, (.643 * X + .766 * Y) / (TILE * 1.31) + .37, tb)
    p = np.clip((.5 + .25 * (np.sin(.9 * X + .37 * Y) + np.sin(1.1 * Y - .53 * X + 1)) - .3) / .4, 0, 1)
    p = (p * p * (3 - 2 * p))[..., None]
    m = m * (1 - p) + n * p
    depth = 1.1 + 1.2 * np.clip((X / LONG - .35) / .35, 0, 1) + WATER
    v = np.where(depth < .8, m[..., 0] + (m[..., 1] - m[..., 0]) * np.clip((depth - .25) / .55, 0, 1), m[..., 1] + (m[..., 2] - m[..., 1]) * np.clip((depth - .8) / 1.2, 0, 1))
    amount = a.strength * np.exp(-.7 * np.maximum(depth - 1.6, 0))
    side = np.clip(v - 1, -1, 2)
    rgb = np.stack([1 + amount * (v - 1) * (1 + .05 * side * c) for c in (1, 0, -1)], -1)
    return np.maximum(rgb, 0)


def lay():
    """Multiplies the tiles' own colour by the picture, looked up where the bent view through the water meets the floor."""
    slots = []
    for name in ("PL_Tile", "PL_Mosaic"):
        nt = rflib.material(name).node_tree
        b = nt.nodes["Principled BSDF"]
        lk = nt.links.new
        src = b.inputs["Base Color"].links[0].from_socket
        geo = nt.nodes.new("ShaderNodeNewGeometry")
        p, i = nt.nodes.new("ShaderNodeSeparateXYZ"), nt.nodes.new("ShaderNodeSeparateXYZ")
        lk(geo.outputs["Position"], p.inputs[0]), lk(geo.outputs["Incoming"], i.inputs[0])

        def m(op, x, y=None, z=None):
            n = nt.nodes.new("ShaderNodeMath")
            n.operation = op
            for k, v in enumerate((x, y, z)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[k].default_value = v
                else:
                    lk(v, n.inputs[k])
            return n.outputs[0]
        ramp = m("MINIMUM", m("MAXIMUM", m("DIVIDE", m("SUBTRACT", m("DIVIDE", p.outputs[0], LONG), .35), .35), 0.), 1.)
        floor = m("SUBTRACT", -1.1, m("MULTIPLY", ramp, 1.2))
        t = m("DIVIDE", m("SUBTRACT", p.outputs[2], floor), m("MAXIMUM", i.outputs[2], .2))
        x, y = m("SUBTRACT", p.outputs[0], m("MULTIPLY", i.outputs[0], t)), m("SUBTRACT", p.outputs[1], m("MULTIPLY", i.outputs[1], t))
        uv = nt.nodes.new("ShaderNodeCombineXYZ")
        lk(m("DIVIDE", m("ADD", x, OFF), LONG + 2 * OFF), uv.inputs[0]), lk(m("DIVIDE", m("ADD", m("MULTIPLY", y, -1.), OFF), WIDE + 2 * OFF), uv.inputs[1])
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.extension = "EXTEND"
        slots.append(tex)
        lk(uv.outputs[0], tex.inputs[0])
        mul = nt.nodes.new("ShaderNodeVectorMath")
        mul.operation = "MULTIPLY"
        lk(src, mul.inputs[0])
        wet = nt.nodes.new("ShaderNodeMix")
        wet.data_type = "VECTOR"
        wet.inputs[4].default_value = (1, 1, 1)
        lk(tex.outputs[0], wet.inputs[5]), lk(m("LESS_THAN", p.outputs[2], WATER), wet.inputs[0])
        lk(wet.outputs[1], mul.inputs[1]), lk(mul.outputs[0], b.inputs["Base Color"])
    return slots


def main():
    os.makedirs(a.out, exist_ok=True)
    sc, cam = look.oil.setup(a.tex, a.src, a.width, round(a.width * .5625), a.samples, sun=(40, 0, 38))
    sc.cycles.max_bounces, sc.cycles.transmission_bounces, sc.cycles.transparent_max_bounces = 5, 4, 12
    sc.render.threads_mode, sc.render.threads = "FIXED", int(os.environ.get("THREADS", 4))
    look.pool(look.oil.new("Pool"))
    look.water(look.oil.new("Water"))
    ground = rflib.Piece("Ground")          # plain ground round it
    for x0, x1, y0, y1 in ((-12, -.3, -20, 15), (LONG + .3, 30, -20, 15), (-.3, LONG + .3, .3, 15), (-.3, LONG + .3, -20, -WIDE - .3)):
        ground.box(((x0 + x1) / 2, (y0 + y1) / 2, -.06), (x1 - x0, y1 - y0, .1), "RF_Concrete", 0)
    ground.build()
    slots = [] if a.off else lay()
    # The surface moves too: its small waves drift.
    wave = next(n for n in bpy.data.materials["Water"].node_tree.nodes if n.type == "TEX_NOISE")
    wave.noise_dimensions = "4D"
    look.oil.aim(cam, *VIEWS[a.view])
    first, last = (int(v) for v in a.frames.split(":"))
    for f in range(first, last):
        t = f / a.fps
        wave.inputs["W"].default_value = t * .9
        if slots:
            # A new picture each time: Cycles keeps the first one it was given.
            old, img = slots[0].image, bpy.data.images.new(f"Light{f}", W, H, float_buffer=True)
            img.colorspace_settings.name = "Non-Color"
            px = np.ones((H, W, 4), np.float32)
            px[..., :3] = light(t)
            img.pixels.foreach_set(px.ravel())
            for s in slots:
                s.image = img
            if old:
                bpy.data.images.remove(old)
        sc.render.filepath = f"{a.out}/{f:04d}.jpg"
        bpy.ops.render.render(write_still=True)
    print("DONE", first, last, flush=True)


main()
