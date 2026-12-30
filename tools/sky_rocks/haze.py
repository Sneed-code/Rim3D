"""Lays the air into scene.py's pictures: haze by distance and height, banks of drifting mist (the sim's own), film look.

  python3 tools/sky_rocks/haze.py DUMP OUT/<name>.exr [--haze METRES] [--exposure E] [--mist K] [--out PICTURE.jpg]
"""
import json
import sys

import numpy as np
import OpenEXR
from PIL import Image

ARGV = sys.argv[1:]


def arg(name, default):
    return type(default)(ARGV[ARGV.index(name) + 1]) if name in ARGV else default


def noise(p, seed=0):
    """Smooth 3D noise, 0 to 1."""
    i = np.floor(p).astype(np.int64)
    f = (p - i).astype("f")
    f = f * f * (3 - 2 * f)
    out = 0
    for k in range(8):
        d = np.array([k & 1, k >> 1 & 1, k >> 2])
        q = i + d
        h = (q[..., 0] * 73856093 ^ q[..., 1] * 19349663 ^ q[..., 2] * 83492791 ^ seed * 2654435761) & 0xFFFFFFFF
        h = ((h ^ h >> 15) * 2246822519) & 0xFFFFFFFF
        h = ((h ^ h >> 13) * 3266489917) & 0xFFFFFFFF
        w = np.prod(np.where(d == 1, f, 1 - f), -1)
        out = out + w * ((h ^ h >> 16) & 0xFFFF).astype("f") / 65535
    return out


def fbm(p, octaves=4):
    return sum(noise(p * 2.03 ** k, k) * 0.5 ** k for k in range(octaves)) / (2 - 0.5 ** (octaves - 1))


def agx(c):
    m = np.array([[0.842479, 0.0784336, 0.0792237], [0.0423303, 0.878469, 0.0791661], [0.0423757, 0.0784336, 0.879143]])
    v = np.clip((np.log2(np.maximum(c @ m.T, 1e-10)) + 12.47393) / 16.5, 0, 1)
    x2 = v * v
    x4 = x2 * x2
    v = 15.5 * x4 * x2 - 40.14 * x4 * v + 31.96 * x4 - 6.868 * x2 * v + 0.4298 * x2 + 0.1191 * v - 0.00232
    luma = (v @ [0.2126, 0.7152, 0.0722])[..., None]
    dark = np.maximum(luma, 0) ** 1.35  # film contrast, and colour with it
    v = dark + (v - luma) * 1.35
    back = np.linalg.inv(m)
    return np.clip(v @ back.T, 0, 1)


def soft(a):
    """Blurred by a pixel: a hair of root has one depth and the sky behind it another."""
    a = np.pad(a, 1, mode="edge")
    return sum(a[1 + y:a.shape[0] - 1 + y, 1 + x:a.shape[1] - 1 + x] * (2 - abs(x)) * (2 - abs(y)) for x in (-1, 0, 1) for y in (-1, 0, 1)) / 16


