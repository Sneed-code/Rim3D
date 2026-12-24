"""The sound of a filmed fight, from the same log: python3 filmsound.py <clip.json> <sounds folder> <gun sounds folder> <out.wav>

Each machine's own loop follows its speed and distance (level, air, Doppler, left and right); shots, torn-off plates, failing
motors and crashes come from events.json, which replay.py writes. The cues are the ones the game plays.
"""
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

SR = 48000
clip, own, guns, out = json.load(open(sys.argv[1])), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4]
defs = {d["defName"]: d for d in json.load(open(Path(__file__).resolve().parents[2] / "data/defs/Things/Robots.json"))}
cues = {c["defName"]: c for c in json.load(open(Path(__file__).resolve().parents[2] / "data/defs/SoundCues/Robots.json"))}
log = [json.loads(s) for s in open(clip["log"])][clip["from"]:clip["from"] + clip["steps"]]
ev = json.load(open(Path(clip["out"]) / "events.json"))
every = clip.get("every", 1)
eyes = np.array(ev["eyes"])
seconds = len(eyes) * every / 30
n = int(seconds * SR)
mix = np.zeros((n + 6 * SR, 2))
rng = np.random.default_rng(3)


def wavs(cue):
    d = own / cue if (own / cue).exists() else guns / cue
    got = []
    for p in sorted(d.glob("*.wav")):
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(p), "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True).stdout
        got.append(np.frombuffer(raw, np.float32).astype(float))
    return got


bank = {}


def take(cue):
    if cue not in bank:
        bank[cue] = wavs(cue)
        if not bank[cue]:
            print("no sound", cue)
    return bank[cue]


def ear(t, xyz):
    """Distance to the camera and how far right of its middle (-1..1), at sim seconds t."""
    e = eyes[np.minimum((t * 30 / every).astype(int), len(eyes) - 1)]
    d = xyz - e[:, :3]
    far = np.sqrt((d ** 2).sum(1))
    right = (d[:, 0] * np.sin(e[:, 3]) - d[:, 1] * np.cos(e[:, 3])) / np.maximum(far, .5)
    return far, right


def lay(x, at, far, right, level):
    a = int((at + far / 343) * SR)
    if a >= n:
        return
    x = x * level
    pan = np.array([np.sqrt(.5 * (1 - .8 * right)), np.sqrt(.5 * (1 + .8 * right))])
    x = x[:len(mix) - a]
    mix[a:a + len(x)] += x[:, None] * pan


for mid, name in clip["machines"].items():
    sound = defs[name]["visual"]["sound"]
    rows = np.array([next(q for q in r["m"] if str(q[0]) == mid) for r in log if any(str(q[0]) == mid for q in r["m"])], float)
    ts = np.arange(len(rows)) / 30
    t = np.arange(n) / SR
    col = lambda i: np.interp(t, ts, rows[:, i])
    far, right = ear(ts[:len(rows)], rows[:, 1:4])
    far_, right_ = np.interp(t, ts, far), np.interp(t, ts, right)
    cue = cues[sound["loop"]]
    x = take(sound["loop"])[0]
    air = "rotor" in defs[name]["aircraft"]
    speed = np.interp(t, ts, np.convolve(np.hypot(rows[:, 15], rows[:, 16]), np.ones(9) / 9, "same"))
    top = defs[name]["aircraft"]["maxSpeed"]
    spin = col(9)
    lean = np.interp(t, ts, np.convolve(np.hypot(rows[:, 5], rows[:, 6]), np.ones(9) / 9, "same"))
    if air:       # the motors work harder the more it leans
        pitch, loud = .35 + .6 * spin + .12 * lean / 35 + .05 * speed / top, spin ** 1.5 * (.75 + .25 * lean / 35)
    else:
        pitch, loud = .7 + .45 * np.minimum(1, speed / top), np.minimum(1, speed / top * 1.6) ** .7
    alive = rows[:, 13] < 6
    end = np.interp(t, ts, np.convolve(alive, np.ones(5) / 5, "same"))
    # Doppler and travel time together: the ear hears where the machine was
    heard = t - far_ / 343
    phase = np.interp(heard, t, np.cumsum(pitch) / SR, left=0) * SR
    y = np.interp(phase % (len(x) - 1), np.arange(len(x)), x) * np.interp(heard, t, loud * end, left=0)
    near = cue["near"]
    y *= cue["volume"] * near / np.maximum(near, far_) * np.exp(-far_ / 260) * 1.3
    mix[:n, 0] += y * np.sqrt(.5 * (1 - .8 * right_))
    mix[:n, 1] += y * np.sqrt(.5 * (1 + .8 * right_))

last = {}
for f, mid, what, x, y, z in ev["events"]:
    if str(mid) not in clip["machines"]:
        continue
    at = f * every / 30
    d, r = ear(np.array([at]), np.array([[x, y, z]], float))
    d, r = float(d[0]), float(r[0])
    sound = defs[clip["machines"][str(mid)]]["visual"]["sound"]
    cue = {"shot": sound.get("shot"), "part": sound.get("partOff"), "fail": sound.get("fail"), "crash": sound.get("crash")}[what]
    if not cue or not take(cue):
        continue
    if what == "shot" and at - last.get(mid, -1) < .045:
        continue
    last[mid] = at
    c = cues.get(cue, {"volume": .8, "near": 6})
    lay(take(cue)[rng.integers(len(take(cue)))], at, d, r, c["volume"] * c["near"] / max(c["near"], d) * (1 if what != "shot" else .85))

wind = np.cumsum(rng.normal(size=(n, 2)), 0)      # outdoors is never silent
wind -= np.apply_along_axis(lambda q: np.convolve(q, np.ones(2400) / 2400, "same"), 0, wind)
mix = mix[:n]
mix += wind / np.abs(wind).max() * .012
mix = np.tanh(mix * float(clip.get("gain", 1.0)))
m = int(.03 * SR)
mix[:m] *= np.linspace(0, 1, m)[:, None]
mix[-m:] *= np.linspace(1, 0, m)[:, None]
subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "f32le", "-ar", str(SR), "-ac", "2", "-i", "-", out], input=mix.astype(np.float32).tobytes(), check=True)
print("FILMSOUND", out, round(seconds, 2), "s, peak", round(float(np.abs(mix).max()), 2), "rms", round(float(np.sqrt((mix ** 2).mean())), 3))
