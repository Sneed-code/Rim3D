"""Numbers for a recorded duel (stage.py): feet that slide on the ground, jumps in a frame, the blade at the blow.
python3 review.py duel.json [--no-feet]"""
import sys
from stage import *


def tip(o, length=.85):
    p, w = grip(o["X"]); return p + w * length


def report(path, feet=True, table=None):
    j, F = run(path, feet=feet, table=table); res = []
    for f in F[:1 if not j.get("foe", 1) else 2]:
        X = np.array([o["X"] for o in f.out]); ank = X[:, [I["foot_l"], I["foot_r"]]]; ball = X[:, [I["ball_l"], I["ball_r"]]]
        # A foot is on the ground while its ball or heel is as low as it stands.
        lowA, lowB = np.percentile(ank[..., 2], 5), np.percentile(ball[..., 2], 5); on = (ank[..., 2] < lowA + .025) | (ball[..., 2] < lowB + .02)
        P = np.where((ball[..., 2:] < lowB + .02), ball, ank); v = np.linalg.norm(np.diff(ball[..., :2], axis=0), axis=-1); v2 = np.linalg.norm(np.diff(ank[..., :2], axis=0), axis=-1)
        slide = np.where(on[1:] & on[:-1], np.minimum(v, v2), 0)
        acc = np.linalg.norm(np.diff(X, 2, axis=0), axis=-1); hand = np.linalg.norm(np.diff(X[:, I["hand_r"]], axis=0), axis=-1) * FPS
        runs = []; last = None
        for k, o in enumerate(f.out):
            if o["name"] != last: runs.append([o["name"] or "-", k, k]); last = o["name"]
            runs[-1][2] = k
        for n, a, b in runs:
            s = slice(a, max(a + 1, b)); ph = [q["phase"] for q in f.out[a:b + 1]]; hit = next((i for i in range(1, len(ph)) if ph[i] == 2 and ph[i - 1] == 1), None)
            r = dict(clip=n, frames=b - a + 1, slide_cm=round(float(slide[s].sum() * 100), 1), worst_slide=round(float(slide[s].max() * FPS), 2), pop_cm=round(float(acc[max(0, a - 2):b].max() * 100), 1) if b > a else 0, hand_top=round(float(hand[s].max()), 1))
            if hit: r["hit_frame"] = hit; r["hand_at_hit"] = round(float(hand[min(a + hit, len(hand) - 1)]), 1); r["top_at"] = int(hand[s].argmax())
            res.append(r)
        res.append(None)
    return res, F


if __name__ == "__main__":
    for r in report(sys.argv[1], "--no-feet" not in sys.argv)[0]: print(" ".join(f"{k}={v}" for k, v in r.items()) if r else "--")
