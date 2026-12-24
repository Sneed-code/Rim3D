#!/usr/bin/env python3
"""Cuts the living soundscape's recordings (docs/design/soundscape.md) into game/Content/Rim3D/Sounds/cues/<Cue>/<n>.wav.

assets/sound_ambience.json lists every recording (where it is from, its author and licence) and which part of it each cut
uses. The cuts are in Git; run this only to change them:

  python tools/sounds/ambience.py --raw FOLDER          download what FOLDER lacks, cut everything, rewrite the credits
  python tools/sounds/ambience.py --raw FOLDER --only Amb_River

Loops are made seamless: the end crosses into the beginning with equal power, so the wrap can't be heard. Needs ffmpeg and
numpy. Wikimedia asks for slow downloads: one at a time, and it waits as long as it is told to.
"""
import argparse, json, subprocess, sys, time, urllib.error, urllib.request, wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "assets" / "sound_ambience.json"
SOUNDS = ROOT / "game" / "Content" / "Rim3D" / "Sounds"
RATE = 32000
CROSS = 3.0  # seconds a loop's end crosses into its beginning
HEAD = "== The living soundscape (cut by tools/sounds/ambience.py from assets/sound_ambience.json) =="


def fetch(url, out):
    for _ in range(4):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "game-asset-fetch/1.0 (python-urllib)"})
            out.write_bytes(urllib.request.urlopen(request, timeout=120).read())
            time.sleep(3)
            return
        except urllib.error.HTTPError as e:
            if e.code != 429:
                raise
            time.sleep(int(e.headers.get("Retry-After") or 30) + 1)
    raise SystemExit("could not download " + url)


def decode(path, start, seconds, filters):
    chain = list(filters) + ["aresample=%d" % RATE]
    args = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-ss", str(start), "-t", str(seconds), "-i", str(path),
            "-af", ",".join(chain), "-ac", "1", "-f", "f32le", "-"]
    return np.frombuffer(subprocess.run(args, check=True, capture_output=True).stdout, dtype=np.float32).astype(np.float64)


def seamless(x):
    n = int(CROSS * RATE)
    t = np.linspace(0.0, np.pi / 2, n)
    body = x[:-n].copy()
    body[:n] = body[:n] * np.sin(t) + x[-n:] * np.cos(t)
    return body


def level(x, target, loop):
    """Loops to a loudness (their loud passages' RMS), one-shots to a peak; never clipped."""
    if loop:
        block = x[:len(x) // 3200 * 3200].reshape(-1, 3200)
        now = 10 * np.log10(np.percentile(np.mean(block * block, axis=1), 75) + 1e-12)
        x = x * 10 ** ((target - now) / 20)
        over = np.abs(x) > 0.7  # a rare spike (a drop on the microphone) is rounded off, not the whole loop turned down
        x[over] = np.sign(x[over]) * (0.7 + 0.25 * np.tanh((np.abs(x[over]) - 0.7) / 0.25))
        return x
    return x * (10 ** (target / 20) / (np.abs(x).max() + 1e-9))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--raw", required=True)
    ap.add_argument("--only")
    a = ap.parse_args()
    raw = Path(a.raw)
    raw.mkdir(parents=True, exist_ok=True)
    data = json.loads(LIST.read_text(encoding="utf-8"))
    credits = [HEAD]
    for cue, cuts in data["cues"].items():
        for i, cut in enumerate(cuts, 1):
            src = data["recordings"][cut["from"]]
            part = "%g to %g s" % (cut["start"], cut["start"] + cut["seconds"])
            credits.append("cues/%s/%d.wav | %s (%s) | %s | %s | %s" % (cue, i, src["what"], part, src["author"], src["licence"], src["page"]))
            if a.only and a.only != cue:
                continue
            path = raw / src["file"]
            if not path.exists():
                if "package" in src:  # Freesound recordings that come inside an Ubuntu package
                    raise SystemExit("put %s in %s: it is in %s" % (src["file"], raw, src["package"]))
                fetch(src["url"], path)
            loop = cut.get("loop", True)
            x = decode(path, cut["start"], cut["seconds"], cut.get("filters", []))
            if loop:
                x = seamless(x)
            else:
                n = int(0.01 * RATE)
                x[:n] *= np.linspace(0, 1, n)
                n = min(len(x) // 2, int(cut.get("fade", 0.15) * RATE))
                x[-n:] *= np.linspace(1, 0, n)
            x = level(x, cut.get("level", -24.0 if loop else -3.0), loop)
            out = SOUNDS / "cues" / cue
            out.mkdir(parents=True, exist_ok=True)
            with wave.open(str(out / ("%d.wav" % i)), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
            print("%s/%d.wav %.1f s, peak %.1f dB" % (cue, i, len(x) / RATE, 20 * np.log10(np.abs(x).max() + 1e-9)))
    page = SOUNDS / "CREDITS.txt"
    text = page.read_text(encoding="utf-8")
    before = text.split(HEAD)[0].rstrip() + "\n\n"
    page.write_text(before + "\n".join(credits) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
