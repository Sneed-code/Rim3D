"""The animal kin's shapes as creator morphs (docs/design/kin.md): the same person's body with an animal's head, hands and feet.

tools/kin/shapes.py wrote, for each kin and body, how the skin's points move (assets/raw/kin/kin_<kin>_<body>.npz, private: made
from animal models). Here they become ordinary morph files on the base just built, in seconds and without a Blender build:

  Kin<Kin>Head, Kin<Kin>Body, KinHands, KinFeet   the shapes (hands and feet are the same for every furred kin;
                                       OWN_PAWS have theirs: KinLizardHands. A kin whose body is the pawn's own has no Body)
  Kin<Kin>Look<slider>                 what tells two of that kin apart (mh_kin_faces.py), -1 to 1; worn things but hats go along
  Kin<Kin>_<unit>                      what an ARKit face unit does differently on that head; the game gives it the kin's
                                       weight times the unit's, so the pawn's own face system moves the animal's face

Points are matched by where they are on the plain body, so a change in the order of the points does no harm; a changed base
body is reported and its kin left out."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import head_only  # noqa: E402
import mh_kin_faces  # noqa: E402

RAW = os.path.join(HERE, "..", "..", "assets", "raw", "kin")
KINS = ("panther", "wolf", "fox", "lizard", "snake", "skink")
OWN_PAWS = ("lizard", "snake")  # those with bScales in KinArt.h
LIKE = {"skink": "lizard"}  # another face of the same kin (FKinKind::Like): its hands and feet are that one's
NEAR = 4e-4  # metres: a point further from its partner than this is another point


def nearest(points, among):
    """For each point the nearest of `among` and its distance (metres), over a grid: Blender's Python has no scipy."""
    size = 0.01
    cells = {}
    for i, key in enumerate(map(tuple, np.floor(among / size).astype(int))):
        cells.setdefault(key, []).append(i)
    index = np.zeros(len(points), dtype=int)
    far = np.full(len(points), np.inf)
    steps = [(x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1)]
    for n, (p, key) in enumerate(zip(points, map(tuple, np.floor(points / size).astype(int)))):
        near = [i for s in steps for i in cells.get((key[0] + s[0], key[1] + s[1], key[2] + s[2]), ())]
        if near:
            d = ((among[near] - p) ** 2).sum(1)
            k = int(d.argmin())
            index[n], far[n] = near[k], np.sqrt(d[k])
    return index, far


def part_of(name):
    """Which of the pawn's meshes this is, by the name MakeHuman gives it."""
    low = name.lower()
    for word, part in (("anatomy_body", "body"), (".body", "body"), ("high-poly", "eyes"), ("teeth", "hide"), ("tongue", "hide"),
                       ("eyelash", "hide"), ("eyebrow", "hide")):
        if word in low:
            return part
    return ""


def shapes(plain, kin, name, log=print):
    """The morph files' contents by morph name, on the plain body `plain` (mesh name: positions in metres, flat)."""
    body = max((n for n in plain if part_of(n) == "body"), key=lambda n: len(plain[n]), default="")
    if not body:
        log("kin: no body mesh among", ", ".join(plain))
        return {}
    # The builds' own units and origin may not be the finished body's: the two boxes round the same skin say how they differ.
    own = np.asarray(plain[body], dtype=np.float64).reshape(-1, 3)
    made = np.asarray(kin["body"], dtype=np.float64)
    size = float(np.median(np.ptp(made, axis=0) / np.maximum(np.ptp(own, axis=0), 1e-9)))
    shift = made.min(0) - own.min(0) * size
    skin = own * size + shift
    source, far = nearest(skin, made)
    lost = far > NEAR
    if lost.mean() > 0.01:
        log("kin: %.0f%% of the body's points moved since the kin were shaped: run tools/kin/shapes.py again" % (lost.mean() * 100))
        return {}

    # Head, face units and looks move nothing of the body, whatever the file holds.
    head_share = head_only.held(skin, kin["c"])[:, None]

    def moved(name):
        full = np.zeros_like(kin["body"], dtype=np.float64)
        full[kin[name + "_i"]] = kin[name + "_d"]
        d = full[source]
        d[lost] = 0.0
        if name == "KinHead" or name.startswith("Face_"):
            d = d * head_share
        return ((skin + d - shift) / size).astype(np.float32).ravel()

    head = {body: moved("KinHead")}
    face = mh_kin_faces.Face(name, kin)
    looks = {}
    for mesh, flat in plain.items():
        part = part_of(mesh)
        p = np.asarray(flat, dtype=np.float64).reshape(-1, 3) * size + shift
        if part == "eyes":
            i, _ = nearest(p, np.asarray(kin["eyes"], dtype=np.float64))
            head[mesh] = ((p + kin["eyes_d"][i] - shift) / size).astype(np.float32).ravel()
            for slider in mh_kin_faces.SLIDERS:
                if slider != "EyeTilt":     # the lids turn round the eyeball, or its slit would turn too
                    looks.setdefault(slider, {})[mesh] = ((p + face.move(slider, p + kin["eyes_d"][i]) - shift) / size).astype(np.float32).ravel()
        elif part == "hide":
            # The animal has teeth of its own and no lashes or brows: the pawn's are drawn together inside the head.
            head[mesh] = np.repeat(((kin["c"] + np.array([0.0, 0.06, 0.0]) - shift) / size)[None], len(p), 0).astype(np.float32).ravel()
    out = {"Head": head, "Hands": {body: moved("KinHands")}, "Feet": {body: moved("KinFeet")}}
    if "KinBody_i" in kin and len(kin["KinBody_i"]):
        out["Body"] = {body: moved("KinBody")}
    for unit in kin["faces"]:
        out["_" + str(unit)] = {body: moved("Face_" + str(unit))}
    # The sliders of its face: on the head as it is with KinHead on, written as a move of the plain one, as the units are.
    there = np.zeros_like(kin["body"], dtype=np.float64)
    there[kin["KinHead_i"]] = kin["KinHead_d"]
    there = skin + there[source]
    near = np.linalg.norm(there - kin["c"], axis=1) < 0.30
    for slider in mh_kin_faces.SLIDERS:
        d = np.zeros_like(skin)
        d[near] = face.move(slider, there[near])
        d *= head_share
        d[lost | (np.abs(d).max(1) < 2e-6)] = 0.0
        out["Look" + slider] = {body: ((skin + d - shift) / size).astype(np.float32).ravel(), **looks.get(slider, {})}
    return out


