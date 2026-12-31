"""Films a cape on somebody who walks, runs, rolls and stands in the wind, and measures that it goes through nothing (docs/design/cloth.md
"Capes"). The game's own code moves it (`cloth --people`); Blender only draws.

    blender -b -P tools/cloth/cape_film.py -- <walk|roll|wind> <out folder> [first last step]     (first > last: only measured)

walk, roll: recordings of the CMU library (tools/mocap/cmu_take.py 16_25 127_23, then tools/mocap/pair/extract.py)."""
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "../mocap/pair")]
import body as body_  # noqa: E402
import cape as capes  # noqa: E402
import people  # noqa: E402
import people_film  # noqa: E402
import torn_film  # noqa: E402
from cast import P  # noqa: E402
from pose import Clip, I, Retarget, skin  # noqa: E402
from show_film import look  # noqa: E402

FPS = 30
SCENES = {  # the recording, who wears it, its colours, the wind (m/s), where the camera stands from the middle, and its lens
    "walk": dict(clip="cmu_16_25", who="woman", wind=(1.0, 0.6, 0.0), cam=(2.9, 2.9, 0.5), lens=42, colour=(38, 62, 74), trim=(150, 128, 92)),
    "roll": dict(clip="cmu_127_23", who="man", wind=(0.6, 0.0, 0.0), cam=(3.3, -0.9, 0.7), lens=38, colour=(112, 26, 24), trim=(176, 128, 52)),
    "wind": dict(clip="HoldStill", who="big", wind=(3.2, 2.4, 0.0), cam=(2.7, 3.1, 0.5), lens=42, colour=(58, 66, 40), trim=(140, 110, 70)),
}


def who(name):
    if name == "woman":
        return P(0.94, 0.0, 0.4, 0.5, ["female_casualsuit01"], None, "bob01", "young_darkskinned_female_diffuse.png")
    if name == "big":
        return P(1.05, 1.0, 0.45, 0.55, ["male_worksuit01"], None, "short02", "young_lightskinned_male_diffuse.png", builds=dict(massive=1.0, bigboned=0.5))
    return P(1.0, 1.0, 0.5, 0.6, ["male_casualsuit04"], "shoes02", "short02", "young_lightskinned_male_diffuse.png")


def lowest(body, frames):
    """The recordings' own floors aren't ours: the lowest skin of each frame, eased."""
    parts = [p for p in body["parts"] if p["name"] == "skin" or "shoes" in p["name"]]
    small = dict(body, parts=[dict(p, v=p["v"][:people.BODY_POINTS:5], W=p["W"][:people.BODY_POINTS:5]) for p in parts])
    low = np.array([min(v[:, 2].min() for v in skin(small, d, x)) for d, x in frames])
    return np.array([low[max(0, f - 2):f + 3].min() for f in range(len(low))])


def whole():
    """The faces of all of the skin, those under clothes too."""
    if not hasattr(whole, "faces"):
        faces, _, _, group = body_.topo(body_.B)
        whole.faces = faces[group == "body"]
    return whole.faces


def through(body, part, turn, at, moved):
    """How deep points of the cape are in the body, and under the ground, metres. Inside: a line from there meets the closed skin an odd number
    of times, whichever of three ways it goes (where an arm lies on the flank the nearest skin says nothing)."""
    at0 = next(i for i, p in enumerate(body["parts"]) if p["name"] == "skin")
    skinned, cape = skin(dict(body, parts=[body["parts"][at0], body["parts"][part]]), turn, at)
    points = cape + moved
    deep = np.zeros(len(points))
    tree = BVHTree.FromPolygons(skinned.tolist(), [q[:3].tolist() if q[3] == q[0] else q.tolist() for q in whole()])

    def odd(p, way):
        n, p = 0, Vector(p)
        while n < 40:
            hit = tree.ray_cast(p, way)[0]
            if hit is None:
                break
            n, p = n + 1, hit + way * 1e-4
        return n % 2 == 1

    ways_ = [Vector(w).normalized() for w in ((0.31, 0.52, 0.79), (-0.83, 0.21, -0.51), (0.13, -0.91, 0.38))]
    low, high = skinned.min(0), skinned.max(0)
    for n in np.nonzero(((points > low) & (points < high)).all(1))[0]:
        _, _, _, far = tree.find_nearest(Vector(points[n]))
        if far > 0.002 and sum(odd(points[n], w) for w in ways_) >= 2:
            deep[n] = far
    return deep, -points[:, 2].min()


