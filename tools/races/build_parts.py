"""Puts what a race has that a human has not (docs/design/races.md "The looks") on the pawn's own finished body: horns, tusks, claws, a
tail, locks of fur, one mesh per race and body, on the body's own skeleton. Run in Blender after the bodies are built:

    blender -b --python tools/races/build_parts.py -- <CreatorX.fbx> <assets/mh_races> <out folder> [race ...]

Reads parts_<race>_<f|m>.npz (tools/races/parts.py), fur_<race>_<f|m>.npz (fur.py) and skin_<f|m>.npz, the plain skin they were made on
(mh_races.py), and writes RaceParts_<race>_<body>.fbx with _LOD1..3. Meshes, levels of detail and the way every piece follows the sliders
and the face are the kin's own (tools/kin/build_parts.py); only the race's own shape keys are added to what they follow.

UV0 round and along in metres (a lock: its strands), UV1 the root's place on the skin sheet, UV2 what it is (KIND + PLACE) and how far
along; vertex colour a tone against the race's colour for that piece, over TONE (a lock and a furred tail: the coat's masks)."""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "kin"))
import build_parts as own  # noqa: E402

if not hasattr(own, "Pieces"):      # both files have the same name, and Python finds the one it is running first
    import importlib.util
    spec = importlib.util.spec_from_file_location("kin_build_parts", os.path.join(HERE, "..", "kin", "build_parts.py"))
    own = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(own)
import fur  # noqa: E402
import parts  # noqa: E402

KIND = {"claw": 2.0, "tail": 4.0, "horn": 8.0, "spur": 8.0, "tusk": 9.0}     # beside the kin's (RaceMaterials.h); 3 and 7 are a mouth's
own.KIND.update(KIND)
TONE = 1.3              # a vertex colour holds up to 1, a tone up to this
SLOTS = ("RaceSolid", "KinFur", "KinSolid")
SEX = {"CreatorFemale": "f", "CreatorMale": "m"}
CELL = (0.0, 0.0, 0.0016, 0.0050)       # metres: how coarse the solid pieces are at each level (0 as made)
FEWEST = 10             # triangles: a piece that would have less keeps the level before


def lined_up(plain, body):
    """MakeHuman's plain skin on the finished body: the same height, then nearest to nearest on the head (its top 25 cm), which is where
    the two can differ. Metres."""
    k = np.ptp(body[:, 2]) / np.ptp(plain[:, 2])
    p = plain * k
    p = p + np.array([(np.ptp(body[:, 0]) / 2 + body[:, 0].min()) - (np.ptp(p[:, 0]) / 2 + p[:, 0].min()), 0, body[:, 2].min() - p[:, 2].min()])
    top, tip = body[:, 2] > body[:, 2].max() - 0.25, p[:, 2] > p[:, 2].max() - 0.25
    p[:, 1] += body[top, 1].mean() - p[tip, 1].mean()
    some = body[np.nonzero(top)[0][::3]]
    for _ in range(8):
        at, _ = own.match(some, p)
        p += np.median(some - p[at], 0)
    return p, k


def joints(rig, scale):
    return {b.name: np.array((rig.matrix_world @ b.head_local)[:]) * scale for b in rig.data.bones}


def tail_line(rig, scale):
    bones = sorted(b.name for b in rig.data.bones if b.name.startswith("tail_") and b.name[5:].isdigit())
    if not bones:
        raise SystemExit("races: this body has no tail bones")
    at = joints(rig, scale)
    end = np.array((rig.matrix_world @ rig.data.bones[bones[-1]].tail_local)[:]) * scale
    return bones, np.array([at[b] for b in bones] + [end])


def tail_weights(bones, line, t):
    """A point this far along the tail (0 .. 1 of the joints' count) between its two nearest bones' middles."""
    at = np.clip(np.asarray(t) * len(bones) - 0.5, 0, len(bones) - 1)
    low = np.minimum(at.astype(int), len(bones) - 2)
    return [[(bones[a], 1 - b), (bones[a + 1], b)] for a, b in zip(low, at - low)]


def normals(p, faces):
    out = np.zeros_like(p)
    tri = own.triangles(faces)
    n = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
    for i in range(3):
        np.add.at(out, tri[:, i], n)
    return own.unit(out)


def split(p, faces, uv):
    """Points doubled where the picture's edge runs over a piece: (which point each new one was, faces, uv)."""
    corner = np.concatenate([np.asarray(f) for f in faces])
    _, first, to = np.unique(np.c_[corner, np.round(uv * 1e5).astype(np.int64)], axis=0, return_index=True, return_inverse=True)
    to = to.reshape(-1)
    ends = np.cumsum([len(f) for f in faces])
    return corner[first], [tuple(int(i) for i in to[a - len(f):a]) for a, f in zip(ends, faces)], uv[first]


def islands(n, faces):
    """The loose pieces: a number for every point."""
    parent = np.arange(n)
    tri = own.triangles(faces)
    for _ in range(200):
        low = parent[tri].min(1)
        before = parent.copy()
        for i in range(3):
            np.minimum.at(parent, tri[:, i], low)
        parent = parent[parent]
        if np.array_equal(before, parent):
            break
    return parent


