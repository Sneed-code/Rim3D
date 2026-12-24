"""The ten executions (docs/design/executions.md): five kinds of weapon, quick and long. Each function gives killer, victim and what
happens when. The pair's frame: the victim's hips at the origin when it lies face down, its head to +x; metres on the clips' skeleton
(1.5 m tall; the game scales by each body). Weapon lengths are the middle ones of their kind on that skeleton."""
from actor import *

LEN = {"Slash": .60, "TwoSlash": .92, "Blunt": .50, "TwoBlunt": .64, "Spear": .92, "Axe": .50, "TwoAxe": .64, "Fist": 0., "Pistol": .16, "Gun": .42}  # fist to point, or to the middle of the head
BACK = {"Slash": .08, "TwoSlash": .16, "Blunt": .08, "TwoBlunt": .42, "Spear": .75, "Axe": .08, "TwoAxe": .42, "Fist": 0., "Pistol": .0, "Gun": .28}


def victim(segs=None, root=None, **k):
    """Face down, stirring."""
    v = Actor(segs or [(0, "cmu_140_01", 0., .45, .3)], root or [(0, (0, 0, 90))], lying=True); v.seed = 4
    for n, x in k.items(): setattr(v, n, x)
    return v


def at(v, t, n, off=(0, 0, 0)): return v.X[int(round(t * FPS))][J[n]] + np.asarray(off, float)


def tipped(p, way, long): """The grip, for a weapon whose point (or head) is at p."""; way = unit(np.asarray(way, float)); return (*(np.asarray(p, float) - way * long), *way)


LIMP = ("cmu_140_01", 0., 0.)



TWO, ONE, SPEAR = "GreatSwordGreatSwordIdle", "ProSwordAndShieldSwordAndShieldIdle", "SpearStabLow"
KNEEL = ("PairRescueCarry", 1.25)           # a step in and down on a knee; mirrored: the right one


def feet(k, left, right): k.feet = {"L": left, "R": right}


def stand(x, y, turn, z=.066): return (x, y, turn), z, 0


def killer(segs, root, kind):
    k = Actor(segs, root); k.grip = {"L": [(0, 1)] if kind.startswith(("Two", "Spear")) else [(0, .35)], "R": [(0, 1)]}
    k.two = [(0, 1)] if kind.startswith(("Two", "Spear")) else [(0, 0)]
    k.off = [(0, {"TwoSlash": -.12, "TwoBlunt": -.24, "Spear": .32}.get(kind, -.1))]; return k


def two_blunt_quick(name="TwoBluntQuick", kind="TwoBlunt", bone="Head", off=(.10, 0, .05), back=0., cue="crush"):
    """A big swing over the head, down on the back of the skull (or, with an axe, the neck)."""
    T, hit, L = 2.2, .9, LEN[kind]
    v = victim([(0, "cmu_140_01", .2, .6, .3), (hit + .02, *LIMP, .25)], fear=[(0, 1), (hit, 1), (hit + .1, 0)], jolts=[(hit, 16, .5)]).run(T)
    skull = at(v, hit - .03, bone, off)
    k = killer([(0, TWO, 0, 1, .2), (.05, "HammerSledgeSlam", .12, 1., .25), (1.55, TWO, 1.5, .5, .5)], [(0, (1.02, .74, -18)), (.4, (.98, .70, -20)), (hit, (.96, .68, -20)), (T, (.98, .72, -18))], "TwoBlunt")
    k.root = [(t, (x - back, y, w)) for t, (x, y, w) in k.root]
    feet(k, [(-1, -.5, *stand(.80, .62, -25)), (.40, .68, *stand(.74, .46, -25)), (1.5, 1.85, *stand(.82, .62, -20))], [(-1, -.5, *stand(1.10, .80, -45)), (.12, .36, *stand(1.14, .86, -50))])
    k.feet = {q: [(a, b, (p[0] - back, *p[1:]), *r) for a, b, p, *r in f] for q, f in k.feet.items()}
    down = k_way(k, hit, (0, -.93, -.45))
    k.blade = [(0, (*k_at(k, 0, (.02, -.34, .82)), *k_way(k, 0, (.1, -.75, .6)))), (.30, (*k_at(k, .3, (-.16, -.12, 1.25)), *k_way(k, .3, (-.25, .1, 1)))),
               (.58, (*k_at(k, .58, (-.03, .02, 1.56)), *k_way(k, .58, (-.05, .75, .55)))), (.77, (*k_at(k, .77, (0, -.30, 1.42)), *k_way(k, .77, (0, -.55, .85)))),
               (hit, tipped(skull, down, L)), (hit + .14, tipped(skull - [0, 0, .05], down, L)), (1.3, tipped(skull - [0, 0, .045], down, L)),
               (1.65, (*k_at(k, T, (-.02, -.44, .84)), *k_way(k, T, (0, -.9, .1)))), (T, (*k_at(k, T, (.02, -.34, .82)), *k_way(k, T, (.1, -.75, .6))))]
    k.look = [(0, (*skull, .8)), (1.4, (*skull, .8)), (T, (*skull, .4))]
    return pack(name, k.run(T), v, kind, T, [(hit, cue)])


def two_blunt_long():
    """Heaved over onto its back by the shoulder, on the spot; it holds its hands before its face; the hammer comes down through them."""
    T, hit, L = 6.0, 4.35, LEN["TwoBlunt"]; over = {"spin": 180, "face": .3}
    v = victim([(0, "cmu_140_01", .2, .6, .3), (.75, "cmu_140_08", .2, .35, .75, over), (hit + .02, "cmu_140_08", .1, 0, .3, over)], [(0, (0, 0, 90)), (.8, (0, 0, 90)), (1.5, (0, -.05, 90))],
               fear=[(0, 1), (1.5, 1.6), (hit, 1.6), (hit + .1, 0)], jolts=[(hit, -14, .5), (1.45, 5, .3)], roll=[(.75, 0), (1.1, -95), (1.45, -180)])
    v.run(T); face = at(v, hit - .1, "Head", (.05, 0, .10))
    shield = face + np.array([-.06, 0, .13])
    v.hand = {"R": [(1.6, (*(shield + [0, .06, -.05]), 0)), (2.1, (*(shield + [0, .06, 0]), 1)), (hit - .02, (*(shield + [0, .05, .02]), 1)), (hit + .05, (*(shield + [-.02, .1, -.1]), .7)), (hit + .35, (*(shield + [-.1, .2, -.2]), 0))],
              "L": [(1.6, (*(shield + [0, -.06, -.05]), 0)), (2.0, (*(shield + [.02, -.05, .02]), 1)), (hit - .02, (*(shield + [.01, -.05, .03]), 1)), (hit + .05, (*(shield + [-.02, -.1, -.1]), .7)), (hit + .4, (*(shield + [-.1, -.2, -.2]), 0))]}
    v.elbow = {"R": (-.6, .7, .2), "L": (-.6, -.7, .2)}; v.run(T)
    k = killer([(0, TWO, 0, 1, .2), (.1, "cmu_81_07", .7, .9, .4, {"face": 0}), (1.5, TWO, .3, 1, .6), (hit - .86, "HammerSledgeSlam", .12, 1., .3), (hit + .75, TWO, 1.5, .5, .6)],
               [(0, (.42, .62, 0)), (.6, (.40, .50, 0)), (1.3, (.42, .46, 0)), (2.3, (.98, .74, -18)), (hit - .4, (.98, .70, -20)), (hit, (.96, .68, -20)), (T, (.98, .72, -18))], "TwoBlunt")
    feet(k, [(-1, -.5, *stand(.55, .58, 5)), (.15, .5, *stand(.54, .42, 0)), (1.5, 1.85, *stand(.74, .58, -5)), (2.1, 2.4, *stand(.80, .62, -25)), (hit - .5, hit - .22, *stand(.74, .46, -25)), (hit + .7, hit + 1.05, *stand(.82, .62, -20))],
         [(-1, -.5, *stand(.28, .72, -20)), (.35, .65, *stand(.25, .55, -15)), (1.7, 2.1, *stand(1.02, .80, -30)), (hit - .75, hit - .5, *stand(1.14, .86, -50))])
    down = k_way(k, hit, (0, -.93, -.45)); sh = [(q / 30, v.X[q][J["LeftArm"]]) for q in range(0, int(T * 30))]; rest = (*k_at(k, 1, (-.36, .06, .44)), *k_way(k, 1, (-.35, .9, .22)))
    k.hand = {"L": heave(v) + [(1.6, (*k_at(k, 1.4, (.12, -.3, .7)), 0))]}
    k.two = [(0, 1), (.15, 0), (1.7, 0), (2.1, 1)]; k.grip["L"] = [(0, 1), (.2, .2), (.6, .8), (1.25, .8), (1.5, .2), (2.0, 1)]
    k.spine = [(0, (0, 0, 0)), (.6, (18, 0, 0)), (1.0, (6, 0, 0)), (1.5, (0, 0, 0))]
    k.blade = [(0, (*k_at(k, 0, (.02, -.34, .82)), *k_way(k, 0, (.1, -.75, .6)))), (.5, rest), (1.4, rest), (2.3, (*k_at(k, 2.3, (.0, -.42, .82)), *k_way(k, 2.3, (.55, -.72, .5)))), (hit - 1.1, (*k_at(k, 3, (-.02, -.33, .84)), *k_way(k, 3, (.5, -.66, .65)))),
               (hit - .60, (*k_at(k, hit - .6, (-.16, -.12, 1.25)), *k_way(k, hit - .6, (-.25, .1, 1)))), (hit - .32, (*k_at(k, hit - .3, (-.03, .02, 1.56)), *k_way(k, hit - .3, (-.05, .75, .55)))), (hit - .13, (*k_at(k, hit, (0, -.30, 1.42)), *k_way(k, hit, (0, -.55, .85)))),
               (hit, tipped(face, down, L)), (hit + .14, tipped(face - [0, 0, .08], down, L)), (hit + .5, tipped(face - [0, 0, .07], down, L)), (hit + .85, (*k_at(k, T, (-.02, -.44, .84)), *k_way(k, T, (.5, -.8, .15)))), (T, (*k_at(k, T, (.02, -.34, .82)), *k_way(k, T, (.5, -.7, .55))))]
    k.look = [(0, (*at(v, .5, "Spine2"), .8)), (1.6, (*at(v, 1.6, "Head"), .8)), (T - .8, (*face, .8)), (T, (*face, .4))]
    return pack("TwoBluntLong", k.run(T), v, "TwoBlunt", T, [(.8, "heave"), (1.45, "thud"), (hit, "crush")])


