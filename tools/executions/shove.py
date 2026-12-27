"""The killer turns someone over with the foot, and the walk of the previews. The shove is one whole recorded performance (the push kick of the game's
own sword and shield set), slowed down, its foot led low: the toes go in under the side of the body, lift it and push it over (roll.py). The hands
keep the spear as the stance holds it.

    python3 tools/executions/shove.py [--write]     builds clips/ExecShove.npz and clips/SpearWalk.npz (previews only: the game walks by itself); --write: the shove's row in MotionClips.json"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

NAME, CLIP, SOURCE = "ExecShove", "Motion_Exec_Shove", "ProSwordAndShieldSwordAndShieldKick"
PACE = [(0., 0.), (.35, 8.), (.55, 12.), (1.05, 16.5), (1.25, 18.5), (1.70, 26.), (2.0, 32.), (2.15, 36.)]   # (played at, recorded frame)
TOUCH, REACH, END = .58, .52, 2.15                 # the toes are at the body; how far ahead of where the clip begins; its end
HIGH = [(0, .07), (.35, .12), (.46, .15), (.56, .09), (.75, .13), (1.05, .29), (1.25, .29), (1.6, .20), (1.85, .11), (2.15, .07)]   # the ankle
WALK = "cmu_39_01", 9, 40


def spear_arms(m, R, hold, frame=0):
    top = m.i["Spine2"]
    for S in ("Left", "Right"):
        for k in m.kids[m.i[S + "Shoulder"]]: R[k] = R[top] @ hold.R[frame][top].T @ hold.R[frame][k]


def build(hands="ExecSpearHeld"):
    """`hands`: the clip whose first moment says how they hold what they have."""
    m, hold = Man(SOURCE), Man(hands); P, Rs = [], []; flat = m.R[0]
    for f in range(int(round(END * FPS)) + 1):
        t = f / FPS; R, hip = m.at(curve(PACE, t) / FPS); X = m.fk(R, hip); foot = X[m.i["RightFoot"]].copy(); low = float(ease(.3, .5, t) * (1 - ease(1.5, 1.85, t)))
        ahead = -foot[1]; foot[1] = -(ahead if ahead < .25 else .25 + (ahead - .25) * .66); foot[2] = curve(HIGH, t)
        for b in ("RightFoot", "RightToeBase"):   # the toes point ahead, up only a little
            k = m.i[b]; R[k] = lerp1(R[k], about((0, 0, 1), 35) @ flat[k], .75 * low)
        m.limb(R, X, ("RightUpLeg", "RightLeg", "RightFoot"), foot); spear_arms(m, R, hold); Rs.append(R); P.append(m.fk(R, hip))
    return m, np.array(P), np.array(Rs)


def lerp1(a, b, w):
    from roll import lerp
    return lerp(a[None], b[None], w)[0]


def walk():
    name, a, b = WALK; m, hold = Man(name), Man("ExecSpearHeld"); P, Rs = [], []; n = b - a; step = (m.P[b, 0] - m.P[a, 0]) * [1, 1, 0]
    for f in range(n + 1):
        w = max(0., (f - n + 8) / 8.); R = np.array([ortho(x * (1 - w) + y * w) for x, y in zip(m.R[a + f], m.R[max(0, a + f - n)])]); hip = m.P[a + f, m.i["Hips"]] - step * f / n - m.P[a, m.i["Hips"]] * [1, 1, 0]
        spear_arms(m, R, hold); Rs.append(R); P.append(m.fk(R, hip))
    keep(m, np.array(P), np.array(Rs), "SpearWalk"); return np.linalg.norm(step) * FPS / n * 1.2


if __name__ == "__main__":
    m, P, R = build(); keep(m, P, R, NAME); print("walk %.2f m/s of a 1.80 m man" % walk())
    if "--write" in sys.argv: write(P, m, CLIP, NAME, TOUCH, f"tools/executions/shove.py: the whole {SOURCE} recording, its foot low.")
    print(hardest(m, P)); print(knees(m, P))
    for t in (.4, .5, .58, .7, .9, 1.05, 1.3): X = P[int(t * FPS)]; print(t, "ankle", np.round(X[m.i["RightFoot"]] * 1.2, 2), "toes", np.round(X[m.i["RightToeBase"]] * 1.2, 2))
