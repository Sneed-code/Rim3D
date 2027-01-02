"""The whirlwind's clip: the feet of a recorded spinning cut, made endless, under the arms of a wide level cut held out. Its own turning is
taken out: the sim turns the body (Martial.h), once round for each time through.

  python3 tools/melee/whirl.py [NAME]      PAIR_WORK/clips/NAME.npz (tools/mocap/pair's form); then tofbx.py makes the .fbx

Its last frame is its first: the frames before its end flow over into those before its beginning."""
import os, sys
import numpy as np

CLIPS = os.environ.get("PAIR_WORK", "/root/work/pair") + "/clips"


def quats(m):
    t = np.empty(m.shape[:-2] + (4, 4)); K = np.asarray(m, float)
    x = [K[..., i, j] for i in range(3) for j in range(3)]
    t[..., 0, 0] = x[0] + x[4] + x[8]; t[..., 1, 1] = x[0] - x[4] - x[8]; t[..., 2, 2] = x[4] - x[0] - x[8]; t[..., 3, 3] = x[8] - x[0] - x[4]
    for i, j, v in ((0, 1, x[7] - x[5]), (0, 2, x[2] - x[6]), (0, 3, x[3] - x[1]), (1, 2, x[1] + x[3]), (1, 3, x[2] + x[6]), (2, 3, x[5] + x[7])): t[..., i, j] = t[..., j, i] = v
    return np.linalg.eigh(t)[1][..., -1]


def mats(q):
    w, x, y, z = np.moveaxis(q / np.linalg.norm(q, axis=-1, keepdims=True), -1, 0)
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], -1), np.stack([2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)], -1), np.stack([2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)], -1)], -2)


def slerp(a, b, u):
    s = np.sign((a * b).sum(-1, keepdims=True)); s[s == 0] = 1; return mats(quats(np.zeros((1, 3, 3)) + np.eye(3)) * 0 + a * (1 - u) + b * s * u)


FEET, FROM, TO, OVER = "GreatSwordGreatSwordHighSpinAttack", 8, 32, 6     # one time round, and over how many frames it closes
ARMS, HELD, SWAY = "GreatSwordGreatSwordSlash3", 26., .8                 # the moment the blade is level and far out, frames it sways about it
RISE = .5                                                                # how much of that cut's stoop is taken out of the back
WIDE = float(os.environ.get("WIDE", 6))                                   # degrees each leg stands further out, so that no foot goes through the other calf as they cross
LEGS = ("UpLeg", "Leg", "Foot", "ToeBase")
MIRROR = np.diag([-1., 1., 1.])


def turns(f):
    """A clip as turns from the rest pose, the way its hips face taken out of all of it, and the hips' height."""
    z = np.load(f"{CLIPS}/{f}.npz"); names = [str(n) for n in z["names"]]; h = names.index("Hips"); return z, names, z["R"].astype(float) @ np.swapaxes(z["R0"], 1, 2), z["P"][:, h].astype(float)


def unturned(D, h):
    w = D[:, h] @ [0, -1, 0]; a = -np.arctan2(w[:, 1], w[:, 0]) - np.pi / 2; c, s, o = np.cos(a), np.sin(a), 0 * a
    return np.stack([np.stack([c, -s, o], -1), np.stack([s, c, o], -1), np.stack([o, o, o + 1], -1)], -2)[:, None] @ D


def main():
    name = (sys.argv[1:] or ["Whirlwind"])[0]; z, names, D, P = turns(FEET); h = names.index("Hips"); other = [names.index(n.replace("Left", "#").replace("Right", "Left").replace("#", "Right")) for n in names]
    D = unturned(MIRROR @ D[:, other] @ MIRROR, h); q = quats(D); n = TO - FROM; out, up = D[FROM:TO + 1].copy(), P[FROM:TO + 1, 2].copy()    # the other way round: the arms' cut goes that way
    for i in range(1, OVER + 1):
        u = i / OVER; u = u * u * (3 - 2 * u); j = n - OVER + i; out[j] = slerp(q[FROM + j], q[FROM - OVER + i], u); up[j] = P[FROM + j, 2] * (1 - u) + P[FROM - OVER + i, 2] * u
    _, own, A, _ = turns(ARMS); assert own == names; A = unturned(A, h); qa = quats(A)
    for k in range(n + 1):
        f = HELD + SWAY * np.sin(2 * np.pi * k / n); i = int(f); a = slerp(qa[i], qa[i + 1], f - i); hips = out[k, h]
        for b, m in enumerate(names):
            if b != h and not any(m.endswith(x) or x + "_" in m for x in LEGS): out[k, b] = hips @ a[h].T @ a[b]
        # The back straighter, the arms as they were.
        way = out[k, names.index("Spine2")] @ [0, 0, 1]; ax = np.cross(way, [0, 0, 1]); w = RISE * np.arcsin(np.linalg.norm(ax)); x, y, v = ax / np.linalg.norm(ax); C = np.array([[0, -v, y], [v, 0, -x], [-y, x, 0]])
        for b, m in enumerate(names):
            if m.endswith(LEGS[:2]):
                e = np.radians(WIDE) * (-1 if m.startswith("Left") else 1); out[k, b] = np.array([[np.cos(e), 0, np.sin(e)], [0, 1, 0], [-np.sin(e), 0, np.cos(e)]]) @ out[k, b]
            if m.startswith(("Spine", "Neck", "Head", "LeftShoulder", "RightShoulder", "SIM.Breast", "DEF.Breast")): out[k, b] = (np.eye(3) + np.sin(w) * C + (1 - np.cos(w)) * C @ C) @ out[k, b]
    R = out @ z["R0"]; at = np.zeros((n + 1, len(names), 3)); at[:, h, 2] = up
    np.savez(f"{CLIPS}/{name}.npz", names=z["names"], P=at.astype("f4"), R=R.astype("f4"), R0=z["R0"], H0=z["H0"]); print(name, n / 30, "s a turn")


main()