def kneel_in(kind, T, up, cut):
    """The way in of both one-hand blade moves: down on the back with the right knee, the head pulled up by the hair."""
    root = [(0, (-.10, .74, 28)), (.75, (.13, .22, 50)), (up, (.13, .22, 50)), (up + .75, (.02, .50, 42)), (T, (-.02, .60, 34))]
    k = killer([(0, ONE, 0, 1, .2), (.08, KNEEL[0], KNEEL[1], 1.1, .3, {"mirror": True, "face": 1.2}), (.95, "LiftWounded", .2, .25, .4, {"mirror": True, "face": 0.}), (up, "StandFromKneel", 1.0, 1.1, .35, {"mirror": True, "face": 0.}), (up + .7, ONE, .5, .5, .6)], root, kind)
    k.hip = [(.2, (0, 0, 0)), (.55, (0, 0, .09)), (.85, (0, 0, .06)), (up, (0, 0, .06)), (up + .7, (0, 0, 0))]
    feet(k, [(-1, -.5, *stand(.02, .66, 50)), (.30, .66, *stand(.30, .37, 40)), (up + .55, up + .9, *stand(.14, .62, 60))],
         [(-1, -.5, *stand(-.18, .78, 10)), (.05, .30, *stand(-.13, .52, 40)), (.42, .74, (-.07, .24, 50), .085, 62), (up + .15, up + .5, *stand(-.12, .52, 20))])
    return k


def slash_quick():
    """Down on its back with a knee, the head pulled up by the hair, one draw across the throat."""
    T, cut, L = 3.0, 1.42, LEN["Slash"]; up = 1.75
    v = victim([(0, "cmu_140_01", .1, .7, .3), (cut + .55, *LIMP, .6)], fear=[(0, 1), (cut, 1.8), (cut + .5, .5), (cut + .9, 0)], jolts=[(.74, 7, .35), (cut + .05, 7, .5)])
    v.head = [(.7, (.62, 0, .16, 0)), (1.12, (.50, .02, .50, 1)), (cut + .1, (.49, .02, .51, 1)), (cut + .35, (.56, .02, .36, .7)), (cut + .75, (.63, .02, .14, 0))]
    v.hand = {"L": [(0, (.80, .16, .03, 1)), (.9, (.78, .16, .04, 1)), (1.2, (.66, .22, .05, 1)), (cut + .5, (.70, .22, .04, .6)), (cut + .9, (.7, .2, .03, 0))], "R": [(0, (.76, -.22, .03, 1)), (1.0, (.74, -.26, .04, 1)), (1.3, (.60, -.30, .05, 1)), (cut + .6, (.62, -.3, .04, .5)), (cut + 1, (.6, -.3, .03, 0))]}
    v.run(T); k = kneel_in("Slash", T, up, cut); throat = at(v, cut, "Neck", (.055, 0, .02))
    k.hand = {"L": [(.35, (*at(v, .5, "Head", (.05, .02, .14)), 0)), (.72, (*at(v, .72, "Head", (.03, .02, .09)), 1))] + [(q, (*at(v, q, "Head", (.03, .02, .09)), 1)) for q in np.arange(.8, cut + .36, .08)] + [(cut + .6, (*at(v, cut + .3, "Head", (0, .1, .16)), 0))]}
    k.grip["L"] = [(0, .35), (.5, .1), (.75, .85), (cut + .3, .85), (cut + .45, .1), (T, .35)]
    way = unit(np.array([.25, 1., .12])); side = np.array([0, 0, 0.])
    k.blade = [(0, (*k_at(k, 0, (-.25, -.12, .8)), *k_way(k, 0, (0, -.8, .4)))), (.9, (*(throat + [-.04, -.40, .10]), .35, .9, .1)), (cut - .12, (*(throat - way * .20 + [.03, 0, -.02]), *way)), (cut, (*(throat - way * .26), *way)),
               (cut + .2, (*(throat - unit([.1, 1, .3]) * .40 + [0, 0, .03]), .1, 1, .3)), (up + .25, (*k_at(k, up + .2, (-.34, -.16, .55)), *k_way(k, up, (.1, -.9, -.2)))), (T, (*k_at(k, T, (-.25, -.12, .8)), *k_way(k, T, (0, -.8, .4))))]
    k.look = [(0, (.6, 0, .2, .7)), (T - .6, (.6, 0, .2, .7)), (T, (.6, 0, .2, .3))]
    k.spine = [(.5, (0, 0, 0)), (.95, (15, 0, 0)), (up, (14, 0, 0)), (up + .7, (0, 0, 0))]
    return pack("SlashQuick", k.run(T), v, "Slash", T, [(.72, "knee"), (cut, "throat")])


def slash_long():
    """The same grip; the blade goes to and fro until the head comes away; it is held up, looked at and thrown."""
    T, cut, off, L = 8.0, 1.5, 3.55, LEN["Slash"]; up = 3.8; toss = 6.45
    v = victim([(0, "cmu_140_01", .1, .7, .3), (2.3, *LIMP, .8)], fear=[(0, 1.2), (cut, 2.2), (2.2, 1.2), (2.7, 0)], jolts=[(.74, 7, .35), (cut + .05, 8, .45), (cut + .6, 6, .4)])
    v.head = [(.7, (.62, 0, .16, 0)), (1.15, (.50, .02, .50, 1)), (off, (.49, .02, .50, 1)), (off + .02, (.5, .02, .48, 1)), (off + .4, (.62, .01, .15, 0))]
    v.hand = {"L": [(0, (.80, .16, .03, 1)), (1.1, (.72, .2, .05, 1)), (1.45, (.60, .13, .42, 1)), (2.1, (.60, .14, .40, 1)), (2.7, (.80, .24, .03, 1)), (3.3, (.82, .26, .03, 1))], "R": [(0, (.76, -.22, .03, 1)), (1.0, (.74, -.26, .04, 1)), (1.6, (.62, -.27, .05, 1)), (2.0, (.72, -.22, .05, 1)), (2.7, (.62, -.3, .04, .5)), (3, (.6, -.3, .03, 0))]}
    v.run(T); k = kneel_in("Slash", T, up, cut); throat = at(v, cut, "Neck", (.055, 0, .02)); nape = at(v, off, "Neck", (-.02, 0, .10))
    hold = lambda q: at(v, q, "Head", (.03, .02, .09)); lift = lambda q, p: k_at(k, q, p)
    k.hand = {"L": [(.35, (*at(v, .5, "Head", (.05, .02, .14)), 0)), (.72, (*hold(.72), 1))] + [(q, (*hold(q), 1)) for q in np.arange(.8, off - .02, .1)] + [(off + .25, (*(hold(off - .05) + [.03, .03, .10]), 1)), (up + .55, (*lift(up + .5, (.22, -.25, .72)), 1)), (up + 1.0, (*lift(up + 1, (.10, -.40, 1.24)), 1)), (toss - .75, (*lift(toss - .7, (.08, -.40, 1.25)), 1)),
                    (toss - .22, (*lift(toss, (.30, .24, .78)), 1)), (toss, (*lift(toss, (.26, -.26, .86)), 1)), (toss + .2, (*lift(toss, (.18, -.44, 1.15)), 1)), (toss + .8, (*lift(T, (.25, -.2, .8)), 0))]}
    k.grip["L"] = [(0, .35), (.5, .1), (.75, .85), (toss - .02, .85), (toss + .06, .1), (T, .35)]; k.elbow = {}
    way = unit(np.array([.25, 1., .12])); K = [(0, (*k_at(k, 0, (-.25, -.12, .8)), *k_way(k, 0, (0, -.8, .4)))), (.9, (*(throat + [-.04, -.40, .10]), .35, .9, .1)), (cut - .12, (*(throat - way * .20 + [.03, 0, -.02]), *way))]
    n = 9
    for i in range(n):  # to and fro, a little deeper each time
        u = i / (n - 1); q = cut + (off - cut) * (u ** .92); p = throat * (1 - u) + nape * u; K.append((q, (*(p - way * (.44 if i % 2 == 0 else .22)), *way)))
    k.blade = K + [(off + .35, (*k_at(k, off, (-.30, -.24, .50)), *k_way(k, off, (.3, -.9, -.1)))), (up + .8, (*k_at(k, up + .8, (-.27, -.05, .66)), *k_way(k, up + .8, (.05, -.75, -.6)))), (toss + .3, (*k_at(k, toss, (-.28, -.05, .68)), *k_way(k, toss, (.05, -.8, -.5)))), (T, (*k_at(k, T, (-.25, -.12, .8)), *k_way(k, T, (0, -.8, .4))))]
    f = lift(up + 1, (.10, -.40, 1.16)); far = lift(toss, (.1, -2.2, .4))
    k.look = [(0, (.6, 0, .2, .7)), (off, (.55, 0, .3, .8)), (up + .9, (*f, .9)), (toss - .5, (*f, .9)), (toss + .15, (*far, .8)), (T, (*far, .2))]
    k.spine = [(.5, (0, 0, 0)), (.95, (15, 0, 0)), (up, (14, 0, 0)), (up + .7, (0, 0, 0)), (toss - .5, (-2, 0, 0)), (toss - .2, (2, 26, 0)), (toss + .15, (10, -20, 0)), (T, (0, 0, 0))]
    return pack("SlashLong", k.run(T), v, "Slash", T, [(.72, "knee"), (cut, "throat"), (cut + .8, "saw"), (cut + 1.4, "saw"), (off, "sever"), (toss, "toss")])


