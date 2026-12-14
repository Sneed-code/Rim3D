"""Turns MetaHuman's own emotion animations into ARKit curves for our faces: assets/face_mocap/mh_clips.json
(docs/design/faces-mocap.md, "MetaHuman expressions"; Unreal PawnFaceMocap.cpp reads it beside clips.json).

    python tools/makehuman/mh_expressions.py game/Saved/MetaHumanDump/expressions.json [--out assets/face_mocap/mh_clips.json]

The input is the MetaHumanDump commandlet's: MetaHuman's template expression loops (anger, fear, happy, sad, surprise,
two takes each) as MetaHuman face-control curves sampled at 30 fps, and MetaHuman's ARKit mapping pose asset, which says
for each of ARKit's 52 shapes which face controls it moves and how far. Every frame of a loop is solved back to the 52
ARKit weights (0..1) that best rebuild its controls through that mapping (least squares with each weight kept in 0..1,
by coordinate descent), lightly smoothed, and stored as clips.json stores them (a byte per curve per frame, base64).
Emotions are "mh_<emotion>" so a person with "MetaHuman expressions" ticked plays them instead of the capture's.
"""
import argparse
import base64
import json
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from face_mocap import ARKIT, FPS, canonical, pack  # noqa: E402

# MetaHuman's loop folders (Expression_Loops/<Name><take>) to the game's emotion names.
EMOTION_OF = {"anger": "anger", "angry": "anger", "fear": "fear", "happy": "happiness", "sad": "sadness", "surprise": "surprise"}


def emotion_of(path):
    if "/Technical_Loops/Idle/" in path:
        return "neutral"  # MetaHuman's idle face: breathing, blinks, glances
    m = re.search(r"Expression_Loops/([A-Za-z]+?)[AB]?/", path)
    if not m:
        return None
    return EMOTION_OF.get(m.group(1).lower())


# More MetaHuman expressions (sneed 2026-12-10: "got more emotions from metahuman you can add?"): MetaHuman ships only
# the five emotion loops and the idle, but also a held peak pose of each emotion (Facial_Poses, stronger than the loops)
# and a face range-of-motion take (Technical_Loops/FaceROM) that passes through more faces: a laugh, a warm smile, a
# lopsided smirk, a kiss, a scowl, disgust, a sceptical brow and a wince. Each is held as a 3 s clip (one blink in it
# unless the eyes are already shut), emotion "mh_<name>", listed in the creator after the loops (SmokeTestCreator
# CreatorMhEmotions). Frames are those of the FaceROM take as dumped (30 fps), found at its activity peaks.
HELD = [
    ("mh_fury", "Facial_Poses/Anger/", 1),
    ("mh_terror", "Facial_Poses/Fear/", 1),
    ("mh_joy", "Facial_Poses/Happy/", 1),
    ("mh_grief", "Facial_Poses/Sad/", 1),
    ("mh_astonished", "Facial_Poses/Surprise/", 1),
    ("mh_laugh", "FaceROM/mhc_mh001_fmn_rom_face.", 44),
    ("mh_smile", "FaceROM/mhc_mh001_fmn_rom_face.", 469),
    ("mh_smirk", "FaceROM/mhc_mh001_fmn_rom_face.", 640),
    ("mh_kiss", "FaceROM/mhc_mh001_fmn_rom_face.", 820),
    ("mh_scowl", "FaceROM/mhc_mh001_fmn_rom_face.", 1205),
    ("mh_disgust", "FaceROM/mhc_mh001_fmn_rom_face.", 1302),
    ("mh_sceptical", "FaceROM/mhc_mh001_fmn_rom_face.", 361),
    ("mh_wince", "FaceROM/mhc_mh001_fmn_rom_face.", 537),
]
HELD_FRAMES = 90
HELD_BLINK = (56, 64)   # frames of the blink in a held clip: closing to 64, the middle shut


def held_clip(w, frames=HELD_FRAMES, blink=HELD_BLINK):
    """A held pose (52 ARKit weights) as a clip: the pose every frame, ramping in over the first 6 frames from a calm
    face's share of it (so a clip's loop point is soft), with one blink unless the pose's eyes are already half shut."""
    F = np.repeat(np.asarray(w, dtype=float)[None, :], frames, axis=0)
    ease = np.clip(np.arange(frames) / 6.0, 0.0, 1.0)
    F *= (0.85 + 0.15 * ease)[:, None]
    bl, br = ARKIT.index("eyeBlinkLeft"), ARKIT.index("eyeBlinkRight")
    if max(w[bl], w[br]) < 0.4:
        a, b = blink
        mid = (a + b) / 2.0
        shut = np.clip(1.0 - np.abs(np.arange(frames) - mid) / ((b - a) / 2.0), 0.0, 1.0)
        for j in (bl, br):
            F[:, j] = np.maximum(F[:, j], shut)
    return F


