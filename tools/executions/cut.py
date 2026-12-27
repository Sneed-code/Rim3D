"""Cuts the filmed pictures of the long spear execution (blowfilm.py --scene) into one film with the game's own sounds, each at its moment:

    python3 tools/executions/cut.py LIST OUT.mp4 [fps]

A line of LIST: folder|words on the picture|back, side or front (or the name of an act of acts.py)|first second|voice (Baseline_M)|seed|the second of the push, or -. The sounds are those of the
first film: a boot on the back, the stab, the slow push, the wet pull; breath, wordless pleading, pain and the last cry of the one on the ground."""
import glob, json, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from drive import FOOT_ON, FREE, IN, OUT, SET

REPO = os.path.normpath(os.path.dirname(os.path.abspath(__file__)) + "/../.."); RATE = 48000; CUES = {}
for f in glob.glob(REPO + "/data/defs/SoundCues/*.json"): CUES.update({d["defName"]: d for d in json.load(open(f))})


def takes(cue): return [f for k in ("ThirdParty", "Rim3D") for f in sorted(glob.glob(f"{REPO}/game/Content/{k}/Sounds/cues/{cue}/*.*")) if f.endswith((".wav", ".ogg", ".flac"))]


class Heard:
    def __init__(s, seed): s.rng = np.random.default_rng(seed); s.out, s.last = [], {}

    def play(s, t, cue, loud=1., longest=None):
        """One take, never the same twice running; says when it is over."""
        T = takes(cue)
        if not T: raise SystemExit("no takes of " + cue)
        k = s.rng.integers(len(T)); k = (k + 1) % len(T) if s.last.get(cue) == k else k; s.last[cue] = k
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", T[k], "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], capture_output=True).stdout; a = np.frombuffer(raw, "f4") * float(CUES.get(cue, {}).get("volume", 1.)) * loud
        if longest and len(a) > longest * RATE: a = a[:int(longest * RATE)] * np.minimum(1, np.arange(int(longest * RATE))[::-1] / (.12 * RATE))
        s.out.append((t, a)); return t + len(a) / RATE


def sounds(how, voice, seed, start, end, push):
    h = Heard(seed); cry = lambda t, kind, loud=1., most=None: h.play(t, f"Voice_{voice}_{kind}", loud, most)
    # the killer's steps: the walk up, the step round
    walk_end = (push - 1.0) if push is not None else -.15; t = walk_end
    while t > start + .1: h.play(t, "Step_Asphalt", 1.6); t -= .52
    if push is not None:
        free = cry(max(start + .2, push - 1.9), "Fear", .9, 1.2); h.play(push, "Exec_Knee", .8); cry(push + .06, "Hurt"); h.play(push + .85, "Exec_Body", .8)
        for k in (1.25, 1.75, 2.3, 2.85): h.play(push + k, "Step_Asphalt", 1.4)
        cry(push + 1.7, "Fear", .8, 1.2)
    else: cry(start + .5, "Fear", .8, 1.2)
    h.play(FOOT_ON - .05, "Exec_Knee"); free = cry(FOOT_ON + .02, "Hurt")
    cry(max(free + .15, 1.55), "Plead", 1., SET - .1 - max(free + .15, 1.55))
    for k in (1.9, 2.7, 3.2): h.play(k, "Exec_Grab", .35)          # cloth and hands on the ground as they struggle
    h.play(SET, "Exec_Stab"); free = cry(SET + .05, "Pain"); h.play(SET + .55, "Exec_Push", .9); free = cry(max(free + .1, IN + .1), "Pain", .95); cry(max(free + .1, 6.0), "Hurt", .7, OUT - max(free + .1, 6.0) if OUT - max(free + .1, 6.0) > .25 else .25)
    h.play(5.55, "Exec_Push", .55); h.play(OUT, "Exec_Pull"); cry(OUT + .12, "Last"); h.play(FREE + .02, "Exec_Pull", .6); h.play(FREE + .35, "Exec_Body", .35); h.play(8.2, "Step_Asphalt", 1.4)
    return [(t - start, a) for t, a in h.out if start <= t < end]