def main():
    dump, path = ARGV[0], ARGV[1]
    j, cam = json.load(open(f"{dump}/rocks.json")), json.load(open(path.replace(".exr", ".json")))
    parts = {k: c for p in OpenEXR.File(path, separate_channels=True).parts for k, c in p.channels.items()}
    pick = lambda *ends: next(parts[k].pixels for e in ends for k in parts if k.endswith(e))
    rgb = np.stack([pick(f"Combined.{c}") for c in "RGB"], -1).astype("f")
    depth = pick("Depth.Z", "Depth.V", "Z.V").astype("f")
    h, w = depth.shape
    eye, look = np.array(cam["eye"], "f"), np.array(cam["look"], "f")
    ahead = (look - eye) / np.linalg.norm(look - eye)
    right = np.cross((0, 0, 1), ahead)  # the game's world: x right of y ahead is mirrored
    right /= np.linalg.norm(right)
    up = np.cross(ahead, right)
    px = (np.arange(w) + 0.5 - w / 2) / w * 36 / cam["lens"]
    py = (h / 2 - np.arange(h) - 0.5) / w * 36 / cam["lens"]
    ray = ahead + px[None, :, None] * right + py[:, None, None] * up
    pano = path.split("/")[-1].startswith("pano")
    if pano:
        lon, lat = (np.arange(w) + 0.5 - w / 2) / w * 2 * np.pi, (h / 2 - np.arange(h) - 0.5) / h * np.pi
        level = np.array([ahead[0], ahead[1], 0]) / np.hypot(ahead[0], ahead[1])
        beside = np.cross((0, 0, 1), level)
        ray = (np.cos(lat)[:, None, None] * (np.cos(lon)[None, :, None] * level + np.sin(lon)[None, :, None] * beside) + np.sin(lat)[:, None, None] * np.array([0, 0, 1.0])).astype("f")
    long = np.linalg.norm(ray, axis=-1)
    ray /= long[..., None]
    sky = depth > 5e4
    far = np.where(sky, 60000.0, depth * long).astype("f")
    # Haze: thin everywhere, thicker low down.
    reach = arg("--haze", 8000.0)

    def through(density, base, fall):
        dz = np.where(np.abs(ray[..., 2]) < 1e-4, 1e-4, ray[..., 2])
        a = np.exp(-np.clip((eye[2] - base) / fall, -4, 50))
        return density * a * (1 - np.exp(-np.clip(dz * far / fall, -30, 50))) / dz * fall

    tau = through(1 / reach, 100.0, 900.0) + through(1 / 5200.0, 40.0, 55.0)
    rgb = np.where(sky[..., None], rgb * (0.95, 1.12, 1.12), rgb)  # the photographed sky is a cold one
    tau = np.where(sky, tau * np.clip(1 - ray[..., 2] * 2.2, 0.0, 1) , tau)
    sun = np.array(cam.get("sun", [-0.45, 0.65, 0.61]))
    glow = np.clip(ray @ sun, 0, 1)[..., None] ** 4
    air = np.array([0.74, 0.86, 0.97]) * (1.25 - 0.2 * glow) + np.array([1.0, 0.86, 0.66]) * 0.55 * glow
    lift = soft(np.exp(-np.maximum(tau, 0)))[..., None]
    leaf = np.clip((rgb[..., 1:2] - np.maximum(rgb[..., 0:1], rgb[..., 2:3])) / (rgb[..., 1:2] + 1e-4) * 4, 0, 1) * ~sky[..., None]
    rgb = rgb * (1 + leaf * np.array([0.24, 0.26, 0.0]))  # sun through the leaves, which the preview's flat ones miss
    rgb = rgb * lift + air * (1 - lift)
    # Banks of mist, from the furthest to the nearest. Soft balls of it, torn by noise.
    banks = [m for d in j["dress"].values() for m in d["mist"]]
    banks.sort(key=lambda m: -np.linalg.norm(np.array(m[:3]) - eye))
    for x, y, z, radius, height, thick in banks:
        size = np.array([radius, radius, height])
        o, d = (eye - (x, y, z)) / size, ray / size
        a, b, c = (d * d).sum(-1), (d * o).sum(-1), (o * o).sum() - 1
        disc = b * b - a * c
        hit = disc > 0
        if not hit.any():
            continue
        root = np.sqrt(np.maximum(disc, 0))
        t0, t1 = np.maximum((-b - root) / a, 0), np.minimum((-b + root) / a, far)
        hit &= t1 > t0
        if not hit.any():
            continue
        ys, xs = np.nonzero(hit)
        r, s0, s1 = ray[ys, xs], t0[ys, xs], t1[ys, xs]
        total = np.zeros(len(ys), "f")
        steps = 7
        for k in range(steps):
            t = s0 + (s1 - s0) * (k + 0.5) / steps
            q = eye + r * t[:, None]
            e = (((q - (x, y, z)) / size) ** 2).sum(-1)
            torn = fbm(q / (radius * np.array([0.30, 0.30, 0.13 if height < radius * 0.5 else 0.5])) + (x, 0, 0), 5)
            total += np.clip(1 - e, 0, 1) ** 2 * np.clip((torn - 0.46) * 4.5, 0, 1.5) * (s1 - s0) / steps
        cover = 1 - np.exp(-total / radius * thick * 1.0 * arg("--mist", 1.0))
        bank = np.zeros((h, w), "f")
        bank[ys, xs] = cover
        rgb += (np.array([0.86, 0.93, 0.98]) - rgb) * soft(bank)[..., None]
    if pano:  # light for another scene: as it is, no film look
        half = np.dstack([rgb, np.ones((h, w), "f")]).astype(np.float16)
        OpenEXR.File({"compression": OpenEXR.ZIP_COMPRESSION, "type": OpenEXR.scanlineimage}, {"RGB": half[..., :3].copy()}).write(arg("--out", path.replace(".exr", ".jpg")).replace(".jpg", "_light.exr"))
    rgb *= 2 ** arg("--exposure", 0.8)
    out = (agx(rgb) * 255 + np.random.default_rng(1).random(rgb.shape)).clip(0, 255).astype("u1")
    Image.fromarray(out).save(arg("--out", path.replace(".exr", ".jpg")), quality=93)


main()