def two_slash_quick():
    """The sword turned over in the hands and rammed down through the back."""
    T, hit, L = 2.6, .95, LEN["TwoSlash"]; out = 1.45
    v = victim([(0, "cmu_140_01", .2, .6, .3), (hit + .5, *LIMP, .7)], fear=[(0, 1), (hit, 1.4), (hit + .5, .4), (hit + .8, 0)], jolts=[(hit, 20, .45)]).run(T)
    back = at(v, hit - .05, "Spine2", (-.03, 0, .10)); down = unit(np.array([.05, -.16, -1.]))
    k = killer([(0, TWO, 0, 1, .2), (.1, "cmu_79_04", 1.5, 1.15, .35, {"face": 1.}), (hit + .1, "cmu_79_04", 2.55, .25, .2, {"face": 1.}), (out, "cmu_79_04", 3.1, 1., .3, {"face": 1.}), (out + .45, TWO, .8, .5, .55)],
               [(0, (.12, .62, 10)), (.55, (.16, .42, 8)), (out, (.16, .42, 8)), (T, (.10, .58, 10))], "TwoSlash")
    feet(k, [(-1, -.5, *stand(.24, .56, 15)), (.12, .42, *stand(.29, .34, 10)), (out + .3, out + .65, *stand(.26, .52, 15))], [(-1, -.5, *stand(-.04, .72, -25)), (.38, .66, *stand(.02, .44, -15)), (out + .6, out + .95, *stand(-.05, .68, -25))])
    h = lambda q, w: k_way(k, q, w); p = lambda q, w: k_at(k, q, w); g = (*(-down),)
    k.blade = [(0, (*p(0, (.02, -.34, .82)), *h(0, (.1, -.75, .6)), *h(0, (.1, -.75, .6)))), (.30, (*p(.3, (-.02, -.28, 1.12)), *h(.3, (.75, -.55, .35)), *h(.3, (-.1, -.3, 1)))), (.48, (*p(.48, (0, -.28, 1.28)), *h(.48, (.35, -.45, -.8)), *h(.48, (-.05, -.1, 1)))),
               (.72, (*(back - down * (L + .16)), *down, *g)), (hit - .06, (*(back - down * (L + .10)), *down, *g)), (hit + .05, (*(back - down * (L - .20)), *down, *g)), (hit + .3, (*(back - down * (L - .22)), *unit(down + [.05, 0, 0]), *g)), (out - .08, (*(back - down * (L - .21)), *down, *g)),
               (out + .22, (*(back - down * (L + .10)), *down, *g)), (out + .45, (*p(out + .4, (0, -.30, 1.05)), *h(out, (.6, -.75, -.1)), *h(out, (-.1, -.4, .9)))), (T, (*p(T, (.02, -.34, .82)), *h(T, (.1, -.75, .6)), *h(T, (.1, -.75, .6))))]
    k.look = [(0, (*back, .8)), (T - .6, (*back, .8)), (T, (*back, .4))]
    return pack("TwoSlashQuick", k.run(T), v, "TwoSlash", T, [(hit, "stab"), (out, "pull")])


