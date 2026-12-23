"""The Concord shuttle as game models: every piece as GLB and data/ships/concord_shuttle.json, which the art commandlet and the drawing read.

    python3 tools/imperial/export_shuttle.py <out folder> [--only Hull,Pod]     (without --only it also writes the json)

`parts` says what moves and how: ramp, pod and vane turn about x, a leg slides along z, the chin gun turns about z and then x.
"""
import argparse
import json
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_models as E  # noqa: E402
import shuttle as S  # noqa: E402

LEVELS = {"Glass": (1, .35)}                                                            # clear glass can't use Nanite, so it brings its own far level


def main():
    a = argparse.ArgumentParser()
    a.add_argument("out")
    a.add_argument("--only", default="")
    a = a.parse_args()
    os.makedirs(a.out, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    models = {}
    for n in a.only.split(",") if a.only else S.PIECES:
        me = S.PIECES[n]().mesh()
        for i, m in enumerate(me.materials):
            if m.name == "IS_Rubber":                                                   # the starship's seals have a sheet for it (tools/starship/marks.py)
                me.materials[i] = bpy.data.materials.get("SS_Rubber") or bpy.data.materials.new("SS_Rubber")
        name, got = "CS_" + n, []
        for lod, share in enumerate(LEVELS.get(n, (1,))):
            q = E.thin(me, E.tris(me) * share, .1) if share < 1 else me
            got.append(E.tris(q))
            E.write(q, name, f"{a.out}/{name}_LOD{lod}.glb")
        models[name] = dict(triangles=got, slots=sorted(m.name for m in me.materials))
        print(name, got, flush=True)
    if a.only:
        return
    p = lambda v: [round(q, 3) for q in v]                                              # noqa: E731
    parts = [dict(model="CS_Ramp", moves="ramp", at=p(S.PIVOT["Ramp"]))]
    parts += [dict(model="CS_Pod", moves="pod", at=p(S.PIVOT[n]), mirror=n == "PodStarboard") for n in ("PodPort", "PodStarboard")]
    parts += [dict(model="CS_Vane", moves="vane", at=p(q)) for q in S.LIFTS]
    parts += [dict(model="CS_Leg", moves="leg", at=p(q)) for q in S.LEGS]
    chin = [dict(model="CS_ChinYaw", moves="chinYaw", at=p(S.CHIN)), dict(model="CS_ChinPitch", moves="chinPitch", at=p(S.PIVOT["ChinPitch"]))]
    fire = [dict(on=n, at=[0, 2.2, 0], radius=.475) for n in ("PodPort", "PodStarboard")]
    fire += [dict(on="", at=p((q[0], q[1], q[2] - .14)), radius=.30) for q in S.LIFTS]
    doc = dict(models=models, still=["CS_" + n for n in S.SHARED], fits={k: ["CS_" + n for n in v] for k, v in S.FIT.items()}, parts=parts, armed={"Lander": chin},
               # one frame a piece in the order still, fits, parts, armed: x, y, z, then the turn row by row; null: gone
               wreck={k: [w and [round(w[r][3], 3) for r in range(3)] + [round(w[r][c], 4) for r in range(3) for c in range(3)] for _, w in S.wreck(k)] for k in S.FIT},
               ramp=dict(shut=round(S.SHUT, 2), open=round(-S.OPEN, 2)), legUp=.6, fire=fire)
    path = os.path.join(HERE, "..", "..", "data", "ships", "concord_shuttle.json")
    with open(path, "w", newline="\n") as f:
        json.dump(doc, f, separators=(",", ":"))
        f.write("\n")
    print("models", len(models), "triangles", sum(m["triangles"][0] for m in models.values()))


if __name__ == "__main__":
    main()
