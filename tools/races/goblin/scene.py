"""Clothed goblins for a picture, in the cloud: python3 tools/races/goblin/scene.py <work folder> [name=value ...]

The work folder holds mh/ (MakeHuman data), ext/mpfb2 (bone weights), clothes/ (the clothes' pictures), goblin_rough.png (hide.py). Everybody is dressed, always.
line=1 the four side by side, heads=1 their faces; px= width of a figure's column."""
import json
import os
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.spatial import cKDTree

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path[:0] = [HERE, os.path.join(REPO, "tools", "races"), os.path.join(REPO, "tools", "makehuman"), os.path.join(REPO, "tools", "clothes")]
import eye_pieces     # noqa: E402
import extras         # noqa: E402
import goblin         # noqa: E402
import hair_own       # noqa: E402
import hide           # noqa: E402
import mh_builds      # noqa: E402
import shape          # noqa: E402
import skin as K      # noqa: E402

N = mh_builds.SKIN
# sex, face, skin colour (hide.KINDS), iris, hair and its colour, garments with their dye
CAST = [
    dict(sex="m", face=0, kind=0, iris=0, hair="OrcTopknot", hue=(0.030, 0.020, 0.014), wear=[("MuscleTee", (0.42, 0.27, 0.16)), ("ShortsChino", (0.40, 0.31, 0.22))]),
    dict(sex="f", face=1, kind=1, iris=1, hair="OrcTousled", hue=(0.13, 0.035, 0.015), wear=[("CropTee", (0.50, 0.20, 0.13)), ("ShortsDenim", (0.55, 0.40, 0.26))]),
    dict(sex="m", face=1, kind=3, iris=2, hair=None, hue=None, wear=[("Henley", (0.36, 0.34, 0.22)), ("ShortsChino", (0.28, 0.20, 0.14))]),
    dict(sex="f", face=3, kind=2, iris=0, hair="OrcBraids", hue=(0.022, 0.018, 0.016), wear=[("WrapDress", (0.42, 0.33, 0.20))]),
    dict(sex="m", face=2, kind=2, iris=3, hair=None, hue=None, wear=[("MuscleTee", (0.30, 0.25, 0.20)), ("ShortsChino", (0.36, 0.25, 0.16))]),
    dict(sex="f", face=0, kind=0, iris=0, hair="OrcCrown", hue=(0.030, 0.014, 0.008), wear=[("KnitDress", (0.45, 0.28, 0.17))]),
    dict(sex="m", face=3, kind=1, iris=1, hair="OrcCrest", hue=(0.020, 0.016, 0.014), wear=[("Henley", (0.34, 0.20, 0.13)), ("ShortsChino", (0.24, 0.22, 0.17))]),
    dict(sex="f", face=2, kind=3, iris=2, hair="OrcSweep", hue=(0.24, 0.20, 0.16), wear=[("SunDress", (0.40, 0.30, 0.22))]),
]


def bones(work):
    """(names, parents, weights of every MakeHuman point): the skeleton the game's bodies have."""
    d = os.path.join(work, "ext", "mpfb2", "src", "mpfb", "data", "rigs", "standard")
    rig = json.load(open(os.path.join(d, "rig.game_engine.json")))
    w = json.load(open(os.path.join(d, "weights.game_engine.json")))["weights"]
    par, names = {k: v.get("parent") or "" for k, v in rig.items()}, []

    def add(b):
        if b not in names:
            if par[b]:
                add(par[b])
            names.append(b)
    for b in rig:
        add(b)
    return names, par, w


def turned(a, b):
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), a @ b
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def standing(names, par, J, lean=0.10):
    """Arms down, a goblin's slight stoop: {bone: (turn, shift)}."""
    def tip(x):
        c, s = np.cos(x), np.sin(x)
        return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
    want = {"spine_02": tip(lean), "spine_03": tip(lean * 1.6), "neck_01": tip(lean * 1.2), "head": np.eye(3)}
    for s, x in (("l", 1), ("r", -1)):
        up, low, hand = J["lowerarm_" + s] - J["upperarm_" + s], J["hand_" + s] - J["lowerarm_" + s], J["middle_01_" + s] - J["hand_" + s]
        want["upperarm_" + s] = turned(up, np.array([x * 0.30, 0.10, -1.0]))
        want["lowerarm_" + s] = turned(low, np.array([x * 0.16, -0.38, -1.0]))
        want["hand_" + s] = turned(hand, np.array([x * 0.02, -0.30, -1.0])) @ np.eye(3)
        want["thigh_" + s] = turned(J["calf_" + s] - J["thigh_" + s], np.array([x * 0.07, -0.07, -1.0]))
        want["calf_" + s] = turned(J["foot_" + s] - J["calf_" + s], np.array([x * 0.05, 0.12, -1.0]))
        want["foot_" + s] = np.eye(3)
    out = {}
    for b in names:
        if b not in J:
            out[b] = out.get(par[b], (np.eye(3), np.zeros(3)))
            continue
        pr, pt = out.get(par[b], (np.eye(3), np.zeros(3)))
        r = want.get(b, pr)
        out[b] = (r, pr @ J[b] + pt - r @ J[b])
    return out