def two_slash_long(chop=False):
    """Hauled up onto its knees by the collar; a step back; one level swing takes the head."""
    T, hit, L = 7.0, 4.45, LEN["TwoAxe" if chop else "TwoSlash"]
    knees = {"lying": False, "face": 0.}
    v = victim([(0, "cmu_140_01", .1, .7, .3), (.65, "cmu_139_16", 1.35, 1.15, .3), (1.25, "FieldButcher", .2, .4, .6, knees), (hit + .55, "cmu_139_16", 2.15, -1.3, .45), (hit + 1.15, "cmu_90_16", 4.6, 0, .35)],
               [(0, (0, 0, 90)), (.65, (0, 0, 90)), (1.6, (-.30, 0, 90)), (hit + .5, (-.30, 0, 90)), (hit + 1.2, (-.12, 0, 90))], fear=[(0, 1), (1.6, 1.8), (hit, 1.8), (hit + .04, 0)], jolts=[(1.62, 5, .3)])
    v.spine = [(1.2, (0, 0, 0)), (1.9, (-26, 0, 0)), (hit, (-22, 0, 0)), (hit + .6, (0, 0, 0))]
    v.hip = [(1.2, (0, 0, 0)), (1.7, (0, 0, .02)), (hit + .4, (0, 0, .02)), (hit + .9, (0, 0, 0))]
    v.run(T); ch = at(v, 3., "Spine2", (.24, 0, .06))
    v.hand = {"L": [(1.5, (*ch, 0)), (2.1, (*(ch + [0, .025, 0]), 1)), (3.0, (*(ch + [.03, .025, .05]), 1)), (hit, (*(ch + [0, .03, .02]), 1)), (hit + .25, (*(ch + [0, .1, -.2]), 0))], "R": [(1.5, (*ch, 0)), (2.1, (*(ch + [0, -.025, 0]), 1)), (3.0, (*(ch + [.03, -.025, .05]), 1)), (hit, (*(ch + [0, -.03, .02]), 1)), (hit + .25, (*(ch + [0, -.1, -.2]), 0))]}
    v.elbow = {"L": (0, .3, -.8), "R": (0, -.3, -.8)}; v.run(T); neck = at(v, hit - .03, "Neck", (0, 0, .02)); col = lambda q: at(v, q, "Neck", (-.05, .02, .07) if q < .9 else (-.06, .02, .025))
    k = killer([(0, TWO, 0, 1, .2), (.1, "cmu_81_07", .75, .7, .4, {"face": 0}), (.75, "cmu_81_07", 2.0, 1.1, .3, {"face": 0}), (1.7, TWO, .2, 1, .6), *([(hit - .86, "HammerSledgeSlam", .12, 1., .3), (hit + .75, TWO, 1.5, .5, .6)] if chop else [(hit - 1.0, "cmu_124_07", 1.85, 1.05, .6, {"face": 2., "turn": -78}), (hit + .9, TWO, .8, .5, .7)])],
               [(0, (.34, .62, 8)), (.6, (.30, .42, 5)), (1.6, (-.20, .50, -5)), (2.6, (-.34, .98, 4)), (hit, (-.30, .92, 4)), (T, (-.34, .98, 4))], "TwoSlash")
    feet(k, [(-1, -.5, *stand(.46, .56, 15)), (.15, .5, *stand(.44, .34, 5)), (.85, 1.15, *stand(.16, .44, 5)), (1.35, 1.65, *stand(-.07, .46, 0)), (2.05, 2.4, *stand(-.18, .88, 0)), (hit - .42, hit - .16, *stand(-.12, .78, 10))],
         [(-1, -.5, *stand(.20, .72, -25)), (.35, .65, *stand(.12, .50, -15)), (1.1, 1.4, *stand(-.28, .54, -20)), (1.75, 2.1, *stand(-.46, 1.06, -35))])
    rest = lambda q: (*k_at(k, q, (-.34, .10, .62)), *k_way(k, q, (-.35, .9, .22)))
    k.hand = {"L": [(.15, (*(col(.3) + [0, .02, .06]), 0)), (.58, (*col(.58), 1))] + [(q, (*col(q), 1)) for q in np.arange(.66, 1.72, .08)] + [(2.0, (*k_at(k, 2, (.12, -.3, .8)), 0))]}
    k.two = [(0, 1), (.15, 0), (2.1, 0), (2.5, 1)]; k.grip["L"] = [(0, 1), (.2, .2), (.6, .9), (1.7, .9), (1.85, .2), (2.4, 1)]
    k.spine = [(0, (0, 0, 0)), (.6, (16, 0, 0)), (1.6, (4, 0, 0)), (2.1, (0, 0, 0)), (hit - .5, (4, -28, 0)), (hit, (12, 6, 0)), (hit + .25, (8, 34, 0)), (T, (0, 0, 0))]
    hz = neck[2]; pt = lambda way, far, up=0: (*(neck - unit(np.array(way)) * far + [0, 0, up]), *unit(np.array(way)))
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a)
    k.blade = [(0, (*P(0, (.02, -.34, .82)), *W(0, (.1, -.75, .6)))), (.5, rest(.5)), (1.6, rest(1.6)), (2.5, (*P(2.5, (.0, -.28, .82)), *W(2.5, (.05, -.8, .55)))), (3.0, (*P(3, (.0, -.30, .84)), *W(3, (.05, -.85, .45)))),
               (hit - .72, (*P(hit, (-.26, -.02, 1.12)), *W(hit, (-.5, .45, .75)))), (hit - .28, (*P(hit, (-.30, .04, 1.10)), *W(hit, (-.62, .62, .5)))), (hit - .10, (*P(hit, (-.24, -.22, .98)), *W(hit, (-.9, -.35, .05)))), (hit, pt((.04, -1, -.10), .60)),
               (hit + .09, (*P(hit, (.24, -.24, .82)), *W(hit, (.9, -.45, -.05)))), (hit + .24, (*P(hit, (.30, -.02, .88)), *W(hit, (.75, .6, .2)))), (hit + .7, (*P(T, (.22, -.12, .84)), *W(T, (.5, -.2, .1)))), (T, (*P(T, (.02, -.34, .82)), *W(T, (.1, -.75, .6))))]
    if chop:  # over the head and down into the neck, from behind its left shoulder
        k.spine = k.spine[:4] + [(hit - .5, (-8, 0, 0)), (hit, (22, 0, 0)), (hit + .4, (20, 0, 0)), (T, (0, 0, 0))]
        c = unit(np.append((neck - P(hit, (0, -.10, 0)))[:2], 0) * 1. + [0, 0, -.12]); nk = neck + np.array([0, 0, .02])
        k.blade = k.blade[:5] + [(hit - .72, (*P(hit, (-.14, -.16, 1.24)), *W(hit, (-.2, .1, 1)))), (hit - .34, (*P(hit, (-.03, .02, 1.52)), *W(hit, (-.05, .75, .55)))), (hit - .13, (*P(hit, (0, -.24, 1.42)), *W(hit, (0, -.55, .85)))), (hit, tipped(nk, c, L)),
                   (hit + .10, tipped(nk + c * .06 - [0, 0, .22], unit(c - [0, 0, .5]), L)), (hit + .35, tipped(nk + c * .06 - [0, 0, .30], unit(c - [0, 0, .7]), L)), (hit + .9, (*P(T, (-.02, -.44, .84)), *W(T, (0, -.9, .1)))), (T, (*P(T, (.02, -.34, .82)), *W(T, (.1, -.75, .6))))]
    k.look = [(0, (*at(v, .5, "Neck"), .8)), (1.8, (*at(v, 1.8, "Head"), .8)), (hit, (*neck, .8)), (hit + 1, (.1, 0, .1, .7)), (T, (.1, 0, .1, .4))]
    return pack("TwoAxeLong" if chop else "TwoSlashLong", k.run(T), v, "TwoAxe" if chop else "TwoSlash", T, [(.6, "grab"), (1.6, "knees"), (hit, "sever"), (hit + 1.15, "thud")])


def blunt_quick():
    """One hard sweep into the side of the head."""
    T, hit, L = 2.0, .66, LEN["Blunt"]
    v = victim([(0, "cmu_140_01", .9, .5, .3), (hit + .1, *LIMP, .35)], fear=[(0, 1), (hit, 1.4), (hit + .06, 0)], jolts=[(hit, 6, .4)])
    v.head = [(0, (.66, 0, .28, 1)), (hit, (.65, .01, .30, 1)), (hit + .09, (.60, -.13, .20, 1)), (hit + .5, (.61, -.09, .13, .6)), (hit + .9, (.6, -.05, .12, .3))]; v.run(T); tem = at(v, hit - .03, "Head", (.03, .07, .05))
    k = killer([(0, ONE, 0, 1, .2), (.05, "OneHandHackLow", .12, 1., .25), (1.15, ONE, .5, .5, .6)], [(0, (1.14, .20, -88)), (.35, (1.10, .16, -84)), (hit, (1.03, .10, -80)), (1.1, (1.05, .12, -80)), (T, (1.12, .18, -86))], "Blunt")
    feet(k, [(-1, -.5, *stand(1.02, .08, -80)), (.22, .48, *stand(.98, -.10, -75)), (1.35, 1.65, *stand(1.03, .07, -80))], [(-1, -.5, *stand(1.26, .32, -110)), (.02, .2, *stand(1.30, .36, -115))])
    way = unit(np.array([-.72, -.62, -.12])); P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a)
    k.blade = [(0, (*P(0, (-.25, -.12, .8)), *W(0, (0, -.8, .4)))), (.34, (*P(.34, (-.42, .06, .95)), *W(.34, (-.55, .6, .5)))), (hit - .11, (*P(hit, (-.42, -.24, .50)), *W(hit, (-.9, -.25, -.05)))), (hit, tipped(tem, way, L)), (hit + .07, (*P(hit, (-.04, -.40, .36)), *W(hit, (.35, -.95, -.1)))),
               (hit + .25, (*P(hit, (.16, -.22, .55)), *W(hit, (.95, -.1, .2)))), (1.25, (*P(1.2, (-.05, -.28, .7)), *W(1.2, (.4, -.8, .2)))), (T, (*P(T, (-.25, -.12, .8)), *W(T, (0, -.8, .4))))]
    k.look = [(0, (*tem, .8)), (T - .6, (*tem, .8)), (T, (*tem, .4))]; k.hip = [(.25, (0, 0, 0)), (hit - .05, (.05, 0, -.10)), (hit + .15, (.05, 0, -.10)), (1.15, (0, 0, 0))]
    k.spine = [(.2, (0, -10, 0)), (hit - .05, (26, 4, 6)), (hit + .1, (24, 16, 0)), (1.0, (6, 14, 0)), (1.6, (0, 0, 0))]
    return pack("BluntQuick", k.run(T), v, "Blunt", T, [(hit, "crack")])


