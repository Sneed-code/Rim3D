#!/usr/bin/env python3
"""Labelled previews of the tropical sky (docs/design/tropical-sky.md), drawn in the cloud from the game's own cloud
rule and data/defs/Weathers numbers. Estimates of the look: only the game shows the real thing.

    python3 tools/sky_preview/make_previews.py OUTDIR [scene ...] [--width 1280] [--frames 8] [--land photo.hdr]

Needs numpy, pillow and a C++20 compiler. --land: a panorama photo to stand in for the game's land (belfast_open_field from
Poly Haven, CC0, needs opencv-python-headless), relit to the scene; without it the lower edge is plain haze.
"""
import argparse
import json
import math
import re
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent


def build(work):
    text = (ROOT / "game/Source/Rim3DEditor/CloudShader.h").read_text()
    body = "".join(re.findall(r'R"HLSL\((.*?)\)HLSL"', text, re.S))
    (work / "cloud_shader_body.inl").write_text(body)
    exe = work / "sky_preview"
    subprocess.run(["g++", "-std=c++20", "-O3", "-march=native", "-ffast-math", "-I", str(work), str(HERE / "sky_preview.cpp"),
                    "-o", str(exe), "-pthread"], check=True)
    return exe


def looks():
    out = {}
    for d in json.loads((ROOT / "data/defs/Weathers/Weathers.json").read_text()):
        s = d.get("visual", {}).get("sky")
        if s:
            out[d["defName"]] = ([s["cover"], s["baseKm"], s["topKm"], s["extinction"]], [s["heap"], s["anvil"], s["cirrus"], s["rain"]])
    return out


def join(v):
    return ",".join(f"{x:g}" for x in v)


def render(exe, work, name, size, args):
    w, h = size
    raw = work / f"{name}.raw"
    subprocess.run([str(exe), str(raw), str(w), str(h)] + [f"{k}={join(v) if isinstance(v, (list, tuple)) else v}" for k, v in args.items()], check=True)
    return np.fromfile(raw, np.float32).reshape(h, w, 4)


def scenes(kinds):
    """What each picture shows: the caption, the clouds, the light, the air and the exposure (EV100), as SkySubsystem would set them."""
    fair, storm, rain = kinds["Clear"], kinds["RainyThunderstorm"], kinds["Rain"]
    quiet = dict(hereA=fair[0], hereB=fair[1], travel=[0, -1, 1, 1])
    front = dict(quiet, comeA=storm[0], comeB=storm[1])
    return {
        "fair": ("Fair afternoon: small heaped clouds and high ice cloud", dict(quiet, sun=[52, 235, 105000], view=[90, 15, 80]), 14.4),
        "front": ("A thunderstorm 14 km away, coming in", dict(front, edge=[-1000, 8, 14, 2], sun=[42, 195, 100000], view=[90, 18, 90]), 13.8),
        "arrives": ("The storm arrives: its dark base and the rain under it", dict(front, edge=[-1000, 8, 1.5, 1.6], sun=[40, 70, 60000], view=[90, 13, 90], fog=[0.008, 0.08],
                                                          sunThroughCloud=0.12, fogAmbient=0.3, veil=[520, 540, 590]), 12.3),
        "night": ("Night: lightning inside the storm, 10 km away", dict(front, edge=[-1000, 8, 8, 2], sun=[40, 230, 0.5], view=[90, 16, 85], flash=[1.5, 11, 4.2, 2.6],
                                                              flashLum=1.2 * 2 ** -1.0 * 2.5, night=[0.004, 0.006, 0.012], landLight=0.3), -1.0),
        "dawn": ("Dawn: low mist, the sky clear above it", dict(quiet, sun=[7, 60, 60000], view=[90, 13, 80], fog=[0.034, 0.24], mist=[0.18, 1.0]), 11.9),
        "after": ("After the storm: it moves off and the land steams", dict(leaveA=storm[0], leaveB=storm[1], hereA=fair[0], hereB=fair[1], edge=[-9, 2, 1000, 8],
                                                                  travel=[0, 1, 1, 1], sun=[22, 262, 80000], view=[90, 14, 85], fog=[0.024, 0.24], mist=[0.05, 1.0]), 13.2),
    }