def solve(A, y, w0=None, sweeps=60):
    """min |A w - y|^2 with 0 <= w <= 1, by coordinate descent (A: controls x 52)."""
    n = A.shape[1]
    w = np.zeros(n) if w0 is None else w0.copy()
    col2 = (A * A).sum(axis=0)
    r = y - A @ w
    for _ in range(sweeps):
        for j in range(n):
            if col2[j] <= 1e-12:
                continue
            old = w[j]
            new = min(1.0, max(0.0, old + A[:, j] @ r / col2[j]))
            if new != old:
                r -= A[:, j] * (new - old)
                w[j] = new
    return w


def mapping(data):
    poses = data["poses"]
    controls = [c.lower() for c in poses["curves"]]  # the animations' curve names come lower case
    rows = {}
    default = np.array(poses["poses"].get("Default", [0.0] * len(controls)), dtype=float)
    for name, values in poses["poses"].items():
        a = canonical(name)
        if a:
            rows[a] = np.array(values, dtype=float) - default
    missing = [a for a in ARKIT if a not in rows]
    A = np.stack([rows.get(a, np.zeros(len(controls))) for a in ARKIT], axis=1)  # controls x 52
    # A control no ARKit shape moves tells nothing; leave it out.
    used = np.abs(A).sum(axis=1) > 1e-6
    return [c for c, u in zip(controls, used) if u], A[used], missing


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dump")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "face_mocap", "mh_clips.json"))
    args = ap.parse_args(argv)
    with open(args.dump, encoding="utf-8") as f:
        data = json.load(f)
    controls, A, missing = mapping(data)
    print(f"[mh_expressions] mapping: {len(controls)} controls, ARKit shapes missing: {missing}")
    clips = []
    for anim in data["anims"]:
        emotion = emotion_of(anim["path"])
        if not emotion:
            continue
        curves = {k.lower(): v for k, v in anim["curves"].items()}
        have = [c for c in controls if c in curves]
        if len(have) < 20:
            continue  # the body-only twin of a loop
        # A control the animation has no curve for stays at rest (0).
        Ah = A
        Y = np.array([curves.get(c, [0.0] * anim["frames"]) for c in controls], dtype=float)  # controls x frames
        frames = []
        w = None
        for t in range(Y.shape[1]):
            w = solve(Ah, Y[:, t], w)
            frames.append(w.copy())
        F = np.array(frames)
        # Light smoothing over three frames (the solve can flicker between near-equal shapes).
        if len(F) > 2:
            F[1:-1] = 0.25 * F[:-2] + 0.5 * F[1:-1] + 0.25 * F[2:]
        err = float(np.sqrt(np.mean((Ah @ F.T - Y) ** 2)))
        print(f"[mh_expressions] {anim['name']} -> mh_{emotion}: {len(F)} frames, {len(have)} controls, rms error {err:.3f}, "
              f"peak {', '.join(f'{ARKIT[j]} {F[:, j].max():.2f}' for j in np.argsort(-F.max(axis=0))[:5])}")
        clips.append({"name": anim["name"], "emotion": "mh_" + emotion, "frames": len(F), "data": pack(F.tolist())})
    for emotion, where, frame in HELD:
        anim = next((a for a in data["anims"] if where in a["path"] and len(a["curves"]) >= 20), None)
        if anim is None:
            print(f"[mh_expressions] {emotion}: no animation at {where}")
            continue
        curves = {k.lower(): v for k, v in anim["curves"].items()}
        y = np.array([curves.get(c, [0.0] * anim["frames"])[min(frame, anim["frames"] - 1)] for c in controls], dtype=float)
        # The held poses set the tongue's controls (resting low in the open mouth), which the ARKit mapping only has as
        # tongueOut: left out, so no pose sticks its tongue out.
        y[[i for i, c in enumerate(controls) if "tongue" in c]] = 0.0
        w = solve(A, y)
        w[ARKIT.index("tongueOut")] = 0.0
        print(f"[mh_expressions] {anim['name']} frame {frame} -> {emotion} (held): "
              f"{', '.join(f'{ARKIT[j]} {w[j]:.2f}' for j in np.argsort(-w)[:5])}")
        clips.append({"name": f"{anim['name']}_{frame}", "emotion": emotion, "frames": HELD_FRAMES, "data": pack(held_clip(w).tolist())})
    if not clips:
        print("[mh_expressions] no clips made")
        return 1
    out = {"comment": "MetaHuman's template emotion loops (MetaHumanCharacter plugin, used in Unreal only) solved to ARKit curves by "
                      "tools/makehuman/mh_expressions.py (docs/design/faces-mocap.md), and held poses from its Facial_Poses and FaceROM "
                      "takes (HELD). Played by people with MetaHuman expressions ticked.",
           "fps": FPS, "channels": ARKIT, "clips": clips}
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(out, f)
    print(f"[mh_expressions] {len(clips)} clips -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