def put(p, W, at, names):
    """Points with weights (points x bones), posed."""
    W = W / np.maximum(W.sum(1, keepdims=True), 1e-9)
    R, t = np.array([at[b][0] for b in names]), np.array([at[b][1] for b in names])
    return np.einsum("vb,bij,vj->vi", W, R, p) + W @ t


def nrm(p, t):
    n = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    return n / np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]


def covered(body, quads, clothes, low):
    """Faces of skin under cloth, but for a broad rim at every edge: the game cuts them away too."""
    mid = body[quads].mean(1)
    n = nrm(body, quads[:, :3])
    under = np.zeros(len(quads), bool)
    for p, f in clothes:
        c, cn = p[f].mean(1), nrm(p, f)
        d, i = cKDTree(c).query(mid)
        under |= (d < 0.045) & (((mid - c[i]) * cn[i]).sum(1) < np.where((np.abs(mid[:, 0]) < 0.05) & (np.abs(mid[:, 2] - low) < 0.09), 0.02, 0.002))        # the middle as the game cuts it, whatever stands out there
    for _ in range(2):
        open_ = np.zeros(len(body), bool)
        open_[quads[~under].ravel()] = True
        under &= ~open_[quads].any(1)
    return under


def dressed(p, quads, arms, gone, clothes, J):
    """No picture of anybody who is not: seen from the front, the back and both sides, chest and hips must lie behind cloth."""
    mid, n = p[quads].mean(1), nrm(p, quads[:, :3])
    cloth = np.concatenate([c[f].mean(1) for c, f in clothes])
    chest = (np.abs(mid[:, 0]) < 0.11) & (np.abs(mid[:, 2] - (J["upperarm_l"][2] - 0.15)) < 0.05)
    hips = (np.abs(mid[:, 0]) < 0.17) & (np.abs(mid[:, 2] - J["thigh_l"][2] + 0.02) < 0.07)
    got = []
    for part in (chest, hips):
        for way in ([0, -1, 0], [0, 1, 0], [1, 0, 0], [-1, 0, 0]):
            way = np.array(way, float)
            flat = np.eye(3)[np.abs(way) < 0.5]
            see = np.nonzero(part & ~arms[quads].any(1) & (n @ way > 0.3))[0]
            near = cKDTree(cloth @ flat.T).query_ball_point(mid[see] @ flat.T, 0.014)
            got.append(np.mean([gone[i] or bool(len(k)) and (cloth[k] @ way).max() > mid[i] @ way for i, k in zip(see, near)]))
    print("behind cloth, chest and hips, four sides:", [round(float(g), 2) for g in got], flush=True)
    if min(got) < 0.97:
        sys.exit("not dressed: no picture")


def coloured(work, s, sheet, kind, rows):
    """The skin's picture as the game's material sums it: the person's colour, the scan's own unevenness, the race's masks."""
    from PIL import Image
    path = os.path.join(work, "skin_%d.png" % kind)
    lin = K.linear(hide.KINDS[kind][1])
    K.COLOURS["goblin"] = hide.COLOURS
    c = np.clip(K.seen(lin * np.ones_like(rows), np.ones_like(rows[..., :1]), sheet, "goblin"), 0, 1)
    c = np.where(c < 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)
    Image.fromarray((c * 255 + 0.5).astype("u1")).save(path)
    return path


def thinned(count, p, one_in=2, most=20):
    """Every second strand with no more points than it needs: enough for a picture, and it fits in the memory."""
    start = np.r_[0, np.cumsum(count)[:-1]]
    n = np.minimum(count, most)[::one_in]
    at = np.concatenate([a + np.linspace(0, c - 1, k).round().astype(int) for a, c, k in zip(start[::one_in], count[::one_in], n)])
    return n, p[at]


