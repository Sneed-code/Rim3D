"""Wings that carry a weight (docs/design/monster-making.md "Flight"): one rule for anything heavy that flies on two of them.

Nothing here is posed twice in a stroke. The shoulder is driven, down quicker than up and no two strokes the same; all that follows it is worked out:
the air on the wing bends its outer half and its fingers up on the way down and lets them trail on the way up, each later than the one before it (springs);
the wing shuts by half as it comes up; the body is thrown up by the stroke and falls between two; and the head stays where it is looking while the legs,
the arms and the tail hang from all that and swing after it.

`Strokes` is a round of them (Fly, Hover, Glide), `Once` something that happens once (Dive). `at(t)` gives the numbers for one moment."""
import math

import numpy as np

TAU, G, FPS = 2 * math.pi, 9.81, 240


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


class Air:
    """What comes after what, over one clip. `round_`: it goes round, and everything in it does too."""

    def __init__(self, long, round_):
        self.long, self.round = long, round_
        self.n = max(8, round(long * FPS))
        self.t = np.arange(self.n) * long / self.n
        self.own = {}

    def speed(self, x):
        return np.gradient(np.concatenate((x[-2:], x, x[:2])), 1 / FPS)[2:-2] if self.round else np.gradient(x, 1 / FPS)

    def after(self, x, hz, damp):
        """A spring that is led by x: where it is. Swings on when x stops."""
        w = TAU * hz
        if self.round:
            f = np.fft.rfftfreq(self.n, self.long / self.n) * TAU
            return np.fft.irfft(np.fft.rfft(x) * w * w / (w * w - f * f + 2j * damp * w * f), self.n)
        out, p, v, h = np.empty(self.n), float(x[0]), 0.0, self.long / self.n
        for i in range(self.n):
            v += (w * w * (x[i] - p) - 2 * damp * w * v) * h
            p += v * h
            out[i] = p
        return out

    def thrown(self, push):
        """Metres it is thrown by a push in m/s², about the way it goes anyway."""
        f = np.fft.rfftfreq(self.n, self.long / self.n) * TAU
        s = np.fft.rfft(push)
        s[0] = 0
        s[1:] /= -(f[1:] ** 2 + 5.5 ** 2)                      # what is slower than a stroke is steered out
        return np.fft.irfft(s, self.n)

    def wander(self, seed, hz=0.7):
        """Never quite the same: -1 to 1, slow."""
        r = np.random.default_rng(seed)
        top = max(1, round(hz * self.long))
        x = sum(r.normal() / (k ** 0.5) * np.sin(TAU * k * self.t / self.long + r.uniform(0, TAU)) for k in range(1, top + 1))
        return x / max(np.abs(x).max(), 1e-6)

    def at(self, t):
        x = t * FPS
        if self.round:
            x %= self.n
        i = min(int(x), self.n - 1)
        j, k = (i + 1) % self.n if self.round else min(i + 1, self.n - 1), x - int(x)
        return {n: float(v[i] * (1 - k) + v[j] * k) for n, v in self.own.items()}


class Strokes(Air):
    """strokes: (seconds, degrees either way) for each. lift: how high they are held on the average. plane: how far they also go forward and back.
    shut: how much the wing folds on its way up."""

    def __init__(self, strokes, lift=12, plane=12, shut=0.5, down=0.44, heavy=1.0, seed=1, loose=1.0):
        super().__init__(sum(s for s, _ in strokes), True)
        t, start = self.t, np.cumsum([0] + [s for s, _ in strokes])
        which = np.clip(np.searchsorted(start, t, "right") - 1, 0, len(strokes) - 1)
        u = (t - start[which]) / np.diff(start)[which]
        v = np.where(u < down, 0.5 * u / down, 0.5 + 0.5 * (u - down) / (1 - down))
        far = self.after(np.array([d for _, d in strokes], float)[which], 1.1, 1.0)
        mean = far.mean()
        going = smooth(np.minimum(far / 14, 1))                # 0: it only holds them out
        for s, late, seed_ in (("L", 0.0, 3), ("R", 0.011, 5)):
            own = 1 + 0.07 * self.wander(seed + seed_)
            raw = far * own * np.cos(TAU * v)
            up = self.after(np.roll(raw, round(late * FPS)), 5.0, 0.8) + lift + 2.5 * self.wander(seed + seed_ + 1)
            self.wing(s, up, plane, shut, going, max(mean, 6))
        w = np.minimum(self.speed((self.own["upL"] + self.own["upR"]) / 2), 0) ** 2
        push = w / max(w.mean(), 1e-6) if mean > 10 else np.ones(self.n)
        self.hangs(self.after((push - 1) * G * 0.62 * heavy, 6, 0.8), seed, loose)

    def wing(self, s, up, plane, shut, going, far):
        """All that the outer wing does follows from what the shoulder does."""
        w = self.speed(up)
        top = max(np.abs(w).max(), 40.0)
        air = -w * np.abs(w) / top ** 2                        # 1: down as fast as it goes
        rise = np.clip(w / top, 0, 1)
        held = 1 - going                                       # carried by it all the time: the ends stand up a little
        own = self.own
        own["up" + s] = up
        own["mid" + s] = self.after(0.62 * far * air + 9 * held, 3.4, 0.45)
        own["tip" + s] = self.after(0.95 * far * air + 12 * held, 2.3, 0.40)
        own["end" + s] = self.after(1.10 * far * air + 12 * held, 1.7, 0.38)
        own["shut" + s] = self.after(shut * going * smooth(rise * 1.5), 3.2, 0.75)
        own["fore" + s] = self.after(plane * w / top, 4.0, 0.7)
        own["twist" + s] = self.after(-0.42 * far * air, 4.5, 0.7)

    def hangs(self, push, seed, loose):
        """`push`: m/s² upwards on the body."""
        own, k = self.own, loose
        own["heave"] = self.thrown(push)
        own["surge"] = 0.4 * np.roll(own["heave"], round(0.05 * FPS))
        own["pitch"] = self.after(0.55 * push, 2.0, 0.6)
        own["roll"] = 5.0 * k * self.wander(seed + 20, 0.5)
        own["yaw"] = 3.0 * k * self.wander(seed + 21, 0.4)
        own["back"] = self.after(0.8 * push, 2.6, 0.5)
        own["look"] = self.after(16 * self.wander(seed + 22, 0.4), 2.0, 0.9)
        own["legL"], own["legR"] = self.after(-push, 1.35, 0.28), self.after(-push, 1.15, 0.28)
        own["armL"], own["armR"] = self.after(-push, 1.9, 0.30), self.after(-push, 1.7, 0.30)
        own["elbowL"], own["elbowR"] = self.after(own["armL"], 2.0, 0.35), self.after(own["armR"], 1.8, 0.35)
        last, side = push, self.wander(seed + 23, 0.6)
        for i in range(4):                                     # each joint of the tail comes after the one before it
            last, side = self.after(last, 1.9 - 0.25 * i, 0.42), self.after(side, 1.5, 0.5)
            own[f"tail{i + 1}"], own[f"side{i + 1}"] = -last, side


