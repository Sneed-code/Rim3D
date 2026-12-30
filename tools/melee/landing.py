"""The heroic leap's clips: a recorded blow from the air, landed in a deep crouch with the weapon driven to the ground, and up again quickly into the stance.

  python3 tools/melee/landing.py     PAIR_WORK/clips/LeapTwo.npz (both hands) and LeapOne.npz; then tools/executions/tofbx.py makes the .fbx
Frames 0 to HIT are the flight, the blow lands with the feet at HIT, DEEP is the lowest, LONG the stance again."""
import numpy as np
from thrust import CLIPS, STANCE, Rig, about, ease, unit

AIR, HIT, DEEP, STAY, LONG = 22, 12, 15, 19, 33     # AIR: the frame of SwordLanding it begins with
LOW, STOOP = .40, 26                                # how high the hips are at the lowest (metres of a 1.75 m body), how far the back leans further
ARMS = {"LeapTwo": ("SwordLanding", 22), "LeapOne": ("ProMeleeAxeStandingMeleeAttackDownward", 13.5)}
LIKE = {"LeapTwo": "DashTwo", "LeapOne": "DashOne"}
FEET = {"Left": (.17, -.34), "Right": (-.17, .30)}   # where they stand in the crouch, from the hips (x to the left, y back)
BLOW = {"LeapTwo": ((-.06, -.60, .02), (.02, -.93, -.34)), "LeapOne": ((-.35, -.44, .18), (.10, -.93, -.34))}     # the right hand from the hips at the lowest, and which way the blade points
FREE = (.46, .04, .20)                               # the other hand of a one-handed blow, out to the side for balance
LEGS = ("UpLeg", "Leg", "Foot", "ToeBase", "Toe_End")


def mix(A, B, u):
    """Between two turns, by the short way."""
    C = np.swapaxes(A, -1, -2) @ B; out = np.empty_like(C)
    for k in np.ndindex(C.shape[:-2]):
        c = C[k]; a = np.arccos(np.clip((np.trace(c) - 1) / 2, -1, 1)); v = np.array([c[2, 1] - c[1, 2], c[0, 2] - c[2, 0], c[1, 0] - c[0, 1]])
        out[k] = about(v, np.degrees(a) * u) if np.linalg.norm(v) > 1e-7 else np.eye(3)
    return A @ out


def leg(s, side, n): return s.i[side + n]


def foot(B, D, hip, side):
    p = np.asarray(hip, float)
    for a, b in (("Hips", side + "UpLeg"), (side + "UpLeg", side + "Leg"), (side + "Leg", side + "Foot")): p = p + D[B.i[a]] @ (B.H0[B.i[b]] - B.H0[B.i[a]])
    return p


def between(a, b):
    a, b = unit(a), unit(b); v = np.cross(a, b); s = np.linalg.norm(v); return np.eye(3) if s < 1e-8 else about(v, np.degrees(np.arctan2(s, a @ b)))


def stand(B, D, hip, side, at, turn):
    """The foot there and turned so, the knee ahead and a little out."""
    U, L, F = (B.i[side + n] for n in ("UpLeg", "Leg", "Foot")); hip0 = np.asarray(hip, float) + D[B.i["Hips"]] @ (B.H0[U] - B.H0[B.i["Hips"]])
    l1, l2 = np.linalg.norm(B.H0[L] - B.H0[U]), np.linalg.norm(B.H0[F] - B.H0[L]); v = at - hip0; d = min(np.linalg.norm(v), (l1 + l2) * .995); u = unit(v)
    pole = np.array([.35 if side == "Left" else -.35, -1, .15]); c = (l1 * l1 + d * d - l2 * l2) / (2 * l1 * d); knee = hip0 + u * l1 * c + unit(pole - u * (pole @ u)) * l1 * np.sqrt(max(0, 1 - c * c)); end = hip0 + u * d
    D[U] = between(D[U] @ (B.H0[L] - B.H0[U]), knee - hip0) @ D[U]; D[L] = between(D[L] @ (B.H0[F] - B.H0[L]), end - knee) @ D[L]; old = D[F].copy(); D[F] = turn
    for n in B.n:
        if n.startswith(side + "Toe"): D[B.i[n]] = turn @ old.T @ D[B.i[n]]
    return np.linalg.norm(v) - d


