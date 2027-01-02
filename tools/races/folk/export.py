"""The elves and dwarves as files the game's body build can take later (names as tools/makehuman/mh_races.py has them for a "fitted" race), none of it in the game yet:
assets/folk/<m|f>_<elf|dwarf>_{head,ears,body,hands,feet,face0..3}.target.gz, people.json (skin, eyes, brows, hair, height, legs, builds),
beards and plaits as strands on the plain head (<Name>.strands.xz, the form of assets/hair_own).   python3 folk.py <MH> export [<work of show.py>]"""
import gzip, json, lzma, os, struct
import numpy as np
from scipy.spatial import cKDTree
import beard, folk
from folk import B, ME, S, REPO, head_only
import skin_layers
from people import RACES, LOOKS
OUT = os.path.join(REPO, "assets", "folk"); WORN = 1.1


def write(name, d, least=2e-3):
    u = B.units(d); at = np.nonzero(np.abs(u).max(1) > least)[0]
    with gzip.GzipFile(os.path.join(OUT, name + ".target.gz"), "wb", mtime=0) as f: f.write(("# Rim3D race shape, tools/races/folk/export.py\n" + "".join("%d %.4g %.4g %.4g\n" % (i, *u[i]) for i in at)).encode())
    return at


def shut(F, p, tri):
    "how far each eye still stands open (mm) under the human blink worn at 1.1; None = the lids hide the ball, so no blink of their own is needed"
    q = p + WORN * sum(plain(os.path.join(REPO, "assets", "mh_faceshapes", f"eyeBlink{e}.target"), F.n) for e in ("Left", "Right")); return [None if m is None else round(float(m["open"]) * 1000, 1) for m in (ME.measure(q, tri, s) for s in (1, -1))]


def plain(path, n):
    d = np.zeros((n, 3))
    for l in open(path):
        if l.strip() and l[0] != "#": i, *v = l.split(); d[int(i)] = [float(x) for x in v]
    return B.metres(d)


def strands(name, groups, q, base, step=.005, unit=.00015):
    "laid back from this head onto MakeHuman's plain one, evenly spaced, packed (the form of assets/hair_own, see tools/races/orc/hairgame.py)"
    tr = cKDTree(q); d = base - q; out = []
    for H in groups:
        p = H.reshape(-1, 3).astype(float); g, i = tr.query(p, k=32); w = np.exp(-(g / (.012 + g[:, :1])) ** 2 * 2); w /= w.sum(1, keepdims=True); H = (p + (w[..., None] * d[i]).sum(1)).reshape(H.shape); l = np.linalg.norm(np.diff(H, axis=1), axis=2); a = np.c_[np.zeros(len(H)), np.cumsum(l, 1)]
        for P, A in zip(H, a): n = int(np.clip(np.ceil(A[-1] / step), 2, 200)); t = np.linspace(0, A[-1], n + 1); out.append(np.stack([np.interp(t, A, P[:, j]) for j in range(3)], 1))
    m = np.array([len(p) for p in out], "<u2"); at = np.round(np.concatenate(out) / unit).astype("i4"); st = np.r_[0, np.cumsum(m)[:-1]]; dd = np.diff(at, axis=0, prepend=0); dd[st] = 0; e = np.diff(dd, axis=0, prepend=0); e[st] = 0; e[np.minimum(st + 1, len(e) - 1)] = dd[np.minimum(st + 1, len(e) - 1)]; assert abs(e).max() < 32000
    raw = struct.pack("<4siif", b"RHQ1", len(m), len(at), unit) + m.tobytes() + at[st].astype("<i4").tobytes() + e.astype("<i2").T.tobytes(); f = os.path.join(OUT, name + ".strands.xz"); open(f, "wb").write(lzma.compress(raw, preset=6)); print(name, len(m), "strands", os.path.getsize(f) // 1024, "KB", flush=True)


def main(data, work=None):
    os.makedirs(OUT, exist_ok=True); F = folk.Folk(data); bad = 0; info = {}
    for race, R in RACES.items():
        info[race] = dict(height=R["height"], legLength=R["legLength"], armLength=R.get("armLength", 0), people=[])
        for sex in "fm":
            p0 = F.base[sex]; H = [F.head(race, sex, i) for i in range(len(R[sex]))]; face = np.mean([h["face"] for h in H], 0); ears = np.mean([h["ears"] for h in H], 0); part = F.body(race, sex); tag = f"{sex}_{race}_"; still = head_only.body(p0, F.eye(p0))
            write(tag + "head", np.where(still[:, None], 0, face)); [write(tag + k, part[k]) for k in ("body", "hands", "feet")]
            if "ears" in R: write(tag + "ears", np.where(still[:, None], 0, ears))
            for i, h in enumerate(H):
                write(f"{tag}face{i}", np.where(still[:, None], 0, h["face"] - face + h["ears"] - ears)); p = p0 + h["face"] + h["ears"]; a = shut(F, p, F.tri); wrong = any(v is not None for v in a); bad += wrong; who = R[sex][i]; print(tag + str(i), who["name"], "shut at 1.1" if not wrong else f"OPEN {a} mm", flush=True)
                L = LOOKS[who["name"]]; info[race]["people"].append(dict(name=who["name"], sex=sex, face=i, builds={**R["builds"][sex], **who.get("builds", {})}, age=who.get("age", R["age"][sex]), **{k: L[k] for k in ("skin", "lip", "iris", "hair", "style", "brow", "beard")}, plaits=L.get("plaits"), layers=skin_layers.checked(L.get("layers", {}))))
                z = work and os.path.join(work, f"{race}_{sex}{i}", "scene.npz")
                if z and os.path.exists(z):
                    z = np.load(z); q = z["body_p"]; c = (F.base[sex][:S] - [0, 0, F.base[sex][:S, 2].min()]); g = [z[f"strand{j}_p"].reshape(len(z[f"strand{j}_n"]), -1, 3) for j in range(9) if f"strand{j}_p" in z.files]
                    own = (1 + len(beard.STYLES[L["beard"]].get("braids", [])) if L["beard"] else 0) + (2 if L.get("plaits") else 0)        # show.py's order: beard, plaits, hairline, brows
                    if own: strands(race.title() + (L["beard"] + "Beard" if L["beard"] else L["plaits"].title() + "Plaits") + (who["name"] if L.get("plaits") else ""), g[:own], q, c)
                    if i == 1: strands(race.title() + {"f": "Women", "m": "Men"}[sex] + "Hairline", g[own:own + 1], q, c)        # for every combed-back style: fine hairs at the edge and before the ears
    json.dump(dict(comment="Who the elves and dwarves are (tools/races/folk/people.py, written by export.py). skin, lip sRGB; iris, hair linear; legLength, armLength: share of the limb the skeleton gains or loses; layers: sliders of assets/skin_layers. Not read by the game yet.", **info), open(os.path.join(OUT, "people.json"), "w"), indent=1); return bad