def merged(p, faces, cell):
    return len({frozenset(g) for g in ({tuple(q) for q in np.floor(p[list(f)] / cell).astype(int)} for f in faces) if len(g) > 2})


def assemble(body, race, sex, folder, plain, lined, k, reach, level):
    """One level of detail."""
    out = own.Pieces()
    share = own.LODS[level]
    file = os.path.join(folder, f"parts_{race}_{sex}.npz")
    furry = os.path.join(folder, f"fur_{race}_{sex}.npz")
    rng = np.random.default_rng(3)
    mine_race = "Race" + race.capitalize()

    def rooted(root):
        """Where a bit of plain skin is on the finished body, and the three points of it nearest: they carry the piece."""
        spots, to = np.unique(root, axis=0, return_inverse=True)
        spots, to = lined[own.match(spots, plain)[0]], to.reshape(-1)
        tri, bary = np.zeros((len(spots), 3), dtype=int), np.zeros((len(spots), 3))
        for i, q in enumerate(spots):
            d = np.linalg.norm(body.co - q, axis=1)
            tri[i] = np.argpartition(d, 3)[:3]
            bary[i] = 1 / (d[tri[i]] + 2e-4) ** 2
        return spots[to], tri[to], (bary / bary.sum(1, keepdims=True))[to]

    if os.path.exists(file):
        with np.load(file) as d:
            d = {key: d[key] for key in d.files}
        ends = np.cumsum(d["size"].astype(int))
        faces = [tuple(int(i) for i in d["corner"][a - n:a]) for a, n in zip(ends, d["size"].astype(int))]
        spot, tri, bary = rooted(d["root"].astype(np.float64))
        # A hand or a foot the skeleton makes bigger makes what grows on it bigger too, so it goes in smaller.
        smaller = np.array([1.0, 1 / reach["hand"], 1 / reach["foot"], 1.0])[d["place"]][:, None]
        p = spot + (d["p"] - d["root"]).astype(np.float64) * k * smaller
        n = normals(p, faces)
        which = islands(len(p), faces)
        pick, faces2, uv = split(p, faces, d["uv"].astype(np.float64))
        for piece in np.unique(which):
            mine = [f for f in faces2 if which[pick[f[0]]] == piece]
            used = np.unique(np.concatenate([np.asarray(f) for f in mine]))
            back = np.full(len(pick), -1)
            back[used] = np.arange(len(used))
            at = pick[used]
            kind, place = parts.KINDS[d["kind"][at[0]]], ("head", "hands", "feet", "tail")[d["place"][at[0]]]
            mine = [tuple(int(back[i]) for i in f) for f in mine]
            # Its own shapes beside those of the skin it grows from (an orc's tusks): the piece's own move on top of its root's.
            extra = {}
            for name in (key[5:] for key in d if key.startswith("move_") and np.abs(d[key][at]).max() > 1e-5):
                skin_move = body.keys.get(mine_race + name)
                here = 0.0 if skin_move is None else (skin_move[tri[at]] * bary[at][..., None]).sum(1)
                extra[mine_race + name] = here + d["move_" + name][at].astype(np.float64) * k
            cell = next((c for c in CELL[level::-1] if c == 0 or merged(p[at], mine, c) >= FEWEST), 0.0)
            out.add(p[at], mine, 0, tri[at], bary[at], uv[used], body.uv[tri[at][:, 0]], kind, uv[used][:, 1:] / max(uv[used][:, 1].max(), 1e-6),
                    np.c_[np.clip(d["col"][at] / TONE, 0, 1), np.ones(len(at))], n[at], bones=[[("head", 1.0)]] * len(at) if place == "head" and kind == "horn" else None,
                    place=place, cell=cell, extra=extra)
    if race in parts.TAILS:
        bones, line = tail_line(body.rig, body.scale)
        q = parts.tail(None, line, parts.TAILS[race])
        seat = np.linalg.norm(body.co - line[0], axis=1).argmin()
        n = normals(q["p"], q["faces"])
        pick, faces, uv = split(q["p"], q["faces"], q["uv"])
        t = q["along"][pick]
        out.add(q["p"][pick], faces, 0, [seat] * 3, 1 / 3, uv, body.uv[seat][None], "tail", t, np.c_[np.clip(q["col"][pick] / TONE, 0, 1), np.ones(len(pick))], n[pick],
                bones=tail_weights(bones, line, t), place="tail", cell=CELL[level] * 1.5)
    if race in fur.RACES:
        with np.load(furry) as d:
            d = {key: d[key] for key in d.files}
        spot, tri, bary = rooted(d["root"].astype(np.float64))
        lines = spot[:, None] + (d["line"] - d["root"][:, None]).astype(np.float64) * k
        order = rng.permutation(len(lines))[:max(1, int(len(lines) * share))]
        skin = normals(body.co, body.polygons)
        up = own.unit((skin[tri[order]] * bary[order][..., None]).sum(1))
        wide = own.WIDTH * rng.uniform(0.8, 1.35, len(order)) * min(share ** -0.6, 4.5) * np.clip(d["long"][order] / 0.025, 0.6, 1.5)
        p, faces, uv, along, up = own.cards(lines[order], up, wide, share)
        neck = joints(body.rig, body.scale)["head"][2] - 0.06
        out.add(p, faces, 1, np.repeat(tri[order], 8, 0), np.repeat(bary[order], 8, 0), uv, np.repeat(d["uv"][order], 8, 0), "lock", along, np.repeat(d["mask"][order], 8, 0), up,
                place=np.repeat(np.where(lines[order][:, 0, 2] > neck, own.PLACE["head"], 0.0), 8))
        bones, line = tail_line(body.rig, body.scale)
        solid, lines, where, mask, _, away = fur.tail(line)
        seat = np.linalg.norm(body.co - line[0], axis=1).argmin()
        n = normals(solid["p"], solid["faces"])
        pick, faces, uv = split(solid["p"], solid["faces"], solid["uv"])
        t = solid["along"][pick]
        out.add(solid["p"][pick], faces, 2, [seat] * 3, 1 / 3, uv * [2, 1 / own.HAIR_TILE], body.uv[seat][None], "coat", t, solid["mask"][pick], n[pick],
                bones=tail_weights(bones, line, t), place="tail", cell=CELL[level] * 1.5)
        order = rng.permutation(len(lines))[:max(1, int(len(lines) * share))]
        p, faces, uv, along, up = own.cards(lines[order], away[order], own.WIDTH * 1.6 * rng.uniform(0.8, 1.3, len(order)) * min(share ** -0.6, 4.0), share)
        out.add(p, faces, 1, [seat] * 3, 1 / 3, uv, body.uv[seat][None], "lock", along, np.repeat(mask[order], 8, 0), up,
                bones=[w for w in tail_weights(bones, line, where[order]) for _ in range(8)], place="tail")
    return out


