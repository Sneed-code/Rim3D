"""Textured street preview of shop fronts, signs and graffiti (docs/design/shop-fronts.md).

    python tools/signs/street_preview.py OUT_DIR --scans DIR --fonts DIR [--district HA] [--seed 42] [--hour 21]
           [--length 70] [--shots lane,side,close] [--samples 96] [--res 1600x900] [--hdri FILE]

Lays two rows of frontages facing each other across a 10 m lane, dresses them with `simrun --shopfronts`, bakes
the sign and paint textures (bake.py) and renders eye-level Cycles shots (blender_street.py) with free Poly Haven
scans. Needs build/simrun, Blender on PATH, Pillow and numpy.
"""
import argparse
import json
import os
import random
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def frontages(district, seed, length, half):
    rnd = random.Random(seed)
    out = []
    for side, y, yaw in (("N", half, 0.0), ("S", -half, 180.0)):
        x = 0.0
        i = 0
        while x < length:
            w = rnd.uniform(2.8, 6.8)
            f = {"id": f"lane.{district}.{side}{i}", "street": f"lane.{district}.{side}", "district": district,
                 "widthM": w, "storeys": rnd.choice([2, 3, 3, 4, 4, 5]), "groundStoreyM": rnd.uniform(3.5, 3.9),
                 "order": i, "use": "blank" if rnd.random() < 0.08 else "shop", "yawDeg": yaw, "y": y, "z": 0.0}
            # North side runs west to east from its left end; the south side's left end is its east end.
            f["x"] = x if side == "N" else x + w
            out.append(f)
            x += w
            i += 1
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--scans", required=True)
    ap.add_argument("--fonts", required=True)
    ap.add_argument("--district", default="HA")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--hour", type=int, default=21)
    ap.add_argument("--length", type=float, default=70.0)
    ap.add_argument("--shots", default="lane,side,close")
    ap.add_argument("--samples", type=int, default=96)
    ap.add_argument("--res", default="1600x900")
    ap.add_argument("--hdri", default="")
    ap.add_argument("--simrun", default=os.path.join(ROOT, "build", "simrun"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    tag = f"{a.district}_s{a.seed}_h{a.hour}"
    fr_path = os.path.join(a.out, f"frontages_{tag}.json")
    json.dump(frontages(a.district, a.seed, a.length, 5.0), open(fr_path, "w"), indent=1)
    dress = os.path.join(a.out, f"dressing_{tag}.json")
    subprocess.run([a.simrun, "--shopfronts", dress, "--shopfronts-in", fr_path, "--seed", str(a.seed),
                    "--hour", str(a.hour)], check=True)
    bake_dir = os.path.join(a.out, f"bake_{tag}")
    env = dict(os.environ, RIM3D_FONTS=a.fonts)
    subprocess.run([sys.executable, os.path.join(HERE, "bake.py"), dress, bake_dir], check=True, env=env)
    night = a.hour >= 19 or a.hour < 6
    for shot in a.shots.split(","):
        png = os.path.join(a.out, f"street_{tag}_{shot}.png")
        cmd = ["blender", "-b", "-noaudio", "-P", os.path.join(HERE, "blender_street.py"), "--", dress, bake_dir, a.scans, png,
               "--night" if night else "--day", "--shot", shot, "--samples", str(a.samples), "--res", a.res]
        if a.hdri:
            cmd += ["--hdri", a.hdri]
        log = open(os.path.join(a.out, f"blender_{tag}_{shot}.log"), "w")
        r = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
        print(shot, "ok" if r.returncode == 0 and os.path.exists(png) else f"FAILED (see {log.name})")


if __name__ == "__main__":
    main()
