"""The races' voices (docs/design/voices.md): none ends abruptly, sounds thin or beats like a machine, and the fault finder finds those that do."""
import json
import sys
import unittest
import wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "sounds"))
import voices  # noqa: E402


def load(path):
    with wave.open(str(path), "rb") as w:
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2") / 32768.0
        return voices.resample_poly(x, voices.RATE // 8000, w.getframerate() // 8000)


def look(path):
    return ["%s/%s: %s" % (path.parent.name, path.name, f) for f in voices.faults(load(path))]


class Voices(unittest.TestCase):
    def test_every_sound_is_whole(self):
        cues = json.loads(voices.CUES.read_text(encoding="utf-8"))
        files = []
        for cue in cues:
            made = sorted((voices.SOUNDS / "cues" / cue["defName"]).glob("*.wav"))
            self.assertGreaterEqual(len(made), 3, cue["defName"])
            files += made
        with ProcessPoolExecutor(4) as pool:
            bad = [line for lines in pool.map(look, files, chunksize=16) for line in lines]
        self.assertEqual(bad, [])

    def test_women_are_made_from_women(self):
        """sneed, 2026-12-25: an egg-laying harpy sounded "like a guy doing it": a man's grunts, played faster."""
        takes = json.loads(voices.LIST.read_text(encoding="utf-8"))

        def sources(take):
            return [take["from"]] if "parts" not in take else [s for part in take["parts"] for s in sources(part)]

        used = {sex: {s for pool in pools.values() for take in pool for s in sources(take)} for sex, pools in takes["human"].items()}
        self.assertEqual(sorted(used["female"] & used["male"]), [])
        self.assertNotIn('"sex"', json.dumps(takes["human"]))

    def test_faults_are_found(self):
        rng = np.random.default_rng(1)
        t = np.arange(voices.RATE) / voices.RATE
        hum = sum(np.sin(2 * np.pi * 180 * k * t) / k for k in range(1, 8)) * (1 + 0.1 * voices.flutter(len(t), 6, rng))
        fade = np.exp(-6 * t)
        self.assertEqual(voices.faults(hum * fade), [])
        self.assertTrue(any("ends" in f for f in voices.faults(hum)))
        cut = np.where(t < 0.4, hum, 0) + 1e-5 * rng.normal(size=len(t))
        self.assertTrue(any("drops" in f for f in voices.faults(cut)))
        self.assertTrue(any("thin" in f for f in voices.faults(rng.normal(size=len(t)) * fade)))
        self.assertTrue(any("beats" in f for f in voices.faults(hum * fade * (1 + 0.9 * np.sin(2 * np.pi * 34 * t)))))


if __name__ == "__main__":
    unittest.main()
