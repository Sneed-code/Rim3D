"""Is a body wrung or pinched? For every frame of a move and both people in it: how far each bone is turned about itself against its neighbour, and how
much of its thickness the skin (and the clothes) keeps at the waist, neck, hips, knees, ankles, shoulders, elbows and wrists. A joint that is only
bent keeps its thickness; one that is wrung like a cloth loses it. Clipping checks don't see this: sneed did (2026-12-25).

    python3 tools/executions/wrung.py                              the long spear, all ways to lie, slight to huge bodies: what fails, and exit code 1
    python3 tools/executions/wrung.py --clip NAME [NAME ...]       one clip on the same bodies

The limits come from a real recording of someone pushing up off the floor (cmu_140_01), with room for a roll; Kimodo's struggle as it came kept 26 %
of the waist. Some library recordings fail at the ankle: their feet are tracked badly, so don't use those feet."""
import os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.join(HERE, "../mocap/pair"), os.path.join(HERE, "../melee")]
from pose import I
import bodies
from body import BONES, PAR
from stage import CHILD

# joint (the bone that begins there): most twist against the bone before it (degrees), least thickness it keeps
SPINE = {b: (35., .80) for b in BONES if b.startswith("spine")} | {b: (45., .72) for b in BONES if b.startswith("neck")} | {"head": (50., .75)}
LIMB = dict(thigh=(95., .60), calf=(40., .55), foot=(50., .60), upperarm=(125., .45), lowerarm=(60., .50), hand=(95., .50))
LIMITS = SPINE | {f"{b}_{s}": v for b, v in LIMB.items() for s in "lr"}
BODIES = "man", "slight", "huge", "woman"


def twist(Q, axis):
    v = np.array([Q[2, 1] - Q[1, 2], Q[0, 2] - Q[2, 0], Q[1, 0] - Q[0, 1]]); return np.degrees(2 * np.arctan2(v @ axis, 1 + np.trace(Q))) if 1 + np.trace(Q) > 1e-6 else 180.


class Skin:
    """The skin round each joint of a body, and how thick it is there when it stands."""

    def __init__(s, b):
        H = s.H = b["head"]; s.ring = []; s.axis = {}
        for j in LIMITS:
            c = I[j]; base, _, side = j.rpartition("_"); n = f"{CHILD[base]}_{side}" if base in CHILD else next((BONES[k] for k in range(len(BONES)) if PAR[k] == c), None); s.axis[j] = (H[I[n]] - H[c]) if n else H[c] - H[PAR[c]]; s.axis[j] = s.axis[j] / np.linalg.norm(s.axis[j])
            for p in b["parts"]:
                W = p["W"]; m = (W[:, PAR[c]] > .2) & (W[:, c] > .2)
                if m.sum() < 12 or "short" in p["name"] or "long" in p["name"]: continue
                k = np.nonzero(W[m].max(0) > 1e-4)[0]; s.ring.append((j, p["name"], p["v"][m], W[m][:, k], k, s.thick(p["v"][m])))

    @staticmethod
    def thick(v): return np.linalg.norm(v - v.mean(0), axis=1).mean()

    def look(s, D, X):
        """[(joint, twist, thickness kept)] of one frame."""
        kept = {}
        for j, _, v, W, k, was in s.ring: x = sum(W[:, [i]] * ((v - s.H[n]) @ D[n].T + X[n]) for i, n in enumerate(k)); kept[j] = min(kept.get(j, 9.), s.thick(x) / was)
        return [(j, twist(D[PAR[I[j]]].T @ D[I[j]], s.axis[j]), kept.get(j, 1.)) for j in LIMITS]


def judge(skin, frames, say=False):
    """The worst of each joint over (seconds, D, X)... and the joints that go over a limit."""
    worst = {j: [0., 0., 9., 0.] for j in LIMITS}
    for t, D, X in frames:
        for j, w, k in skin.look(D, X):
            q = worst[j]
            if abs(w) > q[0]: q[:2] = abs(w), t
            if k < q[2]: q[2:] = k, t
    if say: print("  " + "  ".join(f"{j} {q[0]:.0f}/{q[2]:.2f}" for j, q in worst.items()))
    return [f"{j}: twisted {q[0]:.0f} degrees at {q[1]:.2f} s, keeps {q[2]:.0%} of its thickness at {q[3]:.2f} s" for j, q in worst.items() if q[0] > LIMITS[j][0] or q[2] < LIMITS[j][1]]


def main():
    from stage import Body
    bad = 0; say = "--say" in sys.argv
    if "--clip" in sys.argv:
        for name in [x for x in sys.argv[sys.argv.index("--clip") + 1:] if not x.startswith("--")]:
            for who in BODIES:
                b = Body(who); q, h = b.clip(name); f = judge(Skin(b.b), ((i / 30, *b.fk(q[i], h[i])) for i in range(0, len(q), 2)), say); bad += len(f); print(f"{name} on {who}: {'fine' if not f else ''}"); [print("  ", x) for x in f]
    else:
        from scene import Scene
        for how in ("back", "side", "front"):
            for killer, victim in (("man", "slight"), ("huge", "man"), ("woman", "huge"), ("slight", "woman")):
                S = Scene(killer, victim, how); T = np.arange(S.start, S.end, 1 / 15)
                for role, b, at in (("killer", S.K, S.killer), ("victim", S.V, S.lies)): f = judge(Skin(b.b), ((t, *at(t)) for t in T), say); bad += len(f); print(f"{how}, {role} {killer if role == 'killer' else victim}: {'fine' if not f else ''}"); [print("  ", x) for x in f]
    print("WRUNG" if bad else "no body wrung or pinched"); sys.exit(bool(bad))


if __name__ == "__main__": main()