def body_moved(plain, kin, made):
    """{part: how many body points it moves} for the parts of shapes() that belong to the head; empty when all is well."""
    if not made:
        return {}
    name = next(n for n in made["Hands"])
    own = np.asarray(plain[name], dtype=np.float64).reshape(-1, 3)
    metres = np.asarray(kin["body"], dtype=np.float64)
    size = float(np.median(np.ptp(metres, axis=0) / np.maximum(np.ptp(own, axis=0), 1e-9)))
    under = head_only.body(own * size + metres.min(0) - own.min(0) * size, kin["c"])
    still = own[under].astype(np.float32)
    out = {}
    for part, data in made.items():
        if part not in ("Hands", "Feet", "Body"):
            n = int((np.abs(data[name].reshape(-1, 3)[under] - still).max(1) * size > 1e-6).sum())
            if n:
                out[part] = n
    return out


def follow(points, skin, moves, several=8):
    """How far cloth points go with the skin under them: the mean of the nearest skin points' moves (each of `moves`), nearer ones
    counting more. Metres."""
    out = [np.zeros((len(points), 3)) for _ in moves]
    square = (skin ** 2).sum(1)
    for a in range(0, len(points), 400):
        p = points[a:a + 400]
        d = np.maximum((p ** 2).sum(1)[:, None] + square[None] - 2.0 * p @ skin.T, 0.0)
        i = np.argpartition(d, several, axis=1)[:, :several]
        w = 1.0 / (np.take_along_axis(d, i, 1) + 1e-5)
        w /= w.sum(1, keepdims=True)
        for o, m in zip(out, moves):
            o[a:a + 400] = (m[i] * w[..., None]).sum(1)
    return out


def settled(points, step, skin, least=0.005, grown=0.0008, soft=0.012):
    """Where a kin's neck and shoulders have grown, a strap or collar lies down on the new skin instead of standing off it as
    it did off the pawn's own, `least` over it. Points within `soft` of each other go down together, so no hem is crumpled.
    `skin` is the changed body. Metres; returns the step of each point."""
    out = step.copy()
    moved = np.linalg.norm(step, axis=1)
    near = np.flatnonzero(moved > grown)
    for _ in range(4):
        new = points + out
        pull = np.zeros_like(out)
        for i in near:
            way = skin - new[i]
            way = way[int((way ** 2).sum(1).argmin())]
            far = np.linalg.norm(way)
            if far > least:
                share = min((moved[i] - grown) / 0.004, 1.0) * min((0.045 - far) / 0.02, 1.0)
                pull[i] = way * ((far - least) / far) * max(share, 0.0)
        for i in near:
            w = np.exp(-((new - new[i]) ** 2).sum(1) / (2 * soft * soft))
            out[i] += (pull * w[:, None]).sum(0) / w.sum()
    return out


def on_crown(points, skin):
    """A hat or helmet: it reaches over the top of the head and no lower than the neck."""
    top = float(skin[:, 2].max())
    return points[:, 2].max() > top and points[:, 2].min() > top - 0.30