def poking(body, part, turn, at, moves, f):
    """The points of what is worn under the cape that show through it: between them and the middle of their limb lies the cape."""
    solid = poking.solid = getattr(poking, "solid", None) or people.solid(body)
    tubes = np.array(solid.tubes(people.clipping().Solid.pose(turn, at)))
    skinned = skin(body, turn, at)
    cape = body["parts"][part]
    tree = BVHTree.FromPolygons((skinned[part] + moves[part][0][f]).tolist(), [list(dict.fromkeys(q)) for q in cape["f"].tolist()])
    a, bone = tubes[:, :3], tubes[:, 3:6] - tubes[:, :3]
    out = []
    for i, worn in enumerate(body["parts"]):
        if i == part or "/clothes/" not in worn.get("dir", ""):
            continue
        p = skinned[i] + (moves[i][0][f] if i in moves else 0)
        p = p[np.unique(worn["f"])]
        t = np.clip(((p[:, None] - a) * bone).sum(2) / np.maximum((bone ** 2).sum(1), 1e-8), 0, 1)
        on = a + bone * t[..., None]
        near = (np.linalg.norm(p[:, None] - on, axis=2) - tubes[:, 6] - (tubes[:, 7] - tubes[:, 6]) * t).argmin(1)
        for q, m in zip(p, on[np.arange(len(p)), near]):
            way = Vector(q - m)
            hit = tree.ray_cast(Vector(m), way.normalized(), way.length)
            if hit[0] is not None:
                out.append((way.length - hit[3], *q))
    return np.array(out or [(0.0, 0, 0, 0)])


def main():
    which, folder, *rest = sys.argv[sys.argv.index("--") + 1:]
    first, last, step = (int(x) for x in (rest + ["0", "9999", "1"][len(rest):])[:3])
    os.makedirs(folder, exist_ok=True)
    scene = SCENES[which]
    body = who(scene["who"])
    made = capes.make(body, colour=scene["colour"], trim=scene["trim"], work=f"/tmp/cloth_people/clothes/cape_{which}")
    body["parts"].append(made)
    part = len(body["parts"]) - 1
    if scene["clip"] == "HoldStill":
        way = Retarget(body, Clip("cmu_16_25"))
        frames = [way.at(24 + 0.5 * np.sin(f / 40)) for f in range(100)]
    else:
        way = Retarget(body, Clip(scene["clip"]))
        frames = [way.at(f) for f in range(way.c.L)]
        still = 30 if which == "roll" else 0
        frames += [frames[-1]] * still
    low = lowest(body, frames)
    frames = [(d, x - np.array([0, 0, z])) for (d, x), z in zip(frames, low)]
    count = len(frames)
    sc = torn_film.stage(1280, 720, int(os.environ.get("SAMPLES", 6)))
    fig = people_film.Dressed(body, 1 if first <= last else 0)
    gusts = [dict(frame=60, lasts=0.5, at=[*(frames[0][1][I["pelvis"]][:2] + [-1.8, 1.6]), 0.3], along=[0, 0, 0], out=24.0, radius=6.0)] if which == "wind" else []
    moves = people.move([(body, frames)], name="cape_" + which + str(first), wind=list(scene["wind"]), ground=0.0, gusts=gusts)[0]
    if first > last:
        body["parts"] = [dict(p, **{k: fig.fine[i][k] for k in ("v", "W", "f")}) if i in moves else p for i, p in enumerate(body["parts"])]
        for f in range(0, count, max(step, 1)):
            deep, under = through(body, part, *frames[f], moves[part][0][f])
            print("frame %3d: %4d points in, deepest %.1f cm at %s; under the ground %.1f cm" % (f, (deep > 0.004).sum(), deep.max() * 100, np.round(made["v"][deep.argmax()] if len(deep) == len(made["v"]) else 0, 2), under * 100))
            poke = poking(body, part, *frames[f], moves, f)
            print("frame %3d: %4d points of clothes through, most %.1f cm at height %.2f" % (f, (poke[:, 0] > 0.002).sum(), poke[:, 0].max() * 100, poke[poke[:, 0].argmax(), 3]))
        return
    path = np.array([x[I["pelvis"]] for _, x in frames])
    smooth = np.array([path[max(0, f - 14):f + 15].mean(0) for f in range(count)])
    for f in range(first, min(last, count - 1) + 1, step):
        turn, at = frames[f]
        fig.set(turn, at, moves, f)
        m = smooth[f]
        c = scene["cam"]
        look(sc, (m[0] + c[0], m[1] + c[1], 1.0 + c[2]), (m[0], m[1], 0.86), scene["lens"])
        sc.render.filepath = f"{folder}/{which}_{f:04d}.jpg"
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