def figures(work, line=1, heads=1, px=520, samples=24, only=None, out="goblins"):
    from PIL import Image
    human = mh_builds.Human(os.path.join(work, "mh"))
    names, par, rows = bones(work)
    W = np.zeros((len(human.rest), len(names)))
    for b, r in rows.items():
        if b in names and r:
            a = np.array(r)
            W[a[:, 0].astype(int), names.index(b)] += a[:, 1]
    tex = np.array(Image.open(os.path.join(goblin.OUT, "T_RaceGoblin.png"))).astype("f4") / 255
    quads = human.faces
    tris = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
    D, things, views, x, tops = {}, [], [], 0.0, []
    made = {s: goblin.shapes(human, s) for s in "mf"}
    cast = [CAST[i] for i in (only or range(len(CAST)))]
    space = 0.62

    def add(key, p, faces, **q):
        size = np.array([len(f) for f in faces])
        D[key + "_p"], D[key + "_size"], D[key + "_corner"] = p, size, np.concatenate([np.asarray(f) for f in faces])
        for k in ("uv", "col", "ag"):
            if k in q:
                D[f"{key}_{k}"] = q.pop(k)
        things.append(dict(key=key, name=key, **q))

    for k, c in enumerate(cast):
        sex, tag = c["sex"], "g%d" % k
        plain = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
        p = goblin.whole(human, sex, c["face"], made[sex])
        J = {b: p[v].mean(0) for b, v in human.joint_verts.items()}
        at = standing(names, par, J)
        low, tall = put(p, W, at, names)[:N, 2].min(), goblin.HEIGHT[sex]

        def place(q):
            return (q - [0, 0, low]) * tall + [x, 0, 0]
        body = put(p, W, at, names)
        # clothes, made on this very body as the garment rules make them, then posed with it
        _, known, J0 = shape.plain(sex)
        up = np.array([0, 0, J0["pelvis"][2] - plain[human.joint_verts["pelvis"]].mean(0)[2]])
        X = np.full((N, 3), 9.0)
        d, i = cKDTree(known).query(plain[:N] + up, k=3)
        ok = d[:, 0] < 0.035
        w = 1 / np.maximum(d, 1e-6)
        X[ok] = (known[i] * w[..., None]).sum(1)[ok] / w.sum(1)[ok, None]
        shape.on_plain = lambda uv, sx, X=X: X
        arms = np.array([names[i].startswith(shape.ARMS) for i in W[:N].argmax(1)])
        clothes = []
        for g, dye in c["wear"]:
            m = shape.build((p + up)[:N], tris, {b: v + up for b, v in J.items()}, arms, None, g)
            f = np.array(m["f"])
            # it moves as the skin beneath it does, a skirt as its own rule says
            d, i = cKDTree(p[:N]).query(m["p"] - up, k=8)
            w = 1 / (d + 0.004) ** 2
            GW = (W[i] * (w / w.sum(1, keepdims=True))[..., None]).sum(1)
            GW[:, [names.index(b) for b in names if b.startswith("hand_") or "_0" in b and "spine" not in b and "neck" not in b]] *= 0
            own = np.zeros_like(GW)
            for b, v in m["weights"].items():
                own[:, names.index(b)] += v
            has = own.sum(1) > 0.5
            GW[has] = own[has]
            q = put(m["p"] - up, GW, at, names)
            t = f if f.shape[1] == 3 else np.concatenate([f[:, :3], f[:, [0, 2, 3]]])
            clothes.append((q, t))
            pic = os.path.join(work, "clothes", "assets", "raw", "clothes", g)
            add(f"{tag}{g}", place(q), f, uv=m["uv"][f.ravel()], picture=pic + "_BaseColor.jpg", tint=[v * 0.9 for v in dye], normal=pic + "_Normal.png", rough=0.85, thick=0.0012, sub=1)
        under = covered(body[:N], quads, clothes, (at["thigh_l"][0] @ J["thigh_l"] + at["thigh_l"][1])[2] - 0.05)
        dressed(body[:N], quads, arms, under, clothes, {b: at[b][0] @ J[b] + at[b][1] for b in J if b in at})
        keep = ~under
        add(tag, place(body[:N]), quads[keep], uv=human.uv[human.uv_faces[keep]].reshape(-1, 2), picture=coloured(work, None, tex, c["kind"], tex[..., :3]),
            normal=os.path.join(goblin.OUT, "T_RaceGoblinRelief.png"), roughpic=os.path.join(work, "goblin_rough.png"), flesh=0.14, deep=0.004, sub=2, shine=0.45)
        inner, outer, f, col = extras.eyes(p, extras.IRISES[c["iris"]][1])
        head = W[human.joint_verts["head"]].sum(0)[None] * 0
        head[0, names.index("head")] = 1
        on_head = lambda q: place(put(q, np.repeat(head, len(q), 0), at, names))     # noqa: E731
        add(tag + "eye", on_head(inner), f, col=col, vertex=1, rough=0.5)
        add(tag + "cornea", on_head(outer), f, kind="cornea")
        q, f, uv = eye_pieces.on(p, plain)
        look = eye_pieces.look(uv)
        add(tag + "pieces", on_head(q), f, col=look[:, :3], ag=look[:, 3:5], vertex=1, kind="pieces")
        sk = extras.Skin(human, sex, p)
        for name, group in (("teeth", extras.teeth(human, sk, sex)), ("nails", extras.nails(sk))):
            pts, fs, cs, n = [], [], [], 0
            for g in group:
                pts.append(put(g["p"], W[np.broadcast_to(g["root"], len(g["p"]))], at, names))
                fs += [tuple(i + n for i in f) for f in g["faces"]]
                cs.append(np.clip(g["col"], 0, 1))
                n += len(g["p"])
            add(tag + name, place(np.concatenate(pts)), fs, col=np.concatenate(cs), vertex=1, rough=0.32, coat=0.2)
        if c["hair"]:
            count, h = hair_own.read(os.path.join(REPO, "assets", "hair_own", c["hair"] + ".strands.xz"))
            count, h = thinned(count, h)
            ears = np.load(os.path.join(REPO, "tools", "makehuman", "skin_rules_mesh.npz"))["ears"].astype(int)
            use = np.setdiff1d(np.nonzero(plain[:N, 2] > plain[:N, 2].max() - 0.45)[0], ears)
            d, i = cKDTree(plain[use]).query(h, k=12, workers=-1)
            w = 1 / (d + 0.004) ** 2
            h = h + ((p - plain)[use][i] * w[..., None]).sum(1) / w.sum(1)[:, None]
            D[tag + "hair_size"], D[tag + "hair_p"] = count, on_head(h)
            D[tag + "hair_r"] = np.full(len(h), 8e-5)
            things.append(dict(key=tag + "hair", name=tag + "hair", kind="hair", colour=c["hue"]))
        D[tag + "lash_size"], q = extras.lashes(p, plain)
        D[tag + "lash_p"], D[tag + "lash_r"] = on_head(q), np.tile(np.linspace(1, 0.15, 8) * 7e-5, len(q) // 8)
        things.append(dict(key=tag + "lash", name=tag + "lash", kind="hair", colour=(0.01, 0.008, 0.006)))
        eye = on_head((goblin.eye_level(p))[None])[0]
        tops.append((eye, place(body[:N])[:, 2].max()))
        x += space
    np.savez(os.path.join(work, f"scene{only[0]}.npz"), **D)
    print("height, m:", [round(float(t), 2) for _, t in tops])
    k, (eye, _) = only[0], tops[0]
    if line:
        views.append(dict(yaw=[16, -14, 10, -18][k % 4], pitch=4, at=[0, 0, 0.71], wide=0.84, px=[px // 2, int(px / 2 * 1.55 / 0.84)], far=5.0, reach=1.3, out=os.path.join(work, f"{out}_line{k}.png")))
    if heads:
        views.append(dict(yaw=[-28, 24, 8, -20][k % 4], pitch=2, at=[eye[0], eye[1] + 0.05, eye[2] - 0.02], wide=0.38, px=[px, int(px * 1.05)], far=1.6, reach=0.42, out=os.path.join(work, f"{out}_head{k}.png")))
    job = dict(data=os.path.join(work, f"scene{only[0]}.npz"), things=things, views=views, ground=1, samples=samples, sky=0.5, light=1.0)
    json.dump(job, open(os.path.join(work, f"scene{only[0]}.json"), "w"))
    r = subprocess.run(["blender", "-b", "-P", os.path.join(HERE, "draw.py"), "--", os.path.join(work, f"scene{only[0]}.json")], capture_output=True, text=True)
    if "DRAWN" not in r.stdout:
        sys.exit(r.stdout[-3000:] + r.stderr[-3000:])


def main(work, only=None, out="goblins", **how):
    """One at a time (hair is heavy), then all on one sheet."""
    from PIL import Image
    who = only or list(range(len(CAST)))
    with ProcessPoolExecutor(2) as pool:
        for f in [pool.submit(figures, work, only=[k], out=out, **how) for k in who]:
            f.result()
    rows = [[Image.open(f) for f in (os.path.join(work, f"{out}_{kind}{k}.png") for k in who) if os.path.exists(f)] for kind, on in (("line", how.get("line", 1)), ("head", how.get("heads", 1))) if on]
    wide = max(r[0].width for r in rows) * min(len(who), 4)
    rows = [r[k:k + wide // r[0].width] for r in rows for k in range(0, len(r), wide // r[0].width)]
    sheet = Image.new("RGB", (wide, sum(r[0].height for r in rows)))
    y = 0
    for r in rows:
        for n, i in enumerate(r):
            sheet.paste(i, (n * i.width, y))
        y += r[0].height
    sheet.save(os.path.join(work, out + ".png"))


if __name__ == "__main__":
    main(sys.argv[1], **{k: (json.loads(v) if v[0] in "[0123456789" else v) for k, v in (a.split("=", 1) for a in sys.argv[2:])})