def blunt_long():
    """Down on the knees beside the head, a hand on the neck, blow after blow into the side of the skull."""
    T, L = 6.2, LEN["Blunt"]; blows = [1.55, 2.2, 2.75, 3.25, 3.95]; up = 4.4; last = blows[-1]
    v = victim([(0, "cmu_140_01", .1, .7, .3), (blows[1] + .05, *LIMP, .6)], fear=[(0, 1.2), (blows[0], 2), (blows[1], 1), (blows[2], 0)], jolts=[(blows[0], 9, .4), (blows[1], 6, .4), (blows[2], 3, .3), (blows[3], 3, .3), (last, 4, .3)])
    v.hand = {"R": [(0, (.76, -.18, .03, 1)), (1.0, (.80, -.08, .10, 1)), (1.4, (.74, -.12, .24, 1)), (blows[0] + .1, (.80, -.06, .10, 1)), (blows[1], (.82, .02, .05, 1)), (blows[2], (.82, .06, .03, .6)), (3.2, (.8, .06, .03, .4))], "L": [(0, (.78, .20, .03, 1)), (blows[1], (.74, .24, .03, 1)), (3, (.7, .25, .03, 0))]}
    v.run(T); side = at(v, 1.4, "Head", (.04, -.05, .07))
    k = killer([(0, ONE, 0, 1, .2), (.08, KNEEL[0], KNEEL[1], 1.1, .3, {"face": 1.2}), (.85, "FieldButcher", .5, .5, .5), (up, "StandFromKneel", 1.0, 1.1, .4, {"face": 0.}), (up + .75, ONE, .5, .5, .6)],
               [(0, (.52, -.86, 172)), (.8, (.44, -.42, 176)), (up, (.44, -.42, 176)), (up + .7, (.48, -.66, 174)), (T, (.50, -.74, 172))], "Blunt")
    feet(k, [(-1, -.5, *stand(.44, -.74, 170)), (.30, .55, (.32, -.70, 176), .085, 62), (up + .5, up + .85, *stand(.40, -.62, 170))], [(-1, -.5, *stand(.64, -.96, 145)), (.05, .3, *stand(.60, -.62, 170)), (.6, .85, (.56, -.72, 176), .085, 62), (up + .05, up + .35, *stand(.62, -.50, 165)), (up + 1.0, up + 1.3, *stand(.62, -.84, 145))])
    nape = lambda q: at(v, q, "Neck", (-.05, -.03, .07)); k.hand = {"L": [(.4, (*(nape(.5) + [0, 0, .06]), 0)), (.9, (*nape(.9), 1))] + [(q, (*nape(q), 1)) for q in np.arange(1., up - .1, .12)] + [(up + .35, (*k_at(k, up, (.2, -.25, .5)), 0))]}
    k.grip["L"] = [(0, .35), (.6, .1), (.95, .6), (up, .6), (up + .3, .3)]; k.spine = [(.5, (0, 0, 0)), (.95, (14, 0, 0)), (up, (14, 0, 0)), (up + .7, (0, 0, 0))]
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a); K = [(0, (*P(0, (-.25, -.12, .8)), *W(0, (0, -.8, .4)))), (.95, (*P(1, (-.30, -.10, .74)), *W(1, (-.2, -.5, .8))))]
    for i, b in enumerate(blows):
        big = 1.15 if b == last else (1., .85, .8, .75)[min(i, 3)]; way = unit(np.array([-.12 + .06 * (i % 2), .93, -.34])); sk = side + np.array([.01 * (i % 2), 0, -.018 * i])
        K += [(b - .20, (*P(1, (-.26 - .05 * big, .04 * big, .72 + .20 * big)), *W(1, (-.25, .25, 1)))), (b - .07, (*P(1, (-.22, -.18, .72)), *W(1, (-.1, -.75, .65)))), (b, tipped(sk, way, L)), (b + .05, tipped(sk - [0, 0, .012], way, L))]
        if b == last: K += [(b + .35, tipped(sk - [0, 0, .01], way, L))]
    k.blade = K + [(up + .4, (*P(up + .3, (-.28, -.14, .6)), *W(up, (0, -.9, -.1)))), (T, (*P(T, (-.25, -.12, .8)), *W(T, (0, -.8, .4))))]
    k.look = [(0, (*side, .8)), (T - .6, (*side, .8)), (T, (*side, .3))]
    return pack("BluntLong", k.run(T), v, "Blunt", T, [(.9, "grab")] + [(b, "bash") for b in blows[:-1]] + [(last, "crush")])


def spear_quick():
    """One plunge down into the back, and out."""
    T, hit, L = 2.2, .72, LEN["Spear"]; out = 1.15
    v = victim([(0, "cmu_140_01", .2, .6, .3), (hit + .45, *LIMP, .6)], fear=[(0, 1), (hit, 1.4), (hit + .5, .4), (hit + .8, 0)], jolts=[(hit, 18, .42)]).run(T)
    back = at(v, hit - .05, "Spine2", (-.03, .02, .10)); down = unit(np.array([.10, -.56, -.80]))
    k = killer([(0, SPEAR, 0, 1, .2), (.1, "cmu_79_04", 1.75, 1.3, .35, {"face": 1.}), (hit + .1, "cmu_79_04", 2.55, .3, .2, {"face": 1.}), (out + .1, SPEAR, 2.3, .5, .6)], [(0, (.10, 1.02, 8)), (.5, (.14, .82, 8)), (hit, (.14, .76, 8)), (out, (.14, .78, 8)), (T, (.10, .96, 8))], "Spear")
    feet(k, [(-1, -.5, *stand(.18, .86, 10)), (.30, .60, *stand(.20, .50, 10)), (out + .25, out + .6, *stand(.18, .80, 10))], [(-1, -.5, *stand(-.04, 1.18, -30)), (.05, .3, *stand(-.02, 1.0, -30)), (out + .55, out + .85, *stand(-.04, 1.12, -30))])
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a)
    k.blade = [(0, (*P(0, (-.16, -.04, .80)), *W(0, (.1, -1, -.05)))), (.42, (*(back - down * (L + .30)), *down)), (hit - .05, (*(back - down * (L + .10)), *down)), (hit + .05, (*(back - down * (L - .22)), *down)), (out - .1, (*(back - down * (L - .22)), *down)), (out + .15, (*(back - down * (L + .16)), *down)), (T, (*P(T, (-.16, -.04, .80)), *W(T, (.1, -1, -.05))))]
    k.look = [(0, (*back, .8)), (T - .6, (*back, .8)), (T, (*back, .4))]
    return pack("SpearQuick", k.run(T), v, "Spear", T, [(hit, "stab"), (out, "pull")])


def spear_long():
    """Pinned under a foot; the point goes in low under the ribs at the side of the back and is pushed slowly up through the chest; it
    squirms, and dies as the spear is drawn out."""
    T, L = 7.6, .80; stomp, inn, deep, out, free = .8, 2.1, 3.6, 4.7, 5.35
    v = victim([(0, "cmu_140_01", .2, .8, .3), (stomp + .4, "cmu_140_01", .9, .5, .5), (inn, "cmu_140_01", 1.1, .35, .5), (deep, "cmu_140_01", 1.4, -.35, .5), (free, *LIMP, .7)], fear=[(0, 1), (inn, 2), (deep, 2.4), (out, 1.2), (free, .5), (free + .5, 0)], jolts=[(stomp, 9, .35), (inn, 13, .6), (inn + .75, 8, .6), (deep, 7, .5), (out, 6, .5)])
    v.head = [(stomp, (.66, 0, .16, .2)), (inn, (.66, .02, .20, .6)), (inn + .3, (.60, .03, .34, 1)), (deep, (.60, -.03, .30, 1)), (out, (.63, .03, .22, .8)), (free + .4, (.64, .03, .13, 0))]
    v.hand = {"L": [(0, (.80, .18, .03, .6)), (1.4, (.74, .24, .03, 1)), (inn, (.80, .14, .03, 1)), (inn + .8, (.66, .26, .04, 1)), (deep, (.80, .18, .03, 1)), (out, (.72, .24, .03, 1)), (free + .5, (.74, .22, .02, .5))],
              "R": [(0, (.76, -.20, .03, .6)), (1.2, (.80, -.12, .03, 1)), (inn, (.66, -.28, .03, 1)), (inn + .6, (.82, -.14, .04, 1)), (deep + .3, (.68, -.26, .03, 1)), (out, (.76, -.2, .03, 1)), (free + .5, (.74, -.22, .02, .5))]}
    v.run(T); side = at(v, inn - .05, "Spine1", (-.02, .10, .045)); way = unit(np.array([.50, -.26, -.80])); low = unit(np.array([.74, -.18, -.58]))
    k = killer([(0, SPEAR, 0, 1, .2), (.1, "UnarmedStomp", .3, .75, .35, {"mirror": True, "face": 0.}), (stomp + .1, "DigSpade", 1.55, .12, .5, {"mirror": True, "face": 1.}), (inn, "DigSpade", 1.7, .12, .5, {"mirror": True, "face": 1.}), (free, "DigSpade", 2.3, .3, .5, {"mirror": True, "face": 1.}), (free + .7, SPEAR, 2.3, .5, .7)],
               [(0, (-.06, .98, 20)), (stomp, (-.05, .54, 28)), (inn, (-.05, .52, 28)), (deep, (-.05, .50, 28)), (out, (-.05, .50, 28)), (free, (-.05, .54, 28)), (T, (-.08, .92, 18))], "Spear")
    feet(k, [(-1, -.5, *stand(.04, .84, 20)), (.38, stomp, *stand(.29, .07, 34, .262)), (free + .15, free + .6, *stand(.10, .56, 24)), (free + 1.25, free + 1.6, *stand(.02, .78, 18))], [(-1, -.5, *stand(-.18, 1.14, -20)), (.05, .38, *stand(-.17, .68, -5)), (free + .7, free + 1.1, *stand(-.20, 1.06, -20))])
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a); g = lambda far, w=way: (*(side - w * (L + far)), *w); tilt = lambda u: unit(way * (1 - u) + low * u)
    k.blade = [(0, (*P(0, (-.16, -.04, .80)), *W(0, (.1, -1, -.05)))), (stomp, g(.24)), (1.45, g(.05)), (inn - .12, g(.03)), (inn + .08, g(-.06)), (inn + .7, g(-.13, tilt(.5))), (deep, g(-.27, low)), (deep + .4, g(-.27, unit(low + [0, .05, 0]))), (out - .2, g(-.27, unit(low - [0, .04, 0]))), (out, g(-.26, low)), (free, g(.10, tilt(.4))), (free + .5, g(.24)), (T, (*P(T, (-.16, -.04, .80)), *W(T, (.1, -1, -.05))))]
    k.hip = [(stomp, (0, 0, 0)), (inn, (.02, 0, -.05)), (deep, (.04, 0, -.16)), (out, (.04, 0, -.16)), (free, (0, 0, -.02)), (T, (0, 0, 0))]
    k.off = [(0, .32), (stomp, .24), (deep, .18), (out, .18), (free + .3, .24), (T, .32)]; k.look = [(0, (*side, .8)), (inn, (*side, .8)), (deep, (.5, 0, .2, .7)), (free, (*side, .8)), (T, (*side, .3))]
    k.spine = [(stomp, (0, 0, 0)), (inn, (14, 0, 0)), (deep, (36, -6, 0)), (out, (34, -6, 0)), (free, (6, 0, 0)), (T, (0, 0, 0))]
    return pack("SpearLong", k.run(T), v, "Spear", T, [(stomp, "stomp"), (inn, "stab"), (deep, "deep"), (out, "pull")])


