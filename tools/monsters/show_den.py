"""Pictures of the dungeon monsters on plain ground, as sculpted: a person for size, one stage for all.

  python3 tools/monsters/show_den.py <what>:<kind> <shape.npz> <out.jpg> <WxH> <samples> [--man=x,y] [--clay] "eye;look;lens" ..."""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(HERE, "../party_line"))
import look  # noqa: E402
import look_den  # noqa: E402
import show_onlooker as stage_  # noqa: E402
from show_onlooker import camera, mesh, person, plain, setup, stage  # noqa: E402


def material(what, kind, part):
    if what == "spider":
        return {"skin": look_den.shell, "bristle": look_den.bristle, "bead": look_den.bead, "fang_long": look_den.fang_black, "claw": look_den.fang_black}.get(part, lambda k: look.hard("fang"))(kind)
    return getattr(look_den, f"{what}_part")(kind, part)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    who, shape, out, size, samples, *views = args
    what, kind = who.split(":")
    man = next((a.split("=")[1] for a in sys.argv if a.startswith("--man=")), "")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    clay = "--clay" in sys.argv
    g = np.load(shape)
    if len(g["P"]):
        mesh("skin", g["P"], g["F"], plain("clay", (0.42, 0.39, 0.36), 0.5) if clay else material(what, kind, "skin"), {k: g[k] for k in g.files if k.startswith("M_")})
    for k in map(str, g["kinds"]):
        o = mesh(k, g[f"H_{k}_P"], g[f"H_{k}_F"], plain(k, (0.5, 0.44, 0.36)) if clay else material(what, kind, k), {m[len(f"H_{k}_"):]: g[m] for m in g.files if m.startswith(f"H_{k}_M_")})
        if f"H_{k}_NN" in g.files:
            o.data.normals_split_custom_set_from_vertices(g[f"H_{k}_NN"])
    stage()
    if man:
        person(*map(float, man.split(",")))
    setup(size, int(samples))
    for i, v in enumerate(views):
        eye, to, lens = v.split(";")
        camera(eval(eye), eval(to), float(lens))
        bpy.context.scene.render.filepath = out if len(views) == 1 else out.replace(".jpg", f"_{i}.jpg")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
