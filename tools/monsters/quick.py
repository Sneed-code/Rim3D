"""A monster's own finished body, drawn fast by a processor alone (quick.cpp), to look every frame over and for films without a graphics card.

  quick.py turn <who> <folder> <out.jpg> [clip:second,...]      the body from four sides, close up, and in those moments of its movements
  quick.py film <who> <folder> <out folder> [picture,picture,...]   runs up, strikes, cries, dies and comes apart: pictures and Sounds.json
                                                                (film_hard.py sound puts films together)
QUICK, BREAKUP (environment): quick.cpp and breakup.cpp, built. SCANS: see show.py. MAN: a person for size, made once by quick_man.py."""
import json
import math
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../party_line"]
from glb import normals  # noqa: E402

Image.MAX_IMAGE_PIXELS = None
QUICK, BREAKUP = os.environ.get("QUICK", "/root/work/simlib/quick"), os.environ.get("BREAKUP", "/root/work/simlib/breakup")
SCANS, MAN = os.environ.get("SCANS", "/root/work/scans"), os.environ.get("MAN", "/root/work/man")
FPS = 24
TALL = {"Tor": 3.1, "Firebox": 3.0, "Hogshead": 2.9, "Slip": 2.5, "Gutterfiend": 2.6, "OldGrowth": 6.1, "Slagheart": 2.8, "Calving": 3.1, "Fulgurite": 3.0}
STUFF = {"Tor": "stone", "Firebox": "iron", "Hogshead": "cask", "Slip": "clay", "Gutterfiend": "statue", "Slagheart": "slag", "Calving": "ice", "Fulgurite": "glass"}
RAW = {"Firebox": "rusty_metal_02", "Hogshead": "weathered_planks", "Slip": "clay_floor_001", "Slagheart": "dark_rock"}     # what it shows where it broke
SUN = (-0.55, -0.62, 0.62)


def rgb(path, side=0):
    im = Image.open(path).convert("RGB")
    return np.asarray(im.resize((side, side), Image.LANCZOS) if side and im.size[0] != side else im)


def scan(name, tint=(1, 1, 1), side=1024, grey=0.0):
    b = rgb(f"{SCANS}/t/{name}_Diffuse.jpg", side).astype(np.float32)
    b = (b * (1 - grey) + b.mean(2, keepdims=True) * grey) * tint
    return np.clip(b, 0, 255).astype(np.uint8), rgb(f"{SCANS}/t/{name}_arm.jpg", side), rgb(f"{SCANS}/t/{name}_nor_gl.jpg", side), None


def paints(who, folder):
    """Its two sheets, as the game's materials read them."""
    out = []
    for tag in ("Skin", "Hard"):
        def get(what, side=0):
            f = f"{folder}/T_{who}_{tag}_{what}.png"
            return rgb(f, side) if os.path.exists(f) else None
        b = get("BaseColor")
        if b is None:
            out.append(out[0])
            continue
        r = get("Rough")
        orm = np.zeros_like(r)
        for i, (what, plain) in enumerate((("AO", 255), ("Rough", 200), ("Metal", 0))):
            p = get(what, r.shape[0]) if what != "Rough" else r
            orm[..., i] = p[..., 0] if p is not None else plain
        g = get("Glow")
        out.append((b, orm, get("Normal"), g if g is not None and g.max() > 8 else None))
    return out


def part(P, F, UV, slot, N=None):
    P = np.asarray(P, np.float32)
    N = normals(P.astype(float), F) if N is None else N
    m = np.broadcast_to(np.asarray(slot, np.int32), (len(F),))
    return b"".join((np.array([len(P), len(F)], "i4").tobytes(), P.tobytes(), np.asarray(N, "f4").tobytes(), np.asarray(UV, "f4").tobytes(), np.asarray(F, "u4").tobytes(), np.ascontiguousarray(m).tobytes()))


def boxed(P, F, size=1.0):
    """Every corner its own, laid flat from the side it looks to: for scans."""
    q = P[F]
    n = np.abs(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])).argmax(1)
    a, b = np.array([1, 0, 0])[n], np.array([2, 2, 1])[n]
    k = np.arange(len(F))[:, None]
    return q.reshape(-1, 3), np.arange(len(F) * 3).reshape(-1, 3), np.stack([q[k, np.arange(3), a[:, None]], q[k, np.arange(3), b[:, None]]], -1).reshape(-1, 2) / size


