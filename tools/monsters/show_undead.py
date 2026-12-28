"""Pictures of the troll and the dead on plain ground, as sculpted, before anything is made light for the game.

  python3 tools/monsters/show_undead.py <out.jpg> <WxH> <samples> [--clay] [--coat=moor] [--man=x,y] [--of=troll] <shape.npz>[,more.npz] "eye;look;lens" ...

Every shape file named is put in the same place, so a body and what it wears come as two files."""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(HERE, "../party_line"))
import look_undead as look  # noqa: E402
from show_onlooker import camera, mesh, person, plain, setup, stage  # noqa: E402


def put(shape, coat, clay=False):
    g = np.load(shape)
    if "P" in g.files:
        marks = {k: g[k] for k in g.files if k.startswith("M_")}
        mesh("skin", g["P"], g["F"], plain("clay", (0.42, 0.39, 0.36), 0.5) if clay else look.troll(coat), marks)
    for k in map(str, g["kinds"]):
        mat = plain(k, (0.45, 0.36, 0.26)) if clay and k != "eye" else look.dead(k, coat) if coat in look.DEAD else look.eye(coat) if k == "eye" else look.hard(k, coat)
        mesh(k, g[f"H_{k}_P"], g[f"H_{k}_F"], mat, {m[len(f"H_{k}_"):]: g[m] for m in g.files if m.startswith(f"H_{k}_M_")})


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    opt = dict(a[2:].split("=") if "=" in a else (a[2:], "1") for a in sys.argv[1:] if a.startswith("--"))
    out, size, samples, shapes, *views = args
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for s in shapes.split(","):
        put(s, opt.get("coat", "moor"), "clay" in opt)
    stage()
    if "man" in opt:
        person(*map(float, opt["man"].split(",")))
    setup(size, int(samples), float(opt.get("light", 0)))
    for i, v in enumerate(views):
        eye, to, lens = v.split(";")
        camera(eval(eye), eval(to), float(lens))
        bpy.context.scene.render.filepath = out if len(views) == 1 else out.replace(".jpg", f"_{i}.jpg")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