def k_at(k, t, p):
    """A place seen from the killer (x to its left, -y ahead, z up) in the pair's frame."""
    x, y, a = keyed(k.root, t); return rotz(a) @ np.array(p, float) + [x, y, 0]


def k_way(k, t, w): return unit(rotz(keyed(k.root, t)[2]) @ np.array(w, float))


def pack(name, k, v, kind, seconds, events): return dict(name=name, killer=k, victim=v, kind=kind, seconds=seconds, events=events)


def two_axe_quick(): return two_blunt_quick("TwoAxeQuick", "TwoAxe", "Neck", (0, 0, .05), .17, "chop")


def two_axe_long(): return two_slash_long(True)


def chop_from(k, hit, p, big=1.):
    """One hand, up over the shoulder and down on p. Keys of the blade."""
    P, W = lambda a: k_at(k, hit, a), lambda a: k_way(k, hit, a); d = W((.10, -.80, -.58)); L = LEN["Axe"]
    return [(hit - .34, (*P((-.30, .06, 1.02 + .22 * big)), *W((-.15, .45, .88)))), (hit - .14, (*P((-.24, -.14, 1.18)), *W((-.05, -.45, .9)))), (hit, tipped(p, d, L)), (hit + .16, tipped(np.asarray(p) + d * .02, d, L))]


def axe_quick():
    """One chop to the back of the neck."""
    T, hit = 2.1, .78
    v = victim([(0, "cmu_140_01", .2, .6, .3), (hit + .05, *LIMP, .3)], fear=[(0, 1), (hit, 1.4), (hit + .1, 0)], jolts=[(hit, 14, .45)]).run(T); neck = at(v, hit - .03, "Neck", (0, 0, .05))
    k = killer([(0, ONE, 0, 1, .2), (.05, "ProMeleeAxeStandingMeleeAttackDownward", .35, 1.05, .25), (1.25, ONE, .5, .5, .6)], [(0, (.62, .84, 0)), (.4, (.60, .74, 0)), (hit, (.58, .68, 0)), (1.3, (.58, .70, 0)), (T, (.62, .82, 0))], "Axe")
    feet(k, [(-1, -.5, *stand(.72, .74, 12)), (.24, .5, *stand(.72, .48, 5)), (1.35, 1.7, *stand(.72, .70, 12))], [(-1, -.5, *stand(.48, .94, -30)), (.04, .2, *stand(.46, .90, -30))])
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a)
    k.blade = [(0, (*P(0, (-.25, -.12, .8)), *W(0, (0, -.8, .4))))] + chop_from(k, hit, neck) + [(1.35, (*P(1.3, (-.22, -.24, .72)), *W(1.3, (.1, -.9, -.1)))), (T, (*P(T, (-.25, -.12, .8)), *W(T, (0, -.8, .4))))]
    k.spine = [(.3, (-6, 0, 0)), (hit, (30, 0, 0)), (hit + .2, (30, 0, 0)), (1.5, (0, 0, 0))]; k.look = [(0, (*neck, .8)), (T - .6, (*neck, .8)), (T, (*neck, .4))]
    return pack("AxeQuick", k.run(T), v, "Axe", T, [(hit, "chop")])


def axe_long():
    """Pinned under a foot on the back; three chops, and the head is off."""
    T, stomp, hits, free = 6.2, .8, [1.75, 2.75, 3.75], 4.55; off = hits[-1]
    v = victim([(0, "cmu_140_01", .2, .8, .3), (stomp + .4, "cmu_140_01", .9, .5, .5), (hits[0] + .1, *LIMP, .7)], fear=[(0, 1.2), (hits[0], 2.2), (hits[1] - .1, .8), (hits[1], 0)], jolts=[(stomp, 9, .35), (hits[0], 14, .5), (hits[1], 6, .4), (off, 4, .3)])
    v.hand = {"L": [(0, (.80, .18, .03, .6)), (1.3, (.74, .24, .03, 1)), (hits[0], (.80, .15, .03, 1)), (hits[1], (.72, .24, .03, .6)), (3.2, (.72, .24, .03, .4))], "R": [(0, (.76, -.20, .03, .6)), (1.2, (.80, -.12, .03, 1)), (hits[0], (.70, -.26, .03, 1)), (hits[1], (.74, -.2, .03, .6)), (3.2, (.74, -.2, .03, .4))]}
    v.run(T); neck = at(v, hits[0] - .03, "Neck", (0, 0, .05))
    k = killer([(0, ONE, 0, 1, .2), (.1, "UnarmedStomp", .3, .75, .35, {"mirror": True, "face": 0.})] + [(h - .62, "ProMeleeAxeStandingMeleeAttackDownward", .5, 1.05, .35, {"face": .3}) for h in hits] + [(free + .3, ONE, .5, .5, .7)],
               [(0, (.40, 1.00, -6)), (stomp, (.44, .60, -10)), (off, (.44, .58, -10)), (free, (.44, .62, -10)), (T, (.40, .96, -6))], "Axe")
    feet(k, [(-1, -.5, *stand(.52, .86, 5)), (.38, stomp, *stand(.34, .06, 5, .262)), (free, free + .45, *stand(.55, .60, 5)), (free + .9, free + 1.25, *stand(.52, .82, 5))], [(-1, -.5, *stand(.28, 1.14, -35)), (.05, .38, *stand(.34, .74, -30)), (free + .45, free + .85, *stand(.27, 1.08, -35))])
    P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a); K = [(0, (*P(0, (-.25, -.12, .8)), *W(0, (0, -.8, .4)))), (stomp, (*P(stomp, (-.30, -.10, .86)), *W(stomp, (-.1, -.6, .7))))]
    for i, h in enumerate(hits): K += chop_from(k, h, neck - [0, 0, .022 * i], 1 + .1 * i)
    # On the head's side of the leg until the foot is off the back.
    beside = (.60, .46, .74, .35, -.85, .30); k.blade = K + [(free - .15, beside), (free + .35, beside), (free + .95, (*P(free + .9, (-.25, -.20, .86)), *W(free + .9, (.05, -.8, .45)))), (T, (*P(T, (-.25, -.12, .8)), *W(T, (0, -.8, .4))))]
    k.spine = [(.5, (0, 0, 0))] + [x for h in hits for x in ((h - .34, (2, 0, 0)), (h, (34, 0, 0)), (h + .16, (34, 0, 0)))] + [(free + .5, (0, 0, 0))]
    k.look = [(0, (*neck, .8)), (T - .7, (*neck, .8)), (T, (*neck, .3))]
    return pack("AxeLong", k.run(T), v, "Axe", T, [(stomp, "stomp"), (hits[0], "chop"), (hits[1], "chop"), (off, "sever")])


