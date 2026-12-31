"""Do the lids stay clear of the eyeballs, however far they close and wherever the eye looks (docs/design/no-clipping.md)? Measures every eye of a
body in every clip: the skin round it against a ball as big as the eye is anywhere, for in the game it may look anywhere.

  python3 tools/monsters/lids.py <who> <folder with Body.npz and Moves.npz> [every]        exits 1 if a lid goes into an eye"""
import sys

import numpy as np

WHO, FOLDER = sys.argv[1:3]
EVERY = int(sys.argv[3]) if len(sys.argv) > 3 else 3
FRONT = np.cos(np.radians(72))
MOST = 0.0015                                              # metres on a body of size 1: less than the lid's own thickness
FRONT = np.cos(np.radians(72))
z, moves = np.load(f"{FOLDER}/Body.npz"), np.load(f"{FOLDER}/Moves.npz")
names = [str(n) for n in z["names"]]
P, F, I, W, H = z["P"].astype(float), z["F"], z["I"], z["W"], z["head"].astype(float)
skin, hard = np.unique(F[z["slot"] == 0]), np.unique(F[z["slot"] == 1])
faces = F[z["slot"] == 0]


def put(who, G, J):
    return sum(W[who][:, k, None] * (J[I[who][:, k]] + np.einsum("nij,nj->ni", G[I[who][:, k]], P[who] - H[I[who][:, k]])) for k in range(4))


worst = {}
for eye, at, size in zip([str(e) for e in z["eyes"]], z["eye_at"], z["eye_size"]):
    b = names.index(eye)
    ball = hard[np.linalg.norm(P[hard] - at, axis=1) < 1.12 * size]
    far = np.linalg.norm(P[ball] - at, axis=1).max()
    near = np.linalg.norm(P[faces] - at, axis=2).min(1) < 1.6 * size
    mine, corner = np.unique(faces[near], return_inverse=True)
    corner = corner.reshape(-1, 3)
    ahead = z["eye_look"][[str(e) for e in z["eyes"]].index(eye)]
    ahead = ahead / np.linalg.norm(ahead)
    holds = int(z["parents"][b])

    def depth(p, middle, turn, front=FRONT):
        """How far inside the ball each point and each face's middle is; what lies further round than one can see from in front doesn't count."""
        d = np.concatenate([p, p[corner].mean(1)]) - middle
        r = np.linalg.norm(d, axis=1)
        return np.where(d @ (turn @ ahead) > front * r, far - r, -1.0)

    seen = depth(P[mine], at, np.eye(3), -2.0) < 0.0005          # the socket's lining goes on behind the ball: only what is in front of it at rest counts
    for clip in [str(n) for n in moves["names"]]:
        for f in range(0, len(moves[clip + "_G"]), EVERY):
            G, J = moves[clip + "_G"][f].astype(float), moves[clip + "_J"][f].astype(float)
            p = put(mine, G, J)
            deep = np.where(seen, depth(p, J[b] + G[b] @ (at - H[b]), G[holds]), -1.0)
            k = deep.argmax()
            if deep[k] > worst.get(eye, (-1,))[0]:
                worst[eye] = (deep[k], clip, f, int((deep > MOST).sum()))
bad = 0
for eye, (deep, clip, f, many) in worst.items():
    bad += deep > MOST
    print(f"{'BAD ' if deep > MOST else 'ok  '}{eye:12} deepest {deep * 1000:6.1f} mm  {clip} frame {f}, {many} spots")
sys.exit(int(bad > 0))
