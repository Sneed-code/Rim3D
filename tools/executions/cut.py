"""Cuts what film.py and shots.py made into one film with the game's own sounds, each where the game plays it (soundExecution, Sound.cpp):
python3 cut.py LIST OUT.mp4 [fps]. A line of LIST: folder|move|words on the picture|voice (Baseline_F)|seed. The seed picks the takes and whether they beg."""
import glob, json, os, re, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont

REPO = os.path.normpath(os.path.dirname(os.path.abspath(__file__)) + "/../.."); RATE = 48000; CUES = {}
for f in glob.glob(REPO + "/data/defs/SoundCues/*.json"): CUES.update({d["defName"]: d for d in json.load(open(f))})
RULES = json.load(open(REPO + "/data/defs/Rules/ExecutionRules.json"))[0]; MOVES = {m["name"]: m for m in json.load(open(REPO + "/data/defs/Rules/ExecutionMoves.json"))[0]["moves"]}


def takes(cue): return sorted(glob.glob(f"{REPO}/game/Content/ThirdParty/Sounds/cues/{cue}/*.*") + glob.glob(f"{REPO}/game/Content/Rim3D/Sounds/cues/{cue}/*.*"))


def heard(cue, rng):
    t = [f for f in takes(cue) if f.endswith((".wav", ".ogg", ".flac"))]
    if not t: print("no takes:", cue); return np.zeros(1)
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", t[rng.integers(len(t))], "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], capture_output=True).stdout; return np.frombuffer(raw, "f4") * float(CUES.get(cue, {}).get("volume", 1.))


def sounds(move, voice, seed, seconds):
    """(when, what) of one move, by the rules' own lists."""
    rng = np.random.default_rng(seed); out = []; sex = "F" if voice.endswith("_F") else "M"; free = 0.
    def cry(t, kind):
        nonlocal free
        if t < free: return
        a = heard(f"Voice_{voice}_{kind}", rng); out.append((t, a)); free = t + len(a) / RATE * .8
    if move not in MOVES: out.append((.35, heard("Exec_Grab", rng))); cry(.5, "Fear"); return out
    long = move.endswith("Long"); kills = next((b["at"] for b in MOVES[move]["beats"] if b.get("kill")), 1e9)
    if seed % 5 != 4: cry(.05 if long else .0, "Plead")
    for b in MOVES[move]["beats"]:
        t, c = b["at"], b["cue"]
        for q in RULES["sounds"].get(c, []): out.append((t, heard(q, rng)))
        # A voice is cut short by the blow that ends it.
        if b.get("kill"):
            out[:] = [(s, a[:int((t - s) * RATE)] * np.minimum(1, np.arange(int((t - s) * RATE))[::-1] / 1200) if a is not None and s < t < s + len(a) / RATE and c in RULES["mute"] else a) for s, a in out]; free = 0.
            if c not in RULES["mute"]: cry(t + .03, "Last")
        elif t < kills and c in RULES["cries"] and rng.random() < RULES["criesFemale" if sex == "F" else "criesMale"]: free = min(free, t + .3); cry(t + .04, "Pain")
    if long:  # what is left of the wait is filled by the one who begs
        t = free + .25
        while seed % 5 != 4 and t < min(kills, seconds) - .5: cry(t, "Plead" if rng.random() < .7 else "Fear"); t = free + .35
    return out


def main():
    rows = [x.rstrip("\n").split("|") for x in open(sys.argv[1]) if x.strip()]; fps = int(sys.argv[3]) if len(sys.argv) > 3 else 24; at = 0.; mix = np.zeros((1, 1)); sound = []; font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 22)
    size = Image.open(sorted(glob.glob(rows[0][0] + "/full/*.jpg"))[0]).size; tmp = tempfile.mkdtemp(); enc = subprocess.Popen(["ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % size, "-r", str(fps), "-i", "-", "-c:v", "libx264", "-crf", "19", "-preset", "medium", "-pix_fmt", "yuv420p", tmp + "/v.mp4"], stdin=subprocess.PIPE)
    for folder, move, words, voice, seed in rows:
        files = sorted(glob.glob(folder + "/full/*.jpg")); secs = len(files) / fps; sound += [(at + t, a) for t, a in sounds(move, voice, int(seed), secs)]
        tag = Image.new("RGBA", size); d = ImageDraw.Draw(tag); w = d.textlength(words, font=font); d.rounded_rectangle((18, 16, 38 + w, 52), 6, fill=(0, 0, 0, 150)); d.text((28, 21), words, font=font, fill=(255, 255, 255, 235))
        for f in files: im = Image.open(f).convert("RGB"); im.paste(tag, (0, 0), tag); enc.stdin.write(im.tobytes())
        at += secs; print(words, round(at, 1), flush=True)
    enc.stdin.close(); enc.wait(); mix = np.zeros(int((at + 1) * RATE), "f4")
    for t, a in sound: i = int(t * RATE); a = a[:len(mix) - i]; mix[i:i + len(a)] += a * .8
    mix = np.tanh(mix * 1.1); wind = np.random.default_rng(1).normal(size=len(mix)).astype("f4"); k = np.exp(-np.arange(600) / 120.); wind = np.convolve(wind, k / k.sum(), "same") * .02; stereo = np.stack([mix + wind, mix + wind], 1)
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", tmp + "/v.mp4", "-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i", "-", "-c:v", "copy", "-c:a", "aac", "-b:a", "160k", "-shortest", "-movflags", "+faststart", sys.argv[2]], input=stereo.astype("f4").tobytes()); print("film", round(at, 1), "s", os.path.getsize(sys.argv[2]) // 1000, "KB")


main()
