"""Where each attack clip's blade is fastest against the moment its blow lands: python3 timing.py [moveset ...]"""
import sys
from stage import *
from stage import Body2

R = json.load(open(REPO + "/data/defs/Rules/SoulsRules.json")); R = R[0] if isinstance(R, list) else R; T = clips(); B = Body2("man")
want = sys.argv[1:]


def tips(c, L):
    q, h = B.clip(take(c)); a, b = int(round(c["from"] * 30)), min(len(q) - 1, int(round((c["from"] + c["seconds"]) * 30))); P = []; F = []
    for f in range(a, b + 1):
        D, X = B.fk(q[f], h[f]); p, w = grip(X); P.append(p + w * L); F.append(X)
    return np.array(P), np.array(F)


seen = set()
if __name__ == "__main__":
    for key, ms in R["movesets"].items():
        if want and key not in want: continue
        print("==", key, "speed", ms.get("speed"), "light", ms.get("lightSpeed"), "heavyPace", ms.get("heavyPace"))
        for kind, names in ms["clips"].items():
            for n in names:
                if (n, kind) in seen or n not in T: continue
                seen.add((n, kind)); c = T[n]
                if not os.path.exists(f"{WORK}/clips/{take(c)}.npz"): print("  missing", n); continue
                P, X = tips(c, 1.1 if "TwoHand" in key else .72); v = np.linalg.norm(np.diff(P, axis=0), axis=-1) * 30; hit = c["hitSeconds"] * 30; k = int(v.argmax()) + .5
                kindr = R["kinds"].get(kind, {}); pace = kindr.get("speed", 1) * ms.get("speed", 1) * (ms.get("lightSpeed", 1) if kind == "Light" else 1)
                if kind == "Heavy" and ms.get("heavyPace"): pace = ms["heavyPace"]
                i = min(len(v) - 1, int(hit)); H = min(len(P) - 1, int(round(hit))); face = X[H][I["pelvis"]]; rel = P[H] - face
                hot = np.nonzero(v > .5 * v.max())[0]
                print(f"  {kind:12s} {n[7:]:20s} {take(c)[:22]:22s} pace {pace:.2f} hit {hit:4.1f}/{len(v)}  peak {v.max():4.1f} at {k:4.1f} ({k - hit:+.1f})  at hit {v[max(0,i-1):i+2].max():4.1f}  fast {hot[0]}-{hot[-1] + 1}  tip at hit ahead {-rel[1]:+.2f} right {-rel[0]:+.2f} up {P[H][2]:.2f}  wind-up {c['hitSeconds'] / pace:.2f}s rec {(c['seconds'] - c['hitSeconds']) / pace:.2f}s")
