"""Grows the styles of lifelike_styles.json (hair_lifelike.py) on a body and writes them as grooms, beside the grooms
grow_hair.py makes and without touching those: a trial (docs/design/hair-physics.md "Lifelike long hair").

    blender -b --python tools/makehuman/grow_lifelike.py -- <Body.fbx> <out folder> [--styles A,B] [--count-scale 1]

Writes <Style>.abc (its guides marked groom_guide, as grow_hair.make_curves does) and lifelike.json. The drawn strands carry the
waves and the guides hang straight, so the physics can swing the guides and never has to hold a wave up."""
import argparse
import json
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import grow_hair  # noqa: E402
import hair_lifelike  # noqa: E402


def curves_of(style, head):
    """All curves of a style, drawn strands first and guides last: points from the head bone, sizes, radii, guide flags."""
    pts, end, m = style["points"], style["end"], style["points"].shape[1]
    keep = np.arange(m)[None] <= end[:, None]
    along = np.arange(m)[None] / end[:, None]
    radius = 0.5 * style["width"][:, None] * (1 - 0.72 * np.clip((along - 0.55) / 0.45, 0, 1))
    baby, guides = style["baby"], style["hanging"]
    b = baby.shape[1]
    baby_r = 0.5 * style["baby_width"][:, None] * (1 - 0.7 * np.linspace(0, 1, b)[None])
    points = np.concatenate([pts[keep], baby.reshape(-1, 3), guides.reshape(-1, 3)]) - head
    sizes = np.concatenate([end + 1, np.full(len(baby), b), np.full(len(guides), guides.shape[1])])
    radii = np.concatenate([radius[keep], baby_r.ravel(), np.full(guides.shape[0] * guides.shape[1], 0.00004)])
    flags = np.concatenate([np.zeros(len(pts) + len(baby)), np.ones(len(guides))]).astype(np.int32)
    return points.astype(np.float32), sizes.astype(int), radii.astype(np.float32), flags


def write(name, style, head, path):
    points, sizes, radii, flags = curves_of(style, head)
    curves = bpy.data.hair_curves.new(name)
    curves.add_curves(sizes.tolist())
    curves.set_types(type="POLY")
    curves.position_data.foreach_set("vector", points.ravel())
    radius = curves.attributes.get("radius") or curves.attributes.new("radius", "FLOAT", "POINT")
    radius.data.foreach_set("value", radii)
    curves.attributes.new("groom_guide", "INT", "CURVE").data.foreach_set("value", flags)
    obj = bpy.data.objects.new(name, curves)
    bpy.context.scene.collection.objects.link(obj)
    grow_hair.export_abc(obj, path)
    bpy.data.objects.remove(obj)
    return {"strands": int((flags == 0).sum()), "guides": int(flags.sum()), "points": int(sizes[flags == 0].sum())}


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("body")
    ap.add_argument("out")
    ap.add_argument("--styles", default="")
    ap.add_argument("--count-scale", type=float, default=1.0)
    ap.add_argument("--seed", type=int, default=7)
    a = ap.parse_args(args)
    a.body, a.out = os.path.abspath(a.body), os.path.abspath(a.out)
    with open(os.path.join(HERE, "lifelike_styles.json")) as f:
        styles = json.load(f)["styles"]
    verts, tris, head, neck, _, arms, bone_of = grow_hair.load_body(a.body, "")
    body = grow_hair.Body(verts, tris, head, neck, arms, bone_of)
    os.makedirs(a.out, exist_ok=True)
    made = {}
    for name in [s for s in a.styles.split(",") if s] or list(styles):
        style = hair_lifelike.grow(body, styles[name], grow_hair.scalp_frame, grow_hair.hairline_elevation,
                                   np.random.default_rng(a.seed), a.count_scale, log=grow_hair.log)
        made[name] = write(name, style, head, os.path.join(a.out, name + ".abc"))
        grow_hair.log(name, made[name])
    with open(os.path.join(a.out, "lifelike.json"), "w") as f:
        json.dump(made, f, indent=1)


if __name__ == "__main__":
    main()