def swish(rng, secs, loud=.5):
    """The air round a swung weapon; the game has its own."""
    n = int(secs * RATE); x = np.fft.rfft(rng.normal(size=n)); f = np.fft.rfftfreq(n, 1 / RATE); x *= np.exp(-.5 * (np.log(np.maximum(f, 1) / 620.) / .55) ** 2); y = np.fft.irfft(x, n); u = np.linspace(0, 1, n); y *= u ** 2.2 * np.minimum(1, (1 - u) / .12); return (y / np.abs(y).max() * loud).astype("f4")


def act_sounds(name, voice, seed, start, end):
    """The executions of acts.py: hands on the collar, begging, the blow, the body and the loose head coming down."""
    import acts
    h = Heard(seed); cry = lambda t, kind, loud=1., most=None: h.play(t, f"Voice_{voice}_{kind}", loud, most); a = acts.ACTS[name]; hit = acts.keys(name)[2]["hit"]; G = acts.GRAB; head = a["victim"] == "knees"
    cry(.1, "Fear", .8, G - .15); h.play(G - .05, "Exec_Grab"); free = cry(G + .05, "Hurt"); h.play(1.35, "Exec_Body", .45); h.play(acts.HELD[a["victim"]] + .1, "Exec_Grab", .4)
    for t in (.28, 2.45, 2.85): h.play(t, "Step_Asphalt", 1.1)
    free = cry(max(free + .1, 1.7), "Plead", 1., hit - .35 - max(free + .1, 1.7))
    if hit - .3 - free > .5: cry(free + .15, "Fear", .9, hit - .15 - free)
    h.out.append((hit - .30, swish(h.rng, .34 if a["swing"] == "LowSweep" else .40)))
    if head: h.play(hit - .01, "Exec_Sever"); h.play(hit + .02, "Exec_Neck", .8); h.play(hit + .62, "Exec_Knee", .7); h.play(hit + .80, "Exec_Body", .8)
    else: h.play(hit - .01, "Exec_Skull"); h.play(hit + .02, "Exec_Bone", .8); h.play(hit + .28, "Exec_Body", .5)
    h.play(a["begin"] + a["length"] - .15, "Step_Asphalt", 1.); return [(t - start, x) for t, x in h.out if start <= t < end]


def kneel_sounds(name, voice, seed, start, end):
    """The executions of kneel.py: the knee or foot on the back, the grip in the hair or at the collar, every stroke and blow, the voice weaker each time."""
    import kneel
    h = Heard(seed); cry = lambda t, kind, loud=1., most=None: h.play(t, f"Voice_{voice}_{kind}", loud, most); a = kneel.ACTS[name]; hit = a["hit"]; B = a.get("blows", ()); down = a["down"][1] if "down" in a else .72 if name == "axe1" else 1.25
    for t in (.25, .7): h.play(t, "Step_Asphalt", 1.1)
    cry(.1, "Fear", .8, down - .2 if name != "fists" else .6); h.play(down, "Exec_Knee")
    if name == "fists": h.play(.8, "Exec_Grab"); free = cry(.95, "Hurt"); h.play(1.5, "Exec_Body", .7); cry(max(free + .1, 1.9), "Plead", 1., B[0] - .1 - max(free + .1, 1.9))
    else: free = cry(down + .03, "Hurt", 1., .7)
    if name == "slash1":
        h.play(1.4, "Exec_Grab"); free = cry(max(free, 1.6), "Plead", 1., 2.5 - max(free, 1.6)); h.play(2.55, "Exec_Throat", .8); cry(2.6, "Pain", 1., 1.1)
        for i, t in enumerate((2.75, 3.2, 3.65, 4.1)): h.play(t, "Exec_Saw", .9)
        cry(3.75, "Last", .7, .7); h.play(hit - .02, "Exec_Neck", .9); h.play(hit + .02, "Exec_Sever", .7); h.play(hit + .3, "Exec_Body", .5); h.play(5.3, "Step_Asphalt", 1.); h.play(6.6, "Exec_Toss"); h.play(7.35, "Exec_Knee", .6); h.play(7.7, "Exec_Knee", .3)
    for i, b in enumerate(B):
        last = i == len(B) - 1; h.out.append((b - .24, swish(h.rng, .27, .30 if name == "fists" else .42)))
        h.play(b - .01, {"axe1": "Exec_Sever" if last else "Exec_Chop", "blunt1": "Exec_Skull", "fists": "Exec_Punch"}[name], 1. if last else .85)
        if last: h.play(b + .02, {"axe1": "Exec_Neck", "blunt1": "Exec_Bone", "fists": "Exec_Bone"}[name], .8); h.play(b + .3, "Exec_Body", .5); name != "axe1" and cry(b + .05, "Last", .6)
        else: cry(b + .05, "Pain" if i == 0 else "Hurt", 1. - .16 * i, B[i + 1] - b - .15)
    if name == "axe1": h.play(hit + .5, "Exec_Knee", .5)
    h.play(a["length"] - .5, "Step_Asphalt", 1.); return [(t - start, x) for t, x in h.out if start <= t < end]