class Stage:
    def __init__(self, who, folder, size=(960, 540), finer=2, deep=False, stand=(0, 0)):
        self.size, self.deep, sheets = size, deep, paints(who, folder)
        sheets.append(scan("brown_mud_leaves_01", (1.45, 1.42, 1.34), 2048, 0.55))
        sheets.append(scan(RAW.get(who, "rock_surface")))
        self.GROUND, self.RAW, self.man = 2, 3, b""
        for f in sorted(os.listdir(MAN)) if os.path.isdir(MAN) else []:
            if f.endswith(".npz"):
                d = np.load(f"{MAN}/{f}")
                sheets.append((d["picture"], None, None, None))
                self.man += part(d["P"] + (*stand, 0), d["F"], d["UV"], len(sheets) - 1)
        self.people = len(sheets) - 4
        self.file = f"/tmp/quick_{who}_{os.getpid()}.bin"
        with open(self.file, "wb") as o:
            np.array([*size, finer, len(sheets)], "i4").tofile(o)
            for s in sheets:
                for im in s:
                    if im is None:
                        np.zeros(2, "i4").tofile(o)
                    else:
                        np.array(im.shape[1::-1], "i4").tofile(o), o.write(np.ascontiguousarray(im).tobytes())
        u = np.linspace(-60, 60, 41)
        x, y = np.meshgrid(u, u)
        q = np.arange(41 * 41).reshape(41, 41)
        a, b, c, d = q[:-1, :-1].ravel(), q[:-1, 1:].ravel(), q[1:, 1:].ravel(), q[1:, :-1].ravel()
        P = np.stack([x, y, x * 0], -1).reshape(-1, 3)
        self.ground = part(P, np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]), P[:, :2] / 2.4, self.GROUND, np.tile((0, 0, 1.0), (len(P), 1)))
        self.p = subprocess.Popen([QUICK, self.file] + ["deep"] * deep, stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def shot(self, eye, to, lens, parts, dots=None, man=True, sun=2.9, sky=0.85, reach=9.0, expose=0.9):
        dots = np.zeros((0, 7), "f4") if dots is None else np.asarray(dots, "f4")
        self.p.stdin.write(np.array([*eye, *to, lens, *SUN, sun, sky, to[0], to[1], reach, expose], "f4").tobytes())
        self.p.stdin.write(np.array([1 + len(parts) + (self.people if man else 0), len(dots)], "i4").tobytes() + self.ground + b"".join(parts) + (self.man if man else b"") + dots.tobytes())
        self.p.stdin.flush()
        w, h = self.size
        pic = np.frombuffer(self.p.stdout.read(w * h * 3), np.uint8).reshape(h, w, 3)
        if self.deep:
            self.light = np.frombuffer(self.p.stdout.read(w * h * 12), "f4").reshape(h, w, 3)
            self.ray = np.frombuffer(self.p.stdout.read(w * h * 4), "f4").reshape(h, w)
        return pic

    def close(self):
        self.p.stdin.close(), self.p.wait(), os.remove(self.file)


class Body:
    def __init__(self, who, folder):
        from rig import Rig
        self.rig = Rig(folder, who)
        self.d = self.rig.d
        self.N = normals(self.rig.P, self.rig.F)
        self.moves = np.load(folder + "/Moves.npz") if os.path.exists(folder + "/Moves.npz") else None

    def posed(self, G, J, yaw=0.0, at=(0, 0, 0)):
        p = self.rig.skin(np.asarray(G, float), np.asarray(J, float))
        return placed(p, yaw, at)

    def part(self, p):
        return part(p, self.rig.F, self.d["UV"], self.d["slot"])

    def clip(self, name, t):
        i = min(int(round(t * 60)), len(self.moves[name + "_G"]) - 1)
        return self.posed(self.moves[name + "_G"][i], self.moves[name + "_J"][i], math.radians(-90))


def placed(p, yaw, at=(0, 0, 0)):
    c, s = math.cos(yaw), math.sin(yaw)
    return p @ np.array(((c, s, 0), (-s, c, 0), (0, 0, 1))) + at


def look_round(who, folder, out, moments):
    b, T = Body(who, folder), TALL[who]
    s = Stage(who, folder, (560, 700))
    full, row = b.part(b.rig.P), []

    def eye(a, far, z, mid):
        a = math.radians(a)
        return (mid[0] + math.sin(a) * far, mid[1] - math.cos(a) * far, z)
    for a in (28, 118, 208):
        row.append(s.shot(eye(a, T * 1.75, T * 0.42, (0, 0)), (0.0, 0, T * 0.49), 45, [full]))
    head = b.d["head_at"]
    row.append(s.shot(eye(25, T * 0.5, head[2] + 0.1, head), tuple(head), 45, [full], man=False))
    row.append(s.shot(eye(-20, T * 0.55, T * 0.45, (0, 0)), (0, 0, T * 0.42), 45, [full], man=False))
    for m in moments:
        name, t = m.split(":")
        row.append(s.shot(eye(35, T * 2.1, T * 0.42, (0, 0)), (0, 0, T * 0.42), 45, [b.part(b.clip(name, float(t)))], man=False))
    s.close()
    n = 5 if len(row) % 5 == 0 or len(row) > 5 else len(row)
    rows = [np.concatenate(row[i:i + n] + [np.zeros_like(row[0])] * (n - len(row[i:i + n])), 1) for i in range(0, len(row), n)]
    Image.fromarray(np.concatenate(rows)).save(out, quality=90)


def script(who, rules, clips):
    """Up to somebody at a run, its strikes, its cry, and its end."""
    import film
    run, far = rules["run"], rules["run"] * 1.0
    at, does = 2.05, [(0.0, None)]
    for name in ("Attack", "AttackBite", "Roar"):
        does.append((at, name))
        at += clips[name][1] * (0.86 if name != "Roar" else 0.8)
    film.STOPS[who] = (run * 1.5, 10, 0.5, 26)
    start = (-0.45 * far, 0.89 * far)
    film.SHOTS[who] = {"quick": film.Shot(at, (*start, math.degrees(math.atan2(-start[1], -start[0]))), [(0, (0, 0), run, None), (1.2, (0, 0), run, -98)], does, (), (), 0)}
    return at, does


def film_of(who, folder, out, only=None):
    import acts
    import breakup
    import film
    b, T = Body(who, folder), TALL[who]
    art = next(e for v in json.load(open(HERE + "/../../assets/animal_art.json")).values() if isinstance(v, list) for e in v if isinstance(e, dict) and e.get("model") == who and "clips" in e)
    dies, does = script(who, b.rig.rules, acts.CLIPS[who])
    print("clean" if film.plan(who, folder) else "NOT CLEAN", f"dies at {dies:.2f}")
    F = np.load(folder + "/Film.npz")
    G, J, S = F["quick_G"], F["quick_J"], F["quick_S"]
    n = len(G) - 1
    yaw, at = math.radians(-98), J[n].mean(0) * (1, 1, 0)
    root = placed(b.moves["Death_J"][0].astype(float), yaw).mean(0) * (1, 1, 0)
    at = at - root
    after = 3.4
    if who in STUFF:
        _, fall, when, lumps = breakup.play(BREAKUP, who, folder, STUFF[who], after)
    else:
        fall, when, lumps = np.stack([b.posed(b.moves["Death_G"][f], b.moves["Death_J"][f]) for f in range(len(b.moves["Death_G"]))]), np.full(len(b.rig.F), 10 ** 9), []
    goes = min([k["start"] for k in lumps], default=0)
    os.makedirs(out, exist_ok=True)
    eye, to = np.array((-0.42 * T, -2.15 * T, 1.55 if T < 5 else 1.9)), np.array((0.12 * T, 0, T * 0.42))
    sounds = []

    def heard(t, cue, p):
        sounds.append((round(float(t), 3), cue, float(np.linalg.norm(np.asarray(p) - eye)), float(np.clip((p[0] - eye[0]) / 6, -0.8, 0.8))))
    for t, name in does[1:]:
        for q in art["sounds"]:
            if q["role"] == name:
                heard(t + q["t"], q["cue"], J[min(n, round((t + q["t"]) * 60))].mean(0))
        if name.startswith("Attack"):
            heard(t + 0.02, who + "_Effort", J[round(t * 60)].mean(0))
    for f in range(1, round(1.6 * 60)):
        for leg in range(S.shape[1]):
            if S[f, leg] and not S[f - 1, leg]:
                heard(f / 60, who + "_Step", J[f].mean(0))
    heard(dies + 0.03, who + "_Death", at)
    if lumps:
        heard(dies + goes / 60, who + "_Break", at)
    json.dump({"bed": "Ambience_Wind" if os.path.isdir(HERE + "/../../game/Content/Rim3D/Sounds/cues/Ambience_Wind") else who + "_Idle", "gain": {}, "sounds": sorted(sounds)}, open(out + "/Sounds.json", "w"))
    s = Stage(who, folder, stand=(0.62 * T - 0.6, 1.6))
    last = b.posed(G[n], J[n])
    own = who in ("Calving", "Fulgurite")                      # ice and glass are the same all through
    for k in range(round((dies + after) * FPS)):
        file, f = f"{out}/{k:04d}.jpg", round(k * 60 / FPS)
        if only is not None and k not in only or os.path.exists(file):
            continue
        if f <= n:
            parts = [b.part(b.posed(G[f], J[f]))]
        else:
            f -= n
            p, w = placed(fall[min(f, len(fall) - 1)].astype(float), yaw, at), min(1.0, f / 8)
            keep = when > f
            parts = [part(last * (1 - w) + p * w, b.rig.F[keep], b.d["UV"], b.d["slot"][keep])] if keep.any() else []
            for q in lumps:
                if q["start"] > f:
                    continue
                g = q["track"][min(f - q["start"], len(q["track"]) - 1)]
                L = placed(q["P"].astype(float) @ breakup.turn(g[3:]).T + g[:3], yaw, at)
                parts.append(part(L, q["F"][:q["outer"]], q["UV"], q["slot"][:q["outer"]]))
                if len(q["F"]) > q["outer"]:
                    c, tri, uv = boxed(q["P"].astype(float), q["F"][q["outer"]:])
                    c = placed(c @ breakup.turn(g[3:]).T + g[:3], yaw, at)
                    parts.append(part(c, tri, uv * 0.4 if own else uv, 0 if own else s.RAW))
        Image.fromarray(s.shot(eye, to, 30, parts, reach=max(9.0, T * 2.2))).save(file, quality=95)
    s.close()


if __name__ == "__main__":
    if sys.argv[1] == "turn":
        look_round(*sys.argv[2:5], sys.argv[5].split(",") if len(sys.argv) > 5 else [])
    else:
        film_of(*sys.argv[2:5], {int(q) for q in sys.argv[5].split(",")} if len(sys.argv) > 5 else None)