def races_in(folder, sex):
    return sorted({f.split("_")[1] for f in os.listdir(folder) if f.startswith(("parts_", "fur_")) and f.endswith(f"_{sex}.npz")})


def reaches(base):
    """The race's hands and feet as the skeleton makes them (creator.json "races")."""
    import json
    with open(os.path.join(HERE, "..", "makehuman", "creator.json"), encoding="utf-8") as f:
        return next(b["config"]["races"] for b in json.load(f)["bases"] if b["name"] == base)


def main(body=None):
    args = sys.argv[sys.argv.index("--") + 1:]
    source, folder, target = args[:3]
    base = os.path.splitext(os.path.basename(source))[0]
    sex = SEX[base]
    os.makedirs(target, exist_ok=True)
    body = body or own.Body(source)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    with np.load(os.path.join(folder, f"skin_{sex}.npz")) as d:
        plain = d["p"].astype(np.float64)
    lined, k = lined_up(plain, body.co)
    far = own.match(body.co[::41], lined)[1]
    print(f"races: the plain skin lies {np.median(far) * 1000:.1f} mm from {base}'s, {np.percentile(far, 95) * 1000:.1f} at most of it", flush=True)
    if np.percentile(far, 95) > 0.012:
        raise SystemExit("races: this body is another one than the races were made on: run tools/makehuman/mh_races.py and tools/races/parts.py again")
    rig = body.rig
    rig.data.transform(rig.matrix_world)
    rig.matrix_basis.identity()
    reach = reaches(base)
    keys, scale = body.keys, body.scale
    if scale == 1.0:
        rig.data.transform(np.diag([100.0, 100, 100, 1]).tolist())
        body.scale = 0.01       # the skeleton is in centimetres from here on
    for race in args[3:] or races_in(folder, sex):
        mine = "Race" + race.capitalize()
        if mine + "Head" not in keys:
            raise SystemExit(f"races: {base} has no {mine}Head: build the bodies first (art step creator-bodies)")
        body.keys = {key: d for key, d in keys.items() if not key.startswith(("Race", "Kin", "Imp", "Orc", "Harpy")) or key.startswith(mine)}
        nothing = {"faces": np.array([], dtype=str), "KinHead_i": np.zeros(0, dtype=int), "KinHead_d": np.zeros((0, 3))}
        for level in range(len(own.LODS)):
            title = f"RaceParts_{race}_{base}" + (f"_LOD{level}" if level else "")
            pieces = assemble(body, race, sex, folder, plain, lined, k, reach[mine], level)
            obj, morphs = own.write(body, nothing, pieces, title, target, slots=SLOTS)
            obj.parent = rig
            obj.modifiers.new("Armature", "ARMATURE").object = rig
            own.export(rig, obj, os.path.join(target, title + ".fbx"))
            print(f"races: {title}: {pieces.n} points, {sum(len(f) - 2 for _, f in pieces.faces)} triangles, {morphs} morphs", flush=True)
            if "RACE_KEEP" not in os.environ:
                bpy.data.objects.remove(obj)
    if "RACE_KEEP" in os.environ:
        bpy.ops.wm.save_as_mainfile(filepath=os.environ["RACE_KEEP"])
    return body


if __name__ == "__main__":
    main()
