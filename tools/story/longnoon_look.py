"""What longnoon.py made: `position` writes where on the head every point of the skin's sheet is; a view's name renders it to
<out>/<view>.jpg (front, left, scar, under, slot, chip, all from the scene's own places); `export` bakes and writes the game's files."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

out, *what = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.open_mainfile(filepath=f"{out}/longnoon.blend")
s = bpy.context.scene
O = {n: bpy.data.objects[n] for n in ("LongnoonHead", "LongnoonSlot", "LongnoonChip")}
hold = np.array([0, -.062, 1.698 + .088])
s.render.engine = "CYCLES"
s.cycles.device = "CPU"
s.render.threads_mode, s.render.threads = "FIXED", 3


def position(size=1024):
    me = O["LongnoonHead"].data
    me.calc_loop_triangles()
    co = np.array([v.co[:] for v in me.vertices]) + hold
    slot = [i for i, m in enumerate(me.materials) if m.name == "LongnoonSkin"][0]
    uv = np.empty(len(me.loops) * 2, "f4")
    me.uv_layers["uv"].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    pos, got = np.zeros((size, size, 3)), np.zeros((size, size), bool)
    for t in me.loop_triangles:
        if t.material_index != slot:
            continue
        a = uv[list(t.loops)] * size - .5
        p = co[list(t.vertices)]
        x0, y0 = np.maximum(np.floor(a.min(0)).astype(int) - 1, 0)
        x1, y1 = np.minimum(np.ceil(a.max(0)).astype(int) + 2, size)
        X, Y = np.meshgrid(np.arange(x0, x1), np.arange(y0, y1))
        d = (a[1] - a[0])[0] * (a[2] - a[0])[1] - (a[2] - a[0])[0] * (a[1] - a[0])[1]
        if abs(d) < 1e-9:
            continue
        w1 = ((X - a[0][0]) * (a[2] - a[0])[1] - (a[2] - a[0])[0] * (Y - a[0][1])) / d
        w2 = ((a[1] - a[0])[0] * (Y - a[0][1]) - (X - a[0][0]) * (a[1] - a[0])[1]) / d
        w0 = 1 - w1 - w2
        e = -.35
        ok = (w0 > e) & (w1 > e) & (w2 > e)
        new = ok & ~got[y0:y1, x0:x1]
        pos[y0:y1, x0:x1][new] = (w0[..., None] * p[0] + w1[..., None] * p[1] + w2[..., None] * p[2])[new]
        got[y0:y1, x0:x1] |= ok
    pos[~got] = 9
    np.save(f"{out}/position.npy", pos[::-1])      # rows from the top


def light():
    w = bpy.data.worlds.new("w")
    s.world = w
    w.use_nodes = True
    n, l = w.node_tree.nodes, w.node_tree.links
    sky = n.new("ShaderNodeTexGradient")
    w.node_tree.nodes["Background"].inputs[0].default_value = (.18, .23, .30, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = .55
    n.remove(sky)
    for name, at, size, power, colour in (("key", (.9, -1.1, .9), .5, 26, (1, .86, .68)), ("rim", (-.8, .9, .6), .4, 22, (.62, .78, 1)), ("low", (-.7, -1.2, -.5), .9, 5, (.8, .85, 1))):
        d = bpy.data.lights.new(name, "AREA")
        d.size, d.energy, d.color = size, power, colour
        q = bpy.data.objects.new(name, d)
        q.location = at
        q.rotation_euler = (Vector((0, 0, -.18)) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        s.collection.objects.link(q)


VIEWS = {  # camera, look, lens, what is there, the head's turn to its left
    "front": ((.30, -.85, -.10), (0, 0, -.17), 70, "HS", 0), "left": ((.85, .06, -.08), (0, 0, -.17), 75, "HS", 0),
    "scar": ((.42, .10, -.02), None, 85, "HS", 0), "slot": ((.24, .06, .02), None, 100, "HS", 0), "under": ((.25, -.45, -.62), (0, 0, -.22), 75, "HS", 0),
    "chip": ((.055, -.16, -.04), (0, 0, -.084), 85, "C", 0), "chipall": ((.10, -.42, 0), (0, 0, -.045), 85, "C", 0)}


def view(name, wide=900, samples=40):
    cam, look, lens, there, turn = VIEWS[name]
    sc = np.load(f"{out}/scar.npz")["at"] - hold
    look = look or sc
    for k, o in O.items():
        o.hide_render = k[8] not in there
    O["LongnoonSlot"].location.z = .0125 if name == "slot" else 0
    c = bpy.data.cameras.new(name)
    c.lens, c.clip_start = lens, .01
    c.dof.use_dof, c.dof.focus_distance, c.dof.aperture_fstop = True, (Vector(cam) - Vector(look)).length, 11
    q = bpy.data.objects.new(name, c)
    q.location = cam
    q.rotation_euler = (Vector(look) - Vector(cam)).to_track_quat("-Z", "Y").to_euler()
    s.collection.objects.link(q)
    s.camera = q
    s.render.resolution_x, s.render.resolution_y = wide, int(wide * .8)
    s.cycles.samples, s.cycles.use_denoising = samples, True
    s.view_settings.view_transform = "AgX"
    s.render.image_settings.file_format = "JPEG"
    s.render.filepath = f"{out}/{name}.jpg"
    bpy.ops.render.render(write_still=True)


if "position" in what:
    position()
if set(what) & set(VIEWS):
    light()
    for w in what:
        if w in VIEWS:
            view(w, int(os.environ.get("WIDE", 900)), int(os.environ.get("SAMPLES", 40)))
if "export" in what:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import longnoon_bake
    longnoon_bake.export(out, O)