def film(rgb, ev):
    """Exposure and a film curve like data/look.json's."""
    x = np.maximum(rgb, 0) / (1.2 * 2 ** ev) * 1.1
    grey = x.mean(-1, keepdims=True)
    x = np.maximum(grey + (x - grey) * 1.08, 0)
    y = np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0, 1)
    return (np.where(y <= 0.0031308, 12.92 * y, 1.055 * y ** (1 / 2.4) - 0.055) * 255).astype(np.uint8)


def land_view(path, size, view, turn):
    """The panorama as the camera sees it: its light, and where it is land (0 to 1)."""
    import cv2
    pano = cv2.imread(str(path), cv2.IMREAD_UNCHANGED)[..., ::-1].astype(np.float32)
    ph, pw = pano.shape[:2]
    w, h = size
    pitch, fov = math.radians(view[1]), math.radians(view[2])
    sx, sy = np.meshgrid((2 * (np.arange(w) + 0.5) / w - 1) * math.tan(fov / 2), (1 - 2 * (np.arange(h) + 0.5) / h) * math.tan(fov / 2) * h / w)
    fx, fz = math.cos(pitch) - sy * math.sin(pitch), math.sin(pitch) + sy * math.cos(pitch)
    up = np.arctan2(fz, np.hypot(fx, sx))
    u = ((np.arctan2(sx, fx) / (2 * math.pi) + turn) % 1.0 * pw).astype(np.float32)
    v = ((0.5 - up / math.pi) * ph).astype(np.float32)
    seen = cv2.remap(pano, u, v, cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
    # The light that fell on the land in the photo: its own sky, over the upper half.
    rows = (np.arange(ph // 2) + 0.5) / ph * math.pi
    weight = np.cos(rows) * np.sin(rows) * (math.pi / ph) * (2 * math.pi / pw)
    fell = (pano[: ph // 2].sum(axis=1) * weight[:, None]).sum(axis=0)
    bright = seen.min(axis=-1) / np.percentile(pano[: ph // 3].min(axis=-1), 30)
    land = np.where(up < 0.004, 1.0, 1 - np.clip((bright - 0.28) / 0.3, 0, 1))
    return seen / fell, land.astype(np.float32), up


def draw(exe, work, out, name, scene, size, frames, land):
    caption, args, ev = scene
    sky = render(exe, work, name, size, dict(args, frames=frames, samples=1.5))
    rgb = sky[..., :3]
    if land:
        seen, share, up = land_view(land, size, args["view"], 0.33)
        # What falls on open ground: the sun if no cloud is over it, and the sky.
        overhead = rgb[: size[1] // 2].reshape(-1, 3).mean(axis=0)
        height = math.radians(args["sun"][0])
        fell = overhead * math.pi * 0.7 + np.array([1.0, 0.93, 0.82]) * args["sun"][2] * math.sin(height) * 0.75 * args.get("sunThroughCloud", 1)
        fell = fell * args.get("landLight", 1)
        lit = seen * fell
        # The air between: most over the far trees.
        reach = np.clip(1 - np.abs(np.minimum(up, 0)) / 0.12, 0, 1)[..., None] * (args.get("mist", [0])[0] * 1.8 + args.get("fog", [0.006])[0] * 4 + 0.03)
        haze = rgb[int(size[1] * 0.70) - 4 : int(size[1] * 0.70)].reshape(-1, 3).mean(axis=0)
        lit = lit * (1 - np.clip(reach, 0, 0.9)) + haze * np.clip(reach, 0, 0.9)
        rgb = rgb * (1 - share[..., None]) + lit * share[..., None]
    image = Image.fromarray(film(rgb, ev))
    pen = ImageDraw.Draw(image)
    font = ImageFont.load_default(size=max(13, size[0] // 72))
    text = f"PREVIEW, not the game: {caption}" + (". The land is a stand-in photo." if land else "")
    pen.rectangle([0, size[1] - size[0] // 38, size[0], size[1]], fill=(0, 0, 0))
    pen.text((10, size[1] - size[0] // 42), text, fill=(235, 235, 235), font=font)
    image.save(out / f"{name}.jpg", quality=92)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out", type=Path)
    parser.add_argument("names", nargs="*")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--frames", type=int, default=8)
    parser.add_argument("--land", type=Path)
    a = parser.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    work = a.out / "work"
    work.mkdir(exist_ok=True)
    exe = build(work)
    every = scenes(looks())
    for name in a.names or every:
        draw(exe, work, a.out, name, every[name], (a.width, a.width * 9 // 16), a.frames, a.land)
        print(name, flush=True)


if __name__ == "__main__":
    main()
