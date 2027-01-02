"""The dash's clips: the feet and back of a recorded spear lunge, the weapon driven straight ahead by the hands as they hold it in its own stance.

  python3 tools/melee/thrust.py      PAIR_WORK/clips/DashTwo.npz (both hands on the grip) and DashOne.npz (the other arm stays as in its stance)
then tools/executions/tofbx.py makes the .fbx. Its times are A_SpearStep's from 0.7333 s on (Motion_SS_Riposte): the blow at 0.5333 s."""
import os
import numpy as np

CLIPS = os.environ.get("PAIR_WORK", "/root/work/pair") + "/clips"
BODY, FROM, LONG, HIT = "SpearStep", 22, 45, 16
# When (frames), where the right hand is from the hips (x to their left, y back, z up; metres of a 1.75 m body), which way the blade points,
# how far the chest turns with it (degrees, right shoulder forward).
WAY = [(0, None, None, 0), (5, (-.27, -.40, .13), (-.15, -.85, .5), 0), (10, (-.33, -.27, .15), (.0, -1, .10), -8), (14, (-.33, -.29, .18), (.0, -1, .06), -4), (17, (-.10, -.66, .33), (.0, -1, .03), 34),
       (24, (-.09, -.68, .33), (.0, -1, .03), 36), (34, (-.12, -.60, .24), (.05, -.9, .35), 14), (45, None, None, 0)]
STANCE = {"DashTwo": "GreatSwordGreatSwordIdle", "DashOne": "ProSwordAndShieldSwordAndShieldIdle"}


def unit(v): return v / np.linalg.norm(v)


def between(a, b):
    a, b = unit(a), unit(b); v = np.cross(a, b); c = a @ b; K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + K + K @ K / max(1e-6, 1 + c)


def about(ax, deg):
    x, y, z = unit(np.asarray(ax, float)); a = np.radians(deg); K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]]); return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


def near(M): u, _, v = np.linalg.svd(M); return u @ np.diag([1, 1, np.linalg.det(u @ v)]) @ v


class Rig:
    def __init__(s, f, like=None):
        z = np.load(f"{CLIPS}/{f}.npz"); s.n = [str(n) for n in z["names"]]; s.i = {n: k for k, n in enumerate(s.n)}; s.R0, s.H0 = (like.R0, like.H0) if like else (z["R0"].astype(float), z["H0"].astype(float)); s.D = z["R"].astype(float) @ np.swapaxes(s.R0, 1, 2); s.P = z["P"].astype(float); s.names = z["names"]

    def up(s, n):
        side = n[:5] if n.startswith("Right") else n[:4] if n.startswith("Left") else ""; b = n[len(side):]
        chain = {"Spine": "Hips", "Spine1": "Spine", "Spine2": "Spine1", "Neck": "Spine2", "Head": "Neck"}
        if n in chain: return chain[n]
        if b == "Shoulder": return "Spine2"
        if n == "Head_end" or b == "ToeBase_end": return n[:-4]
        if b in ("UpLeg", "Leg", "Foot", "ToeBase"): return {"UpLeg": "Hips", "Leg": side + "UpLeg", "Foot": side + "Leg", "ToeBase": side + "Foot"}[b]
        if b in ("Arm", "ForeArm", "Hand"): return side + {"Arm": "Shoulder", "ForeArm": "Arm", "Hand": "ForeArm"}[b]
        return side + ("Hand" if b[-1:] == "1" else b[:-1] + str(int(b[-1]) - 1))

    def at(s, D, hip, n):
        if n == "Hips": return np.asarray(hip, float)
        p = s.up(n); return s.at(D, hip, p) + D[s.i[p]] @ (s.H0[s.i[n]] - s.H0[s.i[p]])

    def blade(s, D, hip):
        a, b = s.at(D, hip, "RightHandIndex1"), s.at(D, hip, "RightHandPinky1"); return unit(a - b)

    def reach(s, D, hip, side, hand, turn, pole):
        """The hand there, turned so; the elbow the way of the pole."""
        A, F, H = (s.i[side + b] for b in ("Arm", "ForeArm", "Hand")); a, f, h = (s.at(D, hip, side + b) for b in ("Arm", "ForeArm", "Hand"))
        l1, l2 = np.linalg.norm(f - a), np.linalg.norm(h - f); v = hand - a; d = min(np.linalg.norm(v), (l1 + l2) * .985); u = unit(v); short = np.linalg.norm(v) - d
        c = (l1 * l1 + d * d - l2 * l2) / (2 * l1 * d); e = a + u * l1 * c + unit(pole - u * (pole @ u)) * l1 * np.sqrt(max(0, 1 - c * c)); w = a + u * d
        D[A] = between(f - a, e - a) @ D[A]; f2 = s.at(D, hip, side + "ForeArm"); h2 = s.at(D, hip, side + "Hand"); D[F] = between(h2 - f2, w - f2) @ D[F]
        old = D[H].copy(); D[H] = turn
        for n, k in s.i.items():
            if n.startswith(side + "Hand") and n != side + "Hand": D[k] = turn @ old.T @ D[k]
        return short