def main(name):
    B = Rig("SwordLanding", Rig("DashTwo")); S = Rig(STANCE[LIKE[name]], B); A = Rig(ARMS[name][0], B); i = B.i; two = name == "LeapTwo"; assert B.n == S.n == A.n
    st, sh = S.D[0], S.P[0, i["Hips"]] * [0, 0, 1]; legs = [k for n, k in i.items() if any(n.endswith(x) for x in LEGS)]; up = [k for k in range(len(B.n)) if k not in legs]
    X = lambda n: S.at(st, sh, n); rel = st[i["RightHand"]].T @ (X("LeftHand") - X("RightHand")); relD = st[i["RightHand"]].T @ st[i["LeftHand"]]; back, way0 = X("RightHand") - sh, S.blade(st, sh)
    ground = {q: foot(S, st, sh, q) for q in FEET}; flat = {q: st[i[q + "Foot"]] for q in FEET}; D = np.empty((LONG + 1, len(B.n), 3, 3)); hips = np.zeros((LONG + 1, 3)); short = 0
    def flight(k):
        """The air: the body and legs of the leap, the arms and back of the blow."""
        f = ARMS[name][1] + k * (1 if two else 1.04); j = int(f); a = mix(A.D[j], A.D[min(j + 1, len(A.D) - 1)], f - j); d = B.D[AIR + k].copy(); d[up] = a[up]; return d
    base = flight(HIT); hz = B.P[AIR + HIT, i["Hips"], 2]
    # The crouch: the hips level and square to the blow, the back over the front knee, the head up.
    deep = base.copy(); deep[i["Hips"]] = about((1, 0, 0), 12) @ st[i["Hips"]]
    for n in B.n:
        if i[n] in up and n != "Hips": deep[i[n]] = about((1, 0, 0), {"Spine": STOOP * .4, "Neck": 0, "Head": 0}.get(n, STOOP * (.7 if n == "Spine1" else 1))) @ st[i[n]]
    deep[i["Head"]] = about((1, 0, 0), 4) @ st[i["Head"]]; deep[i["Neck"]] = about((1, 0, 0), 12) @ st[i["Neck"]]
    for k in range(LONG + 1):
        if k <= HIT: d = flight(k); hips[k, 2] = B.P[AIR + k, i["Hips"], 2]
        else:
            down = ease(min(1, (k - HIT) / (DEEP - HIT))); rise = ease(np.clip((k - STAY) / (LONG - STAY), 0, 1)); d = mix(mix(base, deep, down), st, rise); hips[k, 2] = (hz * (1 - down) + LOW * down) * (1 - rise) + sh[2] * rise
        D[k] = d; h = hips[k]
        # The feet: together with the blow they are down, and there they stay until the body is up; then one small step each into the stance.
        for q, back_ in (("Left", 0), ("Right", 3)):
            u = ease(np.clip((k - (HIT - 5)) / 5, 0, 1)); w = ease(np.clip((k - STAY - 3 - back_) / 7, 0, 1)); g = np.array([*FEET[q], ground[q][2]]); e = ground[q]
            if u <= 0: continue
            air = foot(B, d, h, q); at = air * (1 - u) + g * u if k <= HIT else g * (1 - w) + e * w + [0, 0, .06 * np.sin(np.pi * w)]
            tip = 0 if q == "Left" else 28 * (1 - w) * u     # the hind foot stands on its ball
            turn = mix(d[i[q + "Foot"]], about((1, 0, 0), tip) @ flat[q], u); at = at + [0, 0, .11 * np.sin(np.radians(tip))]; short = max(short, stand(B, D[k], h, q, at, turn))
        if k <= HIT and u >= 1: base = D[k].copy()
        if k < HIT: continue
        # The weapon: from where the blow has it down to the ground, then up into the stance.
        u = ease(min(1, (k - HIT) / (DEEP - HIT))); w = ease(np.clip((k - STAY) / (LONG - STAY), 0, 1)); hb, wb = B.at(base, hips[HIT], "RightHand") - hips[HIT], B.blade(base, hips[HIT])
        hand = h + (hb * (1 - u) + np.array(BLOW[name][0]) * u) * (1 - w) + back * w + [-.10 * np.sin(np.pi * w), 0, 0]; way = unit(unit(unit(wb) * (1 - u) + unit(np.array(BLOW[name][1])) * u) * (1 - w) + way0 * w)
        T = mix(base[i["RightHand"]], between(way0, way) @ st[i["RightHand"]], u); short = max(short, B.reach(D[k], h, "Right", hand, T, np.array([-.8, .4, -.3])))
        if not two:
            lh = B.at(D[k], h, "LeftHand"); s_ = ease(np.clip((k - STAY) / (LONG - STAY - 3), 0, 1)); b = B.at(base, hips[HIT], "LeftHand") - hips[HIT]; e = X("LeftHand") - sh
            out = h + (b * (1 - u) + np.array(FREE) * u) * (1 - s_) + e * s_ + [.08 * np.sin(np.pi * s_), 0, 0]; short = max(short, B.reach(D[k], h, "Left", out, mix(base[i["LeftHand"]], D[k][i["LeftHand"]], u), np.array([.8, .5, -.2])))
        if two:
            right = B.at(D[k], h, "RightHand"); lb = B.at(base, hips[HIT], "LeftHand") - B.at(base, hips[HIT], "RightHand"); l = base[i["RightHand"]].T @ lb; lD = base[i["RightHand"]].T @ base[i["LeftHand"]]
            short = max(short, B.reach(D[k], h, "Left", right + T @ (l * (1 - u) + rel * u), T @ mix(lD, relD, u), np.array([.8, .1, -.6])))
    P = np.zeros((LONG + 1, len(B.n), 3)); P[:, i["Hips"]] = hips
    np.savez(f"{CLIPS}/{name}.npz", names=B.names, P=P.astype("f4"), R=(D @ B.R0).astype("f4"), R0=B.R0.astype("f4"), H0=B.H0.astype("f4")); print(name, LONG / 30, "s, the blow at", HIT / 30, "; a limb short by at most", round(short, 3), "m")
    j = np.stack([[B.at(D[k], hips[k], n) if not n.endswith("Foot") else foot(B, D[k], hips[k], n[:-4]) for n in ("RightHand", "LeftHand", "Head", "LeftFoot", "RightFoot")] for k in range(LONG + 1)]); v = np.linalg.norm(np.diff(j, axis=0), axis=2); print("   farthest in one frame", dict(zip(("right hand", "left hand", "head", "left foot", "right foot"), np.round(v.max(0), 2))), "at", v.argmax(0))


if __name__ == "__main__":
    for n in ARMS: main(n)
