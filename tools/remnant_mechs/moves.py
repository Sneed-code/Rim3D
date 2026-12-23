"""Clips of the Remnant's four and six legged machines (tools/worker_mechs/motion.py has the solver and the two-legged ones).
Everything scales with S["k"], about the machine's leg length in metres, so one set of clips fits a burr and a siege beast.
"""
import math
import motion as m
from motion import FPS, add, ease, scale, track, wave


def walker(S, legs, phase):
    """S: k size; alert pose; walk, run = (period s, speed m/s, share of the time a foot stands, lift m); heavy 0 to 1; belly:
    how far the hull sinks when it dies; head: how far the head looks about, degrees."""
    k, heavy, alert, H = S["k"], S.get("heavy", .3), S["alert"], S.get("head", 40)
    slow = 1 + heavy * .8

    def idle(t):
        T = 6.0
        look = track([(0, {}), (.9, {}), (1.4, dict(nw=H, hw=2)), (2.5, dict(nw=H * 1.05, np=3, hw=2)), (3.1, dict(nw=-H * .8, hw=-2)), (4.1, dict(nw=-H * .9, np=-3, hw=-2)), (4.6, {}), (6, {})])(t)
        return add(look, dict(hz=k * .008 * wave(t, T, 2), hr=.5 * wave(t, T), hp=.4 * wave(t, T, 2, .15)))

    def idle_alert(t):
        T = 2.4
        return add(alert, dict(hz=k * .008 * wave(t, T, 2), nw=H * .18 * wave(t, T), hw=1.4 * wave(t, T, 1, .2)))
    al0 = idle_alert(0)

    def gait(G, lean):
        P, v, duty, lift = G
        P = round(P * FPS) / FPS
        st = v * P * duty

        def f(t):
            c = {}
            for n in legs:
                ph = (t / P + phase[n]) % 1.0
                if ph < duty:
                    x, z, p = st * (.5 - ph / duty), 0.0, 0.0
                else:
                    u = (ph - duty) / (1 - duty)
                    q = -v * P * (1 - duty)
                    x = (2 * u ** 3 - 3 * u * u + 1) * (-st / 2) + (u ** 3 - 2 * u * u + u) * q + (-2 * u ** 3 + 3 * u * u) * (st / 2) + (u ** 3 - u * u) * q
                    z = lift * math.sin(math.pi * u ** .85) ** 1.25
                c[f"f{n}x"], c[f"f{n}z"] = x, z
            return add(c, dict(hz=-k * .02 + k * .014 * wave(t, P, 2, -.05), hr=(1.0 + heavy) * wave(t, P), hp=lean + .9 * wave(t, P, 2, .2), hw=1.4 * wave(t, P, 1, .25), hy=k * .012 * wave(t, P), nw=-1.4 * wave(t, P, 1, .25), np=-lean - .8 * wave(t, P, 2, .25)))
        return f, P, True, dict(speedCmS=round(v * 100), steps=sorted([(n, round(((1 - phase[n]) % 1.0) * P, 3)) for n in legs], key=lambda q: q[1]))

    def shot(keys, seconds, **info):
        f = track([(0, {})] + keys + [(seconds, {})])
        return (lambda t: add(al0, f(t))), seconds, False, info

    front = [n for n in legs if n[0] == "1"]
    C = {"Idle": (idle, 6.0, True, {}), "Idle_Alert": (idle_alert, 2.4, True, {}), "Walk": gait(S["walk"], 0), "Run": gait(S["run"], S.get("lean", 3))}
    w = 1 - heavy * .6  # a siege beast hardly notices
    for n, (dx, dy, p, r) in {"Hit_Front": (-1, 0, -6, 0), "Hit_Back": (1, 0, 6, 0), "Hit_Left": (0, -1, 0, 8), "Hit_Right": (0, 1, 0, -8)}.items():
        C[n] = shot([(.07, dict(hx=k * .035 * dx * w, hy=k * .035 * dy * w, hp=p * w, hr=r * w, hz=-k * .02, np=-p * w)), (.20, dict(hx=-k * .01 * dx, hy=-k * .01 * dy, hp=-p * .3 * w, hr=-r * .3 * w)), (.32, dict(hp=p * .1 * w, hr=r * .1 * w))], .48)
    C["Hit"] = C["Hit_Front"]
    for n, s in (("Stagger_Front", -1), ("Stagger_Back", 1)):
        a, b = legs[0], legs[-1]
        C[n] = shot([(.10 * slow, dict(hx=k * .07 * s, hp=9 * s * w, hr=4)), (.28 * slow, {"hx": k * .10 * s, "hp": 3 * s, "hz": -k * .07, "hr": -5, "hw": 4, f"f{b}x": k * .08 * s, f"f{b}z": k * .08}),
                     (.42 * slow, {"hx": k * .10 * s, "hz": -k * .085, "hr": -3, "hw": 6, f"f{b}x": k * .16 * s, f"f{a}x": k * .02 * s, f"f{a}z": k * .03}), (.80 * slow, {"hx": k * .07 * s, "hz": -k * .05, "hw": 5, f"f{b}x": k * .16 * s}),
                     (1.0 * slow, {"hx": k * .02 * s, f"f{b}x": k * .08 * s, f"f{b}z": k * .06, "hz": -k * .02})], 1.25 * slow, steps=[(b, .42 * slow), (b, 1.12 * slow)])
    sag = dict(hz=-k * .10, hr=4, hp=5, hw=3, np=18, nw=8)

    def stunned(t):
        tw = sum(q * math.exp(-((t - a) / .022) ** 2) for a, q in ((.15, 1), (.62, -.7), (.70, 1), (1.36, .8), (1.42, -1)))
        return add(al0, sag, dict(hr=2.5 * tw * w, hw=2 * tw * w, nw=10 * tw, hz=k * .003 * wave(t, 2)))
    C["Stunned"] = (stunned, 2.0, True, {})
    C["Stunned_Recover"] = ((lambda t: add(al0, track([(0, sag), (.3, add(sag, dict(hr=-3, nw=-14))), (.7, dict(hz=k * .02, nw=H * .6, hp=-2)), (1.0, dict(hz=-k * .01, nw=-H * .6)), (1.3, {}), (1.5, {})])(t))), 1.5, False, {})
    up = {f"f{n}{a}": v for n in front for a, v in (("x", k * .12), ("z", k * .22))}
    C["Aggro"] = shot([(.20, dict(hz=-k * .06, hp=4)), (.50, add(up, dict(hz=k * .05, hp=-11, hx=-k * .06, np=6))), (.72, add(scale(up, 1.05), dict(hz=k * .05, hp=-12, hx=-k * .06, nw=H * .3))), (.90, dict(hz=-k * .05, hp=5, hx=k * .03)), (1.10, dict(hz=k * .01, hp=-1))], 1.5, impacts=[.88])
    # the blow: one front leg goes up and comes down like a pile driver, the other side the next time
    for n, a, b, s in (("Attack", front[0], front[1], 1), ("AttackL", front[1], front[0], -1)):
        C[n] = shot([(.24 * slow, {f"f{a}z": k * .42, f"f{a}x": k * .10, "hp": -8 * w - 2, "hx": -k * .05, "hr": -5 * s, "hw": -5 * s}), (.36 * slow, {f"f{a}z": k * .46, f"f{a}x": k * .22, "hp": -8 * w - 2, "hx": -k * .03, "hr": -5 * s, "hw": -3 * s}),
                     (.46 * slow, {f"f{a}z": 0, f"f{a}x": k * .36, "hp": 6 * w + 1, "hx": k * .10, "hz": -k * .05, "hr": 4 * s, "hw": 5 * s}), (.62 * slow, {f"f{a}x": k * .36, "hp": 5, "hx": k * .09, "hz": -k * .05, "hr": 3 * s, "hw": 4 * s}),
                     (.84 * slow, {f"f{a}z": k * .12, f"f{a}x": k * .16, "hx": k * .02})], 1.10 * slow, strike=round(.46 * slow, 3))
    # both front feet up and down on what lies there
    C["Stomp_Downed"] = shot([(.40 * slow, add(scale(up, 1.9), dict(hz=k * .04, hp=-15, hx=-k * .10, np=8))), (.58 * slow, add(scale(up, 2.0), dict(hz=k * .05, hp=-16, hx=-k * .08, np=10))),
                              (.72 * slow, add({f"f{n}x": k * .24 for n in front}, dict(hz=-k * .06, hp=7, hx=k * .08))), (.92 * slow, add({f"f{n}x": k * .24 for n in front}, dict(hz=-k * .05, hp=5, hx=k * .07))), (1.15 * slow, {f"f{front[0]}z": k * .08, f"f{front[0]}x": k * .1, f"f{front[1]}x": k * .16})],
                             1.45 * slow, strike=round(.72 * slow, 3))

    def gun(kick, seconds, **more):
        return shot([(.045, add(dict(hx=-k * .02 * kick, hp=-1.6 * kick, hz=-k * .008 * kick), more)), (.16, dict(hx=-k * .008 * kick, hp=-.5 * kick)), (.26, dict(hp=.3 * kick))], seconds)
    C["Shoot"] = gun(S.get("kick", 1), .45)
    for n, s in (("Turn_L90", 1), ("Turn_R90", -1)):
        P = 1.0 * slow
        f = track([(0, {}), (.25 * P, dict(hw=10 * s, nw=18 * s)), (.75 * P, dict(hw=10 * s, nw=10 * s)), (P, {})])

        def turn(t, f=f, s=s, P=P):
            c = {}
            for n in legs:
                u = ((t / P * 2 + phase[n]) % 1.0)
                c[f"f{n}z"] = k * .10 * math.sin(math.pi * u) if 0 < t < P and u < 1 and phase[n] * P / 2 <= t <= P - (1 - phase[n]) % 1 * P / 2 else 0.0
            return add(al0, f(t), c)
        C[n] = (turn, P, False, dict(steps=[(legs[0], round(P * .5, 3)), (legs[1], round(P * .98, 3))]))

    out = {}
    for i, n in enumerate(legs):  # legs slide out from under it, no two the same way
        out[f"f{n}y"] = k * (.22 + .05 * (i % 3)) * (1 if n[-1] == "L" else -1)
        out[f"f{n}x"] = k * (.16, -.05, -.12, .08, -.18, -.02)[i % 6]
    for n, s in (("Death", 1), ("Death_Back", -1)):
        b, T = S["belly"], slow
        f = track([(0, {}), (.14 * T, dict(hp=-7 * s, hz=k * .02, hx=-k * .04 * s)), (.42 * T, add(scale(out, .35), dict(hz=b * .35, hr=8, hp=5 * s, np=12))), (.70 * T, add(out, dict(hz=b, hr=7, hp=7 * s, np=22, nw=20))), (.80 * T, add(out, dict(hz=b * .95, hr=4, hp=4 * s, np=18, nw=22))),
                   (.94 * T, add(out, dict(hz=b, hr=6, hp=5 * s, np=26, nw=24))), (1.5 * T, add(out, dict(hz=b, hr=6, hp=5 * s, np=28, nw=24)))])
        C[n] = ((lambda t, f=f: add(scale(al0, 1 - ease(t / .5)), f(t))), 1.5 * T, False, dict(impacts=[round(.70 * T, 3)]))
    return C, al0, shot


QUAD = ["1L", "1R", "2L", "2R"]
TROT = {"1L": 0, "2R": .02, "1R": .5, "2L": .52}
AMBLE = {"1L": 0, "2R": .25, "1R": .5, "2L": .75}  # one foot at a time: what heavy beasts do
HEX = ["1L", "1R", "2L", "2R", "3L", "3R"]
TRIPOD = {"1L": 0, "2R": .04, "3L": .08, "1R": .5, "2L": .54, "3R": .58}
