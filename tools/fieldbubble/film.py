"""A film of the force field round somebody, drawn by the game's own shader over a still picture: python3 film.py <scene.npz> <out.mp4 or .png> <script.json>

scene.npz (tools/shieldbelt/look.py with SCENE set writes it): picture (display colours), depth (metres along each ray), eye,
turn (camera to world, 3 x 3), lens (tangent of half the width). The script: centre, radius, seconds, fps, tint, gain, up (when it
comes up), break (when it breaks), again (when it comes back), hits [[time, [x, y, z] it comes from], ...], and "at" for one still.
"""
import ctypes
import json
import os
import re
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))


def shader():
    tmp = tempfile.mkdtemp()
    code = re.sub(r"//.*", "", open(os.path.join(HERE, "..", "..", "game", "Source", "Rim3DEditor", "FieldBubbleShader.hlsl")).read())
    open(os.path.join(tmp, "field_shader.inc"), "w").write(re.sub(r"(?<![\w.])(\d+\.\d+)(?!\w)", r"\1f", code))
    subprocess.run(["g++", "-O2", "-ffast-math", "-fopenmp", "-shared", "-fPIC", "-std=c++20", "-I", tmp, os.path.join(HERE, "shader.cpp"), "-o", os.path.join(tmp, "f.so")], check=True)
    return ctypes.CDLL(os.path.join(tmp, "f.so")).field_bubble


def main():
    z = np.load(sys.argv[1]); J = json.load(open(sys.argv[3])); f = shader()
    pic = z["picture"].astype(np.float32) / 255; H, W = pic.shape[:2]
    lin = np.where(pic <= 0.04045, pic / 12.92, ((pic + 0.055) / 1.055) ** 2.4)
    eye, turn, lens = z["eye"], z["turn"], float(z["lens"])
    x, y = np.meshgrid((np.arange(W) + 0.5) / W * 2 - 1, (1 - (np.arange(H) + 0.5) / H * 2) * H / W)
    ray = np.stack([x * lens, y * lens, -np.ones_like(x)], -1) @ turn.T; ray /= np.linalg.norm(ray, axis=-1, keepdims=True)
    C, R = np.array(J["centre"], float), J["radius"]
    o = eye - C; b = (ray * o).sum(-1); disc = b * b - (o @ o - R * R); hitp = disc > 0; root = np.sqrt(np.maximum(disc, 0))
    sheets = []  # the near and the far side of the ball, where nothing stands before them
    for t in (-b - root, -b + root):
        see = hitp & (t > 0) & (t < z["depth"]); d = (o + ray * t[..., None])[see] / R
        sheets.append((see, d.astype(np.float32), np.abs((d * ray[see]).sum(-1)).astype(np.float32), (t[see] * lens * 2 / W).astype(np.float32)))
    P = ctypes.POINTER(ctypes.c_float); g = lambda a: a.ctypes.data_as(P)
    tint = np.array(J.get("tint", [0.26, 0.62, 1.0]), np.float32)
    hits = [(t, np.array(p, float)) for t, p in J["hits"]]
    marks = [(t, (p - C) / np.linalg.norm(p - C) if len(p) == 3 else p, p) for t, p in hits]

    def frame(T):
        out = lin.copy(); last = [m for m in marks if m[0] <= T][-4:][::-1]
        h = np.array([[*m[1], min(9, T - m[0])] for m in last] + [[0, 0, 1, 9]] * (4 - len(last)), np.float32)
        ups = [u for u in (J.get("up"), J.get("again")) if u is not None and u <= T]; br = J.get("break", 1e9)
        gone = T - br if T >= br and not (J.get("again") and T >= J["again"]) else 9
        on = 0.0 if (J.get("up") is not None and T < J["up"]) or gone < 9 else 1.0
        fill = 1 - 0.97 * sum(m[0] <= T for m in marks) / max(1, len(marks)) if T < br else 1
        life = np.array([min(9, T - ups[-1]) if ups else 9, gone, fill, 3.7], np.float32)
        for see, d, facing, px in sheets:
            c = np.zeros((len(d), 3), np.float32)
            f(g(d), g(facing), g(px), len(d), ctypes.c_float(R), ctypes.c_float(T), g(h), g(life), ctypes.c_float(on), g(tint), ctypes.c_float(J.get("gain", 1)), g(c), g(np.array(J.get("front", [1, 0, 0, -2]), np.float32)))
            out[see] += c
        for t, _, p in marks:  # the shot's own streak, its last two frames
            if 0 <= t - T < 2.2 / J["fps"]:
                q = C + (p - C) / np.linalg.norm(p - C) * R; way = (p - C) / np.linalg.norm(p - C); s = np.linspace(0.02, 1.5, 700) + (t - T) * 60
                v = (q + way * s[:, None] - eye) @ turn; px = np.stack([(v[:, 0] / -v[:, 2] / lens + 1) * W / 2, (1 - v[:, 1] / -v[:, 2] / lens * W / H) * H / 2], 1).astype(int)
                ok = (v[:, 2] < 0) & (px[:, 0] > 0) & (px[:, 0] < W - 1) & (px[:, 1] > 0) & (px[:, 1] < H - 1); px = np.unique(px[ok], axis=0)
                out[px[:, 1], px[:, 0]] += (1.0, 0.72, 0.35); out[px[:, 1] + 1, px[:, 0]] += (0.4, 0.25, 0.1)
        out = np.where(out > 0.8, 0.8 + 0.2 * (1 - np.exp(-(out - 0.8) / 0.2)), out)  # a soft shoulder
        return (np.clip(np.where(out <= 0.0031308, out * 12.92, 1.055 * out ** (1 / 2.4) - 0.055), 0, 1) * 255).astype(np.uint8)

    if "at" in J:
        ims = [frame(t) for t in J["at"]]; n = J.get("across", 3); a = [np.concatenate(ims[i:i + n], 1) for i in range(0, len(ims), n)]
        Image.fromarray(np.concatenate(a, 0)).save(sys.argv[2]); return
    p = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(J["fps"]), "-i", "-", "-c:v", "libx264", "-crf", "17", "-pix_fmt", "yuv420p", "-movflags", "+faststart", sys.argv[2]], stdin=subprocess.PIPE)
    for i in range(int(J["seconds"] * J["fps"])):
        p.stdin.write(frame(i / J["fps"]).tobytes())
    p.stdin.close(); p.wait()


if __name__ == "__main__":
    main()
