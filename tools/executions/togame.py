"""The finished clips of the long executions, made ready for the game: one command after a clip has been changed or swapped.

    python3 tools/executions/togame.py [NAME ...]     all of them without names: slash2 axe2 blunt2 slash1 axe1 blunt1 fists spear

For each it writes clips/ExecAct<Name>.npz and clips/ExecAct<Name>Victim.npz (each about its own hips, facing the way the game turns them; tofbx.py makes the .fbx),
their rows in MotionClips.json, and the move in ExecutionMoves.json: where the killer stands, measured on the two drawn bodies as play.py fits them, what
happens when, what each hand holds, and where the weapon passes. Nothing of it is typed in by hand but the table below."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import play
from scene import *
import bodies, acts, drive, kneel, shove
from man import Man, keep, write, about

RULES = REPO + "/data/defs/Rules/ExecutionMoves.json"
ROOT = 1.1633 / 1.2132      # how far the game takes a body along its path, to how far the clip goes on the drawn one
G = acts.GRAB
B1, BF = kneel.ACTS["blunt1"]["blows"], kneel.ACTS["fists"]["blows"]
b = lambda at, cue, **more: dict(at=round(float(at), 3), cue=cue, **more)
hold = lambda hand, on, a, z: dict(hand=hand, on=on, **{"from": round(a, 3), "to": round(z, 3)})


def swings(blows, cue, last): return [x for i, t in enumerate(blows) for x in (b(t - .24, "swing"), b(t, cue) if i < len(blows) - 1 else b(t, last, kill=True, **({"sever": True} if last == "sever" else {})))]


# Which clips, how the killer faces (degrees to the left of the way the victim's head points), what happens, what the hands hold, what the weapon meets.
MOVES = dict(
    slash2=dict(name="Slash2", face=90., push="Two", aim="Neck", held=[hold("l", "Nape", G, 2.15)],
                beats=lambda hit: [b(G, "grab"), b(1.35, "haul"), b(1.7, "beg"), b(hit - .30, "swing"), b(hit, "sever", kill=True, sever=True), b(hit + .8, "fall")]),
    axe2=dict(name="Axe2", face=90., push="Two", aim="Neck", held=[hold("l", "Nape", G, 2.15)],
              beats=lambda hit: [b(G, "grab"), b(1.35, "haul"), b(1.7, "beg"), b(hit - .30, "swing"), b(hit, "sever", kill=True, sever=True), b(hit + .8, "fall")]),
    blunt2=dict(name="Blunt2", face=-90., back=1.75, aim="Face", held=[hold("l", "Shoulder", G, 1.55)],
                beats=lambda hit: [b(G, "grab"), b(1.35, "haul"), b(1.7, "beg"), b(hit - .30, "swing"), b(hit, "crush", kill=True)]),
    slash1=dict(name="Slash1", face=0., push="One", aim="Throat", held=[hold("l", "Hair", 1.35, 4.75)], head=(4.75, 6.70), during=(2.35, 4.75),
                beats=lambda hit: [b(1.25, "kneel"), b(1.4, "grab"), b(1.6, "beg"), b(2.55, "cut", pierce=True), b(2.75, "saw"), b(3.2, "saw"), b(3.65, "saw"), b(4.1, "saw"), b(hit, "sever", kill=True, sever=True), b(6.70, "toss")]),
    axe1=dict(name="Axe1", face=0., push="One", aim="Neck", held=[],
              beats=lambda hit: [b(.72, "kneel"), b(.95, "beg")] + swings(kneel.ACTS["axe1"]["blows"], "chop", "sever")),
    blunt1=dict(name="Blunt1", face=0., push="One", aim="HeadSide", held=[hold("l", "Back", 1.05, 6.15)],
                beats=lambda hit: [b(1.0, "kneel"), b(1.2, "beg")] + swings(B1, "bash", "crush")),
    fists=dict(name="Fists", face=90., back=2.2, aim="Face", held=[hold("l", "UpperArm", .85, 1.1), hold("l", "Chest", 2.6, 6.35)],
               beats=lambda hit: [b(.8, "kneel"), b(.86, "grab"), b(1.5, "haul"), b(1.9, "beg")] + swings(BF, "punch", "crush")),
    spear=dict(name="Spear", face=0., push="Spear", aim="Ribs", late=.5, held=[], during=(drive.SET, drive.FREE),
               beats=lambda hit: [b(.72, "kneel"), b(1.45, "strain"), b(1.7, "beg"), b(2.85, "strain"), b(hit, "stab", pierce=True), b(hit + .75, "drive"), b(5.6, "weaken"), b(drive.OUT, "pull"), b(drive.FREE, "out", kill=True)]))
PUSHES = dict(Spear="ExecSpearHeld", Two="Exec_slash2", One="Exec_slash1")      # whose hands: the push itself is one for all (shove.py)


def own(m, turn, n=None):
    """The clip about its own hips, and turned so that it faces the way the game has whoever plays it."""
    q = about((0, 0, 1), turn); m.R = np.array([[q @ r for r in f] for f in m.R[:n]]); at = m.P[0, m.i["Hips"]] * [1, 1, 0]; m.P = (m.P[:n] - at) @ q.T; return m


def ground(v): return [round(float(v[0]), 3) + 0., round(float(-v[1]), 3) + 0.]      # ahead, right of the one who lies there


def made(n):
    a = MOVES[n]; name = "ExecAct" + a["name"]; A = play.act(n, "man", "man"); hips = lambda X: X[I["pelvis"]]
    kc, vc = ("ExecSpearHeld", "ExecSpearHeldVictim") if n == "spear" else ("Exec_" + n, "Exec_" + n + "Victim")
    K = own(Man(kc), 0. if n == "spear" else -90. - a["face"]); V = own(Man(vc), 0. if n == "spear" else -90.); hit = round(float(A.hit), 3); beats = a["beats"](hit); over = next(x["at"] for x in beats if x.get("kill"))
    keep(K, K.P, K.R, name); keep(V, V.P, V.R, name + "Victim"); P, Q = K.P, V.P
    write(P, K, "Motion_" + name, name, hit, "tools/executions/togame.py: " + kc); write(Q, V, "Motion_" + name + "Victim", name + "Victim", over, "tools/executions/togame.py: " + vc, True)
    # Where they stand to each other as the weapon lands, and from there back to the beginning on the paths the game takes them.
    late = a.get("late", 0.); q = about((0, 0, 1), a["face"] + 90.); r = about((0, 0, 1), 90.); path = lambda m, t: (m.P[min(len(m.P) - 1, int(round(max(0., t) * 30))), m.i["Hips"]] - m.P[0, m.i["Hips"]]) * 1.1633 * [1, 1, 0]
    t = hit - 1 / FPS; X, Y = A.killer(t)[1], A.lies(t)[1]; stand = hips(X) - hips(Y) - q @ path(K, t) + r @ path(V, t - late)
    p, w = A.weapon(hit) if hasattr(A, "weapon") else play.grip(A.killer(hit)[1]); spot = A.point(hit) if hasattr(A, "point") else p + w * A.a["reach"]; long = spot - p; body = hips(Y) - r @ path(V, t - late)
    room, L = set(), np.linspace(.3, 1., 5) * play.WEAPON.get(n, (0, 1.0))[1]
    for x in [x for x in beats if x["cue"] in ("sever", "chop", "bash", "crush")] if L[-1] else []:
        for t in np.arange(x["at"] - .3, x["at"] + .25, 1 / 15):
            u, v = play.grip(A.killer(t)[1])
            for d in L:
                z = u + v * d - body
                if z[2] < 2.: room.add((round(z[0] * 4) / 4, round(-z[1] * 4) / 4))
    m = dict(name=a["name"], clip="Motion_" + name, victim="Motion_" + name + "Victim", victimFrom=late, end=round((len(P) - 1) / 30 - .02, 3), stand=ground(stand), spot=ground(spot - body), weapon=ground(long), turn=0. - a["face"])
    m |= dict(push="Motion_Exec_Push" + a["push"]) if "push" in a else dict(joinBack=a["back"]); m |= dict(aim=a["aim"], reach=round(float(np.linalg.norm(long)), 3), beats=beats, held=a["held"], room=[c for z in sorted(room) for c in z])
    if "head" in a: m["head"] = list(a["head"])
    if "during" in a: m["during"] = list(a["during"])
    # On two bodies of other sizes: how far the game's place is from the one play.py finds.
    off = []
    for k, v in (("slight", "huge"), ("huge", "slight")):
        C = play.act(n, k, v); f = lambda i: m["spot"][i] * C.size[1] - m["weapon"][i] - (m["spot"][i] - m["weapon"][i] - m["stand"][i]) * C.size[0]; t = hit - 1 / FPS
        real = hips(C.killer(t)[1]) - hips(C.lies(t)[1]) - q @ path(K, t) * C.size[0] + r @ path(V, t - late) * C.size[1]; off.append(np.linalg.norm(np.array([f(0), f(1)]) - ground(real)))
    print("%-7s stands %.2f ahead, %.2f right, on other sizes %.0f and %.0f cm from play.py's place; %d places for the weapon" % (n, *m["stand"], *(100 * np.array(off)), len(room)), flush=True); return m


def pushes():
    """The push with each kind of hands, and where it is given from (scene.py's staging)."""
    for n, hands in PUSHES.items():
        m, P, R = shove.build(hands); keep(m, P, R, "ExecPush" + n); write(P, m, "Motion_Exec_Push" + n, "ExecPush" + n, shove.TOUCH, f"tools/executions/shove.py: the whole {shove.SOURCE} recording, its foot low.")
    s = Scene("man", "man", "back"); t = (s.t_shove - 1) / 30 - s.t0; X, Y = s.killer(t)[1], s.lies(s.rollat)[1]; Z = s.lies(-.05)[1]; ahead = unit((Z[I["head"]] - Z[I["pelvis"]]) * [1, 1, 0]); left = np.array([-ahead[1], ahead[0], 0]); see = lambda v: np.array([v @ ahead, v @ left])
    w = np.array([s.w[0], -s.w[1], 0]); d = X[I["pelvis"]] - Y[I["pelvis"]]; toe = d + w * shove.REACH * 1.2; return dict(victim="Motion_Exec_RollBack", victimFrom=round(float(s.rollat - t), 3), end=shove.END - .03, stand=ground(see(d)), spot=ground(see(toe)), weapon=[0., 0.],
        turn=round(-float(np.degrees(np.arctan2(*see(w)[::-1]))), 1), beats=[b(shove.TOUCH, "shove"), b(1.45, "haul")])


if __name__ == "__main__":
    want = sys.argv[1:] or list(MOVES); d = json.load(open(RULES))[0]; old = {m["name"]: m for m in d["moves"]}
    if "turn" not in d or not sys.argv[1:]: d["turn"] = pushes()
    for n in want: old[MOVES[n]["name"]] = made(n)
    d = dict(defName="ExecutionMoves", source="ours", note="Written by tools/executions/togame.py from the clips: don't change it by hand. Fields: Executions.h (sim) and ExecutionFit.h (what hands hold and the weapon meets).", turn=d["turn"], moves=[old[a["name"]] for a in MOVES.values() if a["name"] in old])
    line = lambda x: json.dumps(x, ensure_ascii=False); open(RULES, "w").write('[\n {"defName": "ExecutionMoves", "source": "ours", "note": %s,\n  "turn": %s,\n  "moves": [\n   %s]}\n]\n' % (line(d["note"]), line(d["turn"]), ",\n   ".join(line(m) for m in d["moves"]))); json.load(open(RULES))