def fist_quick():
    """A knee on the back, both hands round the head, one hard twist."""
    T, snap = 2.8, 1.55; up = 1.8
    v = victim([(0, "cmu_140_01", .1, .7, .3), (snap + .02, *LIMP, .3)], fear=[(0, 1), (snap - .1, 1.8), (snap, 0)], jolts=[(.74, 7, .35), (snap, 6, .35)])
    v.head = [(.75, (.62, 0, .16, 0)), (1.15, (.56, .01, .40, 1)), (snap - .06, (.555, .03, .41, 1)), (snap + .05, (.57, -.05, .38, 1)), (snap + .25, (.60, -.03, .25, .8)), (snap + .6, (.63, 0, .14, 0))]
    v.hand = {"L": [(0, (.80, .16, .03, 1)), (.9, (.78, .16, .04, 1)), (1.2, (.66, .22, .05, 1)), (snap + .3, (.70, .22, .04, .6)), (snap + .6, (.7, .2, .03, 0))], "R": [(0, (.76, -.22, .03, 1)), (1.0, (.74, -.26, .04, 1)), (snap + .3, (.62, -.3, .04, .5)), (snap + .6, (.6, -.3, .03, 0))]}
    v.run(T); k = kneel_in("Fist", T, up, snap); k.root = [(t, (x + .06, y - .04 * (.7 < t < 1.9), a)) for t, (x, y, a) in k.root]; k.two = [(0, 0)]; k.blade = [(0, (0, 0, 0, 0, 0, 1))]; k.wmix = [(0, 0)]
    # The left under the jaw, the right on the crown: they turn against each other.
    jaw = lambda q, u: at(v, q, "Head", (.05 - .05 * u, -.07, .035)); crown = lambda q, u: at(v, q, "Head", (-.02 + .06 * u, .07 - .03 * u, .10)); ts = [*np.arange(.95, snap - .05, .1), snap - .04, snap + .05, snap + .18]
    tw = lambda q: float(np.clip((q - snap + .06) / .11, 0, 1))
    k.hand = {"L": [(.4, (*(jaw(.6, 0) + [0, .05, .12]), 0)), (.9, (*jaw(.9, 0), 1))] + [(q, (*jaw(q, tw(q)), 1)) for q in ts] + [(snap + .55, (*(jaw(snap + .2, 1) + [0, .16, .14]), 0))],
              "R": [(.4, (*(crown(.6, 0) + [0, .05, .16]), 0)), (.9, (*crown(.9, 0), 1))] + [(q, (*crown(q, tw(q)), 1)) for q in ts] + [(snap + .55, (*(crown(snap + .2, 1) + [0, .16, .16]), 0))]}
    k.grip = {q: [(0, .3), (.9, .45), (snap + .2, .45), (snap + .5, .3)] for q in "LR"}; k.look = [(0, (.6, 0, .2, .7)), (T - .6, (.6, 0, .2, .7)), (T, (.6, 0, .2, .3))]
    k.spine = [(.5, (0, 0, 0)), (.95, (17, 0, 0)), (snap - .08, (17, 8, 0)), (snap + .06, (16, -14, 0)), (up, (14, 0, 0)), (up + .7, (0, 0, 0))]
    return pack("FistQuick", k.run(T), v, "Fist", T, [(.72, "knee"), (snap, "snap")])


def turned_over(T, dead, more_fear=1.6):
    """Heaved over onto its back by the shoulder, on the spot."""
    over = {"spin": 180, "face": .3}
    v = victim([(0, "cmu_140_01", .2, .6, .3), (.75, "cmu_140_08", .2, .35, .75, over), (dead + .02, "cmu_140_08", .1, 0, .3, over)], [(0, (0, 0, 90)), (.8, (0, 0, 90)), (1.5, (0, -.05, 90))],
               fear=[(0, 1), (1.5, more_fear), (dead, more_fear), (dead + .1, 0)], roll=[(.75, 0), (1.1, -95), (1.45, -180)]); v.jolts = [(1.45, 5, .3)]; return v


def heave(v): return [(.15, (*at(v, .3, "LeftArm", (0, .03, .07)), 0))] + [(q, (*at(v, q, "LeftArm", o), 1)) for q, o in ((.6, (0, .02, .07)), (.8, (0, .03, .07)), (.95, (0, .05, .07)), (1.05, (0, .08, .08)))] + [(1.18, (*at(v, 1.05, "LeftArm", (0, .20, .22)), .9)), (1.32, (*at(v, 1.05, "LeftArm", (0, .32, .34)), .6))]


def fist_long():
    """Thrown onto its back; a knee on the belly, a hand at the collar, fist after fist into the face until it lies still."""
    T = 7.0; blows = [2.6, 3.05, 3.5, 3.95, 4.35, 4.95]; last = blows[-1]; up = 5.35
    v = turned_over(T, blows[3], 2.); v.jolts += [(b, -7 if i < 3 else -3, .3) for i, b in enumerate(blows)]; v.run(T); face = at(v, 2.5, "Head", (.05, 0, .10)); s = face + np.array([-.04, 0, .11])
    v.hand = {"R": [(1.35, (*(s + [0, .06, -.05]), 0)), (1.65, (*(s + [0, .08, 0]), 1)), (blows[0], (*(s + [-.04, .12, 0]), 1)), (blows[1], (*(s + [-.02, .12, -.02]), 1)), (blows[2], (*(s + [.02, .22, -.08]), 1)), (blows[3], (*(s + [.10, .30, -.16]), 1)), (4.6, (*(s + [.16, .30, -.20]), 1))],
              "L": [(1.6, (*(s + [0, -.06, -.05]), 0)), (2.0, (*(s + [.02, -.08, .02]), 1)), (blows[0], (*(s + [-.02, -.13, 0]), 1)), (blows[1], (*(s + [-.05, -.13, .0]), 1)), (blows[2], (*(s + [-.12, -.2, -.1]), 1)), (blows[3], (*(s + [-.1, -.28, -.2]), .5)), (4.6, (*(s + [-.1, -.3, -.24]), 0))]}
    v.elbow = {"R": (-.6, .7, .2), "L": (-.6, -.7, .2)}
    v.head = [(2.4, (.66, 0, .1, 0))] + [x for i, b in enumerate(blows) for x in ((b - .02, (.655, 0, .115, .6)), (b + .07, (.66, (-.06, .03)[i % 2], .10, .8)))] + [(5.6, (.66, -.05, .1, .6))]; v.run(T); chest = lambda q: at(v, q, "Spine2", (.04, .05, .12))
    k = killer([(0, ONE, 0, 1, .2), (.1, "cmu_81_07", .7, .9, .4, {"face": 0}), (1.45, KNEEL[0], KNEEL[1], 1.1, .35, {"mirror": True, "face": 1.2}), (2.3, "LiftWounded", .2, .25, .4, {"mirror": True, "face": 0.}), (up, "StandFromKneel", 1.0, 1.1, .35, {"mirror": True, "face": 0.}), (up + .75, ONE, .5, .5, .6)],
               [(0, (.42, .62, 0)), (.6, (.40, .50, 0)), (1.4, (.40, .50, 10)), (2.2, (.24, .24, 48)), (up, (.24, .24, 48)), (up + .8, (.06, .52, 38)), (T, (.02, .62, 30))], "Fist"); k.two = [(0, 0)]
    feet(k, [(-1, -.5, *stand(.55, .58, 5)), (.15, .5, *stand(.54, .42, 0)), (1.65, 2.0, *stand(.42, .40, 40)), (up + .6, up + .95, *stand(.18, .64, 55))], [(-1, -.5, *stand(.28, .72, -20)), (.35, .65, *stand(.25, .55, -15)), (1.8, 2.2, (.05, .27, 50), .085, 62), (up + .15, up + .5, *stand(-.06, .54, 20))])
    k.hand = {"L": heave(v) + [(1.6, (*k_at(k, 1.6, (.12, -.3, .6)), 0)), (2.2, (*chest(2.2), 1))] + [(q, (*chest(q), 1)) for q in np.arange(2.3, up - .05, .12)] + [(up + .4, (*k_at(k, up, (.2, -.25, .5)), 0))]}
    k.grip = {"L": [(0, .35), (.4, .2), (.6, .8), (1.25, .8), (1.5, .2), (2.2, .9), (up, .9), (up + .3, .3)], "R": [(0, .5), (2.2, 1), (up, 1), (up + .8, .4)]}
    P, W = lambda a: k_at(k, 3, a), lambda a: k_way(k, 3, a); K = [(1.9, (*P((-.26, -.10, .60)), 0)), (2.25, (*P((-.26, .02, .66)), 1))]
    for i, b in enumerate(blows):
        big = 1.25 if b == last else 1.; K += [(b - .17, (*P((-.27, .10 * big, .62 + .16 * big)), 1)), (b, (*(face + [-.02, (-.02, .02)[i % 2], .02 - .004 * i]), 1)), (b + .05, (*(face + [-.02, 0, .015]), 1))]
    k.hand["R"] = K + [(last + .35, (*(face + [-.06, .1, .12]), 1)), (up + .4, (*P((-.26, -.12, .6)), 0))]
    k.spine = [(0, (0, 0, 0)), (.6, (18, 0, 0)), (1.0, (6, 0, 0)), (1.6, (0, 0, 0)), (2.2, (14, 0, 0))] + [x for b in blows for x in ((b - .17, (6, -16, 0)), (b, (26, 14, 0)))] + [(up, (16, 0, 0)), (up + .7, (0, 0, 0))]
    k.look = [(0, (*at(v, .5, "Spine2"), .8)), (1.6, (*at(v, 1.6, "Head"), .8)), (T - .8, (*face, .8)), (T, (*face, .4))]; k.blade = [(0, (0, 0, 0, 0, 0, 1))]; k.wmix = [(0, 0)]
    return pack("FistLong", k.run(T), v, "Fist", T, [(.8, "heave"), (1.45, "thud")] + [(b, "punch") for b in blows[:-1]] + [(last, "last_punch")])