def main():
    rows = [x.rstrip("\n").split("|") for x in open(sys.argv[1]) if x.strip()]; fps = int(sys.argv[3]) if len(sys.argv) > 3 else 24; at, track, font = 0., [], ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 22)
    size = Image.open(sorted(glob.glob(rows[0][0] + "/*.jpg"))[0]).size; tmp = tempfile.mkdtemp(); enc = subprocess.Popen(["ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % size, "-r", str(fps), "-i", "-", "-c:v", "libx264", "-crf", "19", "-preset", "medium", "-pix_fmt", "yuv420p", tmp + "/v.mp4"], stdin=subprocess.PIPE)
    for folder, words, how, start, voice, seed, push in rows:
        files = sorted(glob.glob(folder + "/*.jpg")); start = float(start); secs = len(files) / fps; track += [(at + t, a) for t, a in (sounds(how, voice, int(seed), start, start + secs, None if push == "-" else float(push)) if how in ("back", "front", "side") else (kneel_sounds if how in ("slash1", "blunt1", "axe1", "fists") else act_sounds)(how, voice, int(seed), start, start + secs))]
        tag = Image.new("RGBA", size); d = ImageDraw.Draw(tag); w = d.textlength(words, font=font); d.rounded_rectangle((18, 16, 38 + w, 52), 6, fill=(0, 0, 0, 150)); d.text((28, 21), words, font=font, fill=(255, 255, 255, 235))
        for f in files: im = Image.open(f).convert("RGB"); im.paste(tag, (0, 0), tag); enc.stdin.write(im.tobytes())
        at += secs; print(words, round(at, 1), flush=True)
    enc.stdin.close(); enc.wait(); mix = np.zeros(int((at + 1) * RATE), "f4")
    for t, a in track: i = int(t * RATE); a = a[:len(mix) - i]; mix[i:i + len(a)] += a * .8
    mix = np.tanh(mix * 1.1); wind = np.random.default_rng(1).normal(size=len(mix)).astype("f4"); k = np.exp(-np.arange(600) / 120.); wind = np.convolve(wind, k / k.sum(), "same") * .02
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", tmp + "/v.mp4", "-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i", "-", "-c:v", "copy", "-c:a", "aac", "-b:a", "160k", "-shortest", "-movflags", "+faststart", sys.argv[2]], input=np.stack([mix + wind] * 2, 1).astype("f4").tobytes()); print("film", round(at, 1), "s", os.path.getsize(sys.argv[2]) // 1000, "KB")


if __name__ == "__main__": main()