def fitted(points, step, skin, least=0.004):
    """Headgear on another head keeps its shape: one stretch, turn and shift for the whole piece (the best fit to where its points
    went), made larger until no skin comes through. `skin` is the changed body. Metres; returns the step of each point."""
    middle = points.mean(0)
    p = np.c_[points - middle, np.ones(len(points))]
    turn = np.linalg.lstsq(p, points + step, rcond=None)[0]
    new = p @ turn
    centre = new.mean(0) - [0, 0, 0.03]
    # In each direction from the middle of the head, how much further out the skin is than the piece.
    near = skin[(np.abs(skin - centre) < 0.25).all(1) & (skin[:, 2] > new[:, 2].min())] - centre
    if not len(near):
        return new - points
    way = (new - centre) / np.linalg.norm(new - centre, axis=1, keepdims=True)
    far = np.linalg.norm(near, axis=1)
    facing = (near / far[:, None]) @ way.T
    best = facing.argmax(1)
    under = facing.max(1) > 0.99  # skin the piece really covers
    if not under.any():
        return new - points
    out = np.linalg.norm(new - centre, axis=1)[best[under]]
    larger = float(np.clip(((far[under] + least) / out).max(), 1.0, 1.25))
    return centre + (new - centre) * larger - points


def add_worn(plain_npz, morphs, base, folder, log=print):
    """For the clothes' step: the same head and body shapes with everything worn taken along, so a collar, a chest or a cuff
    follows the kin as it follows any slider. `plain_npz` holds the plain body dressed."""
    plain = {n: v for n, v in np.load(plain_npz).items()}
    body = max((n for n in plain if part_of(n) == "body"), key=lambda n: len(plain[n]), default="")
    own = np.asarray(plain[body], dtype=np.float64).reshape(-1, 3) if body else None
    os.makedirs(folder, exist_ok=True)
    made, data = {}, {}
    for name in KINS:
        path = os.path.join(RAW, "kin_%s_%s.npz" % (name, base))
        if body and os.path.exists(path):
            with np.load(path) as kin:
                for part, moved in shapes(plain, kin, name, log).items():
                    if part in ("Head", "Body") or part.startswith("Look"):
                        data["Kin" + name.capitalize() + part] = moved
    if data:
        moves = [np.asarray(d[body], dtype=np.float64).reshape(-1, 3) - own for d in data.values()]
        for worn, flat in plain.items():
            if part_of(worn):
                continue
            p = np.asarray(flat, dtype=np.float64).reshape(-1, 3)
            hat = body and on_crown(p, own)
            for (morph, d), move, step in zip(data.items(), moves, follow(p, own, moves)):
                if "Look" in morph:
                    # A mask or a pair of glasses goes with the face; a hat stays as it is, and most things are nowhere near.
                    if hat or np.abs(step).max() < 2e-5:
                        continue
                elif hat and np.abs(step).max() > 1e-6:
                    step = fitted(p, step, own + move)
                elif any(morph.startswith("Kin" + k.capitalize()) for k in OWN_PAWS):
                    step = settled(p, step, own + move)
                d[worn] = (p + step).astype(np.float32).ravel()
    for morph, d in data.items():
        made[morph] = os.path.join(folder, morph + ".npz")
        np.savez(made[morph], **d)
    log("kin: clothes follow", ", ".join(made) or "nothing (no assets/raw/kin)")
    return {**morphs, **made}


def files(base):
    """This base's kin files by name and content, for the steps that keep their results until something changes."""
    if not os.path.isdir(RAW):
        return []
    import hashlib
    rules = [[os.path.basename(m.__file__), hashlib.sha256(open(m.__file__, "rb").read()).hexdigest()] for m in (mh_kin_faces, head_only)]
    return rules + [[f, hashlib.sha256(open(os.path.join(RAW, f), "rb").read()).hexdigest()] for f in sorted(os.listdir(RAW)) if f.endswith("_%s.npz" % base)]


def add(plain_npz, morphs, base, folder, log=print):
    """Writes the kin's morph files for one base into `folder` and adds them to `morphs` (name: file). Without the kin files
    (assets/raw/kin) nothing is added."""
    plain = {n: v for n, v in np.load(plain_npz).items()}
    os.makedirs(folder, exist_ok=True)
    made = {}
    for name in KINS:
        path = os.path.join(RAW, "kin_%s_%s.npz" % (name, base))
        if not os.path.exists(path):
            log("kin: no", os.path.relpath(path, os.path.join(HERE, "..", "..")), "(docs/design/kin.md); left out")
            continue
        with np.load(path) as kin:
            made_of = shapes(plain, kin, name, log)
            strays = body_moved(plain, kin, made_of)
            if strays:
                raise SystemExit("kin: the %s's head step moves the body (head_only.py): %s" % (name, strays))
            for part, data in made_of.items():
                if part in ("Hands", "Feet") and name in LIKE:
                    continue
                morph = "Kin" + part if part in ("Hands", "Feet") and name not in OWN_PAWS else "Kin" + name.capitalize() + part
                if morph in made:
                    continue
                made[morph] = os.path.join(folder, morph + ".npz")
                np.savez(made[morph], **data)
    log("kin:", len(made), "morphs")
    return {**morphs, **made}