def gun(kind, long):
    """A shot into the head: standing over it; or after it has been rolled over, begging, the gun in its face."""
    L = LEN[kind]; rifle = kind == "Gun"; T, hit = (5.6, 4.05) if long else (2.2, 1.05)
    if long:
        v = turned_over(T, hit); v.jolts += [(hit, -8, .4)]; v.run(T); face = at(v, hit - .1, "Head", (.05, 0, .10)); s = face + np.array([-.10, 0, .16])
        v.hand = {"R": [(1.6, (*(s + [0, .1, -.05]), 0)), (2.1, (*(s + [0, .12, .02]), 1)), (3.0, (*(s + [-.03, .10, .05]), 1)), (hit, (*(s + [0, .11, .03]), 1)), (hit + .4, (*(s + [-.1, .28, -.24]), 0))], "L": [(1.6, (*(s + [0, -.1, -.05]), 0)), (2.0, (*(s + [.02, -.12, .02]), 1)), (3.1, (*(s + [-.03, -.10, .06]), 1)), (hit, (*(s + [0, -.12, .02]), 1)), (hit + .45, (*(s + [-.1, -.28, -.24]), 0))]}
        v.elbow = {"R": (-.6, .7, .2), "L": (-.6, -.7, .2)}; v.head = [(hit - .05, (.66, 0, .1, 0)), (hit + .06, (.70, -.03, .08, .9)), (T, (.68, -.05, .08, .7))]; v.run(T)
        root = [(0, (.42, .62, 0)), (.6, (.40, .50, 0)), (1.3, (.42, .46, 0)), (2.3, (.52, .92, -4)), (T, (.52, .92, -4))]
        segs = [(0, ONE, 0, 1, .2), (.1, "cmu_81_07", .7, .9, .4, {"face": 0}), (1.5, ONE, .3, .6, .6)]
        ft = ([(-1, -.5, *stand(.55, .58, 5)), (.15, .5, *stand(.54, .42, 0)), (1.75, 2.15, *stand(.62, .80, 0))], [(-1, -.5, *stand(.28, .72, -20)), (.35, .65, *stand(.25, .55, -15)), (1.4, 1.75, *stand(.38, 1.06, -30))])
    else:
        v = victim([(0, "cmu_140_01", .2, .6, .3), (hit + .02, *LIMP, .2)], fear=[(0, 1.2), (hit, 1.6), (hit + .05, 0)], jolts=[(hit, 7, .35)]).run(T); face = at(v, hit - .03, "Head", (0, .01, .08))
        root = [(0, (.60, .84, -4)), (T, (.60, .84, -4))]; segs = [(0, ONE, 0, .6, .2)]; ft = ([(-1, -.5, *stand(.70, .72, 5))], [(-1, -.5, *stand(.46, .98, -30))])
    k = killer(segs, root, kind); feet(k, *ft); k.two = [(0, 0)]; P, W = lambda q, a: k_at(k, q, a), lambda q, a: k_way(k, q, a); high = (-.10, -.26, 1.02) if rifle else (-.10, -.46, .94); a0 = 2.2 if long else .1
    g = P(hit, high); aim = unit(face - g); up = lambda d: unit(np.array([0, 0, 1.]) - d * d[2] + W(hit, (0, -.35, 0))); low = W(0, (.45, -.55, -.7)) if rifle else W(0, (0, -.35, -.94)); rest = (-.15, -.17, .93) if rifle else (-.24, -.06, .72); rl = W(0, (0, -.4, -.9))
    key = lambda q, p, d: (q, (*p, *d, *up(unit(d)))); kick = unit(aim + [0, 0, .16 if rifle else .30])
    k.blade = [key(0, P(0, rest), low)] + ([key(.5, P(.5, (-.32, .06, .56)), rl), key(1.4, P(1.4, (-.32, .06, .50)), rl)] if long else []) + [key(a0, P(a0, rest), low), key(a0 + .5, g, aim), key(hit, g, aim), key(hit + .05, g - aim * .035 + [0, 0, .02], kick), key(hit + .28, g, aim), key(hit + .65, g, aim), key(T, P(T, rest), low)]
    if rifle:  # the left hand on the fore-end, wherever that is on the gun in hand
        k.off = [(0, .24)]; let = [(hit + .55, 1), (hit + .95, 0)]; k.two = [(0, 1)] + let; k.grip["L"] = [(0, .75)]
        if long: k.two = [(0, 1), (.15, 0), (1.8, 0), (a0, 1)] + let; k.hand["L"] = heave(v) + [(1.7, (*P(1.7, (.1, -.3, .75)), 0))]
    else:  # it hangs loose: the take has it held out
        hang = lambda q: (*P(q, (.24, -.06, .60)), 1); k.hand["L"] = [(0, hang(0)), (T, hang(T))] if not long else heave(v) + [(1.75, hang(1.75)), (T, hang(T))]
    k.look = [(0, (*face, .8)), (T - .5, (*face, .8)), (T, (*face, .4))]; k.spine = [(0, (0, 0, 0)), (.6, (18 * long, 0, 0)), (1.5, (0, 0, 0)), (T, (0, 0, 0))]
    n = kind + ("Long" if long else "Quick"); return pack(n, k.run(T), v, kind, T, ([(.8, "heave"), (1.45, "thud")] if long else []) + [(hit, "shot")])


def pistol_quick(): return gun("Pistol", False)
def pistol_long(): return gun("Pistol", True)
def gun_quick(): return gun("Gun", False)
def gun_long(): return gun("Gun", True)


def drag(walk=True, feet_first=False):
    """Going backwards with it, held by the wrists (or by the ankles, when only its feet can be got at); `walk` False: only taking hold.
    One cycle, over and over."""
    T, far = 1.2, .85; pace = far / 1.2 if walk else 0.; ts = np.linspace(-T, 2 * T, 60); out = -1 if feet_first else 1  # the way it is pulled, along the body
    v = Actor([(0, "cmu_140_01", .3, 0, .3)], [(q, (out * pace * q, 0, 90)) for q in ts], lying=True); moving = lambda x, y, z, w: [(q, (x + out * pace * q, y, z, w)) for q in ts]
    if feet_first: v.feet = {sd: [(-9, -8, (-.80, y, 90), .34, 62)] + [(q - .001, q, (-.80 - pace * q, y, 90), .34, 62) for q in ts] for sd, y in (("L", .085), ("R", -.085))}; v.hand = {"L": moving(.86, .20, .035, .9), "R": moving(.88, -.17, .035, .9)}
    else: v.hand = {"L": moving(.93, .10, .36, 1), "R": moving(.93, -.10, .36, 1)}; v.spine = [(0, (-16, 0, 0))]; v.head = moving(.66, 0, .15, .7); v.settles = [(0, .55)]
    v.run(T); x0 = -1.22 if feet_first else 1.36; yaw = 90 if feet_first else -90
    k = Actor([(0, ONE, 0, 0, .3)], [(q, (x0 + out * pace * q, 0, yaw)) for q in ts]); k.blade = [(0, (0, 0, 0, 0, 0, 1))]; k.wmix = [(0, 0)]; k.spine = [(0, (44 if feet_first else 30, 0, 0))]; k.hip = [(0, (0, 0, -.19 if feet_first else -.15))]; k.feet = {}
    for sd, y, at0 in (("L", -.10 * out, 0.), ("R", .10 * out, .5)):
        k.feet[sd] = [(q, q + .42 * T, *stand(x0 + out * (.02 + (n + at0 + .30) * pace * T), y, yaw + (12 if sd == "L" else -12))) for n in range(-2, 3) for q in [(n + at0) * T]]
    limb = "Foot" if feet_first else "Hand"; mine = {"L": "Left", "R": "Right"} if feet_first else {"L": "Right", "R": "Left"}; q30 = np.arange(0, T + .01, 1 / FPS)
    k.hand = {sd: [(q, (*at(v, min(q, T), mine[sd] + limb, (.01 * out, 0, .03)), 1)) for q in q30] for sd in "LR"}; k.grip = {q: [(0, .9)] for q in "LR"}; k.look = [(q, (x0 - out * .7 + out * pace * q, 0, .2, .5)) for q in ts]
    k.run(T); return dict(name=("Drag" if walk else "Grab") + ("Feet" if feet_first else ""), killer=k, victim=v, kind="Fist", seconds=T, events=[])


DRAGS = [(w, f) for f in (False, True) for w in (False, True)]
MORE = [axe_quick, axe_long, two_axe_quick, two_axe_long, fist_quick, fist_long, pistol_quick, pistol_long, gun_quick, gun_long]
ALL = [slash_quick, slash_long, two_slash_quick, two_slash_long, blunt_quick, blunt_long, two_blunt_quick, two_blunt_long, spear_quick, spear_long] + MORE
