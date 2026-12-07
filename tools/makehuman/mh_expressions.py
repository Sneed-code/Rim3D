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
    if not clips:
        print("[mh_expressions] no clips made")
        return 1
    out = {"comment": "MetaHuman's template emotion loops (MetaHumanCharacter plugin, used in Unreal only) solved to ARKit curves by "
                      "tools/makehuman/mh_expressions.py (docs/design/faces-mocap.md). Played by people with MetaHuman expressions ticked.",
           "fps": FPS, "channels": ARKIT, "clips": clips}
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(out, f)
    print(f"[mh_expressions] {len(clips)} clips -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