def ease(u): return u * u * (3 - 2 * u)


def main(name):
    B = Rig(BODY); S = Rig(STANCE[name], B); assert B.n == S.n; i = B.i; D = B.D[FROM:FROM + LONG + 1].copy(); hips = B.P[FROM:FROM + LONG + 1, i["Hips"]].copy(); two = name == "DashTwo"
    st = S.D[0]; sh = S.P[0, i["Hips"]]; X = lambda n: S.at(st, sh, n); back = X("RightHand") - sh; way0 = S.blade(st, sh); rel = st[i["RightHand"]].T @ (X("LeftHand") - X("RightHand")); relD = st[i["RightHand"]].T @ st[i["LeftHand"]]
    arms = [n for n in B.n if n.startswith(("RightHand", "LeftHand", "RightArm", "RightFore", "LeftArm", "LeftFore", "RightShoulder", "LeftShoulder"))]; worst = 0
    for k in range(LONG + 1):
        j = max(q for q in range(len(WAY) - 1) if WAY[q][0] <= k); (t0, p0, w0, y0), (t1, p1, w1, y1) = WAY[j], WAY[j + 1]; u = ease((k - t0) / (t1 - t0))
        p0, w0, p1, w1 = (back if p0 is None else p0), (way0 if w0 is None else w0), (back if p1 is None else p1), (way0 if w1 is None else w1)
        hand = hips[k] + np.asarray(p0) * (1 - u) + np.asarray(p1) * u; way = unit(unit(np.asarray(w0, float)) * (1 - u) + unit(np.asarray(w1, float)) * u); turn = y0 * (1 - u) + y1 * u
        if not two and 14 < k < LONG: hand[0] -= .07 * min(1, (k - 14) / 3, (LONG - k) / 8)     # one arm alone needn't come to the middle
        if not two and k < 10: hand[0] -= .08 * np.sin(np.pi * k / 10)     # round the ribs of a big body
        # The chest turns into it, a third at each joint; the head stays on the target.
        for n, f in (("Spine", .33), ("Spine1", .66), ("Spine2", 1.)): D[k, i[n]] = about((0, 0, 1), turn * f) @ D[k, i[n]]
        chest = D[k, i["Spine2"]] @ st[i["Spine2"]].T
        for n in arms: D[k, i[n]] = chest @ st[i[n]]     # the arms as the stance has them on the chest, then led to where the weapon goes
        for n in B.n:
            if "Breast" in n: D[k, i[n]] = about((0, 0, 1), turn) @ D[k, i[n]]
        # The hand turns with the blade the short way from the stance.
        T = between(way0, way) @ st[i["RightHand"]]
        worst = max(worst, B.reach(D[k], hips[k], "Right", hand, T, np.array([-.7, .5, -.6] if two else [-1., .1, .1])))
        if two: right = B.at(D[k], hips[k], "RightHand"); worst = max(worst, B.reach(D[k], hips[k], "Left", right + T @ rel, T @ relD, np.array([.8, .1, -.6])))
    P = np.zeros((LONG + 1, len(B.n), 3)); P[:, i["Hips"]] = hips * [0, 0, 1]
    np.savez(f"{CLIPS}/{name}.npz", names=B.names, P=P.astype("f4"), R=(D @ B.R0).astype("f4"), R0=B.R0.astype("f4"), H0=B.H0.astype("f4")); print(name, LONG / 30, "s; an arm short by at most", round(worst, 3), "m")


if __name__ == "__main__":
    for n in STANCE: main(n)