class Once(Strokes):
    """keys: for "up" and "shut" a curve each over the time, "push" what the air does to the body, m/s²."""

    def __init__(self, long, up, push, plane=10, far=26):
        Air.__init__(self, long, False)
        for s, late in (("L", 0.0), ("R", 0.012)):
            self.wing(s, self.after(np.array([up(max(0, q - late)) for q in self.t]), 4.5, 0.6), plane, 0.0, np.ones(self.n), far)
        self.hangs(self.after(np.array([push(q) for q in self.t]), 5, 0.7), 1, 0.0)

    def thrown(self, push):
        return np.zeros(self.n)

    def wander(self, seed, hz=0.7):
        return np.zeros(self.n)


class Trailing(Air):
    """Wings and a tail on one that goes on its feet: they weigh something, so they come after what the body under them does. `m`: a clip of recorded.py's."""

    def __init__(self, m, fold=-0.55):
        super().__init__(m.long, m.goes or bool(m.what["again"]))
        f = np.clip(np.asarray([m.clock(q) for q in self.t], float), 0, m.n)
        of = lambda c: np.interp(f, np.arange(len(m.body)), m.body[:, c]) / m.size
        turned = np.interp(f, np.arange(len(m.body)), np.degrees(np.arctan2(m.D["Chest"][:, 1, 0], m.D["Chest"][:, 0, 0])))
        up, side = of(2), of(0)
        up, side, own = up - up.mean(), side - side.mean(), self.own
        own["wings"] = np.clip(190 * (up - self.after(up, 1.9, 0.35)), -16, 16)
        own["lagL"], own["lagR"] = (np.clip(k * 0.8 * (turned - self.after(turned, q, 0.4)), -14, 14) for k, q in ((1, 1.6), (-1, 1.75)))
        last, wag = up, 100 * side + 0.8 * turned
        for i in range(1, 5):
            last, was = self.after(last, 1.8 - 0.2 * i, 0.4), wag
            wag = self.after(wag, 1.5, 0.45)
            own[f"tail{i}"], own[f"side{i}"] = np.clip(150 * (up - last), -14, 14), np.clip(was - wag + 0.25 * wag, -16, 16)
        self.fold, self.high = fold, 13.0 if m.pace > 4 else 0.0            # at a run its heels come up behind: the tail is held over them

    def on(self, a, t, much=1.0):
        q = self.at(t)
        for s, k in (("L", 1), ("R", -1)):
            w, o = q["wings"], -self.fold * much
            for b, y, z in (("1", -w * 0.6, 34 * o), ("2", w * 0.35, 12 * o)):
                a.turn(f"Wing{s}_{b}", "Y", k * y * much), a.turn(f"Wing{s}_{b}", "Z", k * (z + (q["lag" + s] if b == "1" else 0) * much))
            for i, b in enumerate("ABCD"):
                a.turn(f"Wing{s}_{b}1", "Y", k * (18 * o + 0.5 * w * much)), a.turn(f"Wing{s}_{b}1", "Z", k * (46 - 9 * i) * o)
        for i in range(1, 5):
            a.turn(f"Tail{i}", "X", (0.8 * q[f"tail{i}"] + self.high) * much), a.turn(f"Tail{i}", "Z", q[f"side{i}"] * much)
        return a
