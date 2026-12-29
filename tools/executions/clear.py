"""Both people of an execution under the game's own no-clipping rule (Unclip.cpp, as UpdateUnclip runs it with the two as partners: each gives way by
half, last frame's other): how deep they are in each other and in themselves before and after it, every frame the victim is alive, and how far it moved anything.

    PAIR_WORK=... python3 tools/executions/clear.py fists slight,huge huge,slight ...   (no pairs: smith on drifter, slight on huge, huge on slight)"""
import os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import importlib.util
import play, bodies
from body import BONES
of = importlib.util.spec_from_file_location("clipping_rule", HERE + "/../clipping/rule.py"); clipping = importlib.util.module_from_spec(of); of.loader.exec_module(clipping)   # (mocap/pair has a rule.py too)
FPS, LIMIT = 30, .02; LOUD = os.environ.get('LOUD')   # LOUD=1: every frame, what moved most and what was deepest before
SOLID = {}


def solid(name, b):
    if name not in SOLID: SOLID[name] = clipping.person(b)
    SOLID[name].reset(); return SOLID[name]


def check(act, killer, victim):
    A = play.act(act, killer, victim); S = solid("k" + killer, A.K.b), solid("v" + victim, A.V.b); last = None; rows = []; moved = [(0., 0, 0.)] * 2; paths = [[], []], [[], []]
    end = min(A.end, getattr(A, "hit", A.end)) - .05
    names = [BONES[b] for b in S[0].bone], [BONES[b] for b in S[1].bone]
    def told(i, me, other): return "-" if i < 0 else names[me][i] if i < len(names[me]) else "their " + names[other][i - len(names[me])]
    for t in np.arange(0, end, 1 / FPS):
        P = [s.pose(*f(t)) for s, f in zip(S, (A.killer, A.lies))]; T = [s.tubes(p) for s, p in zip(S, P)]; Q = []
        for k in (0, 1):
            q, o = S[k].step(P[k], (last or T)[1 - k], .5, dt=1 / FPS, trunk=[int(x < 0) for x in S[1 - k].limb]); Q.append(q); far = np.linalg.norm(q[:, :3] - P[k][:, :3], axis=1); m = int(far.argmax()); moved[k] = max(moved[k], (float(far[m]), m, t)); paths[0][k].append(P[k][:, :3]); paths[1][k].append(q[:, :3])
        last = [s.tubes(q) for s, q in zip(S, Q)]
        b, a = S[0].clip(P[0], T[1]), S[0].clip(Q[0], last[1]); rows.append((t, b[0], a[0], told(b[1], 0, 1) + " in " + told(b[2], 0, 1), told(a[1], 0, 1) + " in " + told(a[2], 0, 1)))
        if LOUD:
            far = [np.linalg.norm(q[:, :3] - p[:, :3], axis=1) for p, q in zip(P, Q)]; print("   %.2f moved %s %.0f, their %s %.0f; %.0f cm %s; left %.0f" % (t, BONES[far[0].argmax()], far[0].max() * 100, BONES[far[1].argmax()], far[1].max() * 100, b[0] * 100, rows[-1][3], a[0] * 100))
    B, C = np.array([r[1] for r in rows]), np.array([r[2] for r in rows]); i, j = int(B.argmax()), int(C.argmax()); jump = [max(float(np.linalg.norm(np.diff(np.array(p), 2, axis=0), axis=2).max()) for p in q) * 100 for q in paths]
    print(f"{act:7} {killer:>7} on {victim:7} before {B[i] * 100:5.1f} cm at {rows[i][0]:.1f} ({rows[i][3]}), {100 * (B > LIMIT).mean():3.0f}% of frames; after {C[j] * 100:4.1f} cm at {rows[j][0]:.1f} ({rows[j][4]}), {100 * (C > LIMIT).mean():3.0f}%; "
          f"moved the killer's {BONES[moved[0][1]]} {moved[0][0] * 100:.0f} cm at {moved[0][2]:.1f}, the victim's {BONES[moved[1][1]]} {moved[1][0] * 100:.0f} at {moved[1][2]:.1f}; jerk {jump[0]:.1f} -> {jump[1]:.1f} cm", flush=True)
    return C.max(), (C > LIMIT).mean()


if __name__ == "__main__":
    for act in sys.argv[1].split(","):
        for pair in sys.argv[2:] or ["smith,drifter", "slight,huge", "huge,slight"]: check(act, *pair.split(","))
