"""Finds good eye-level camera spots in a generated forest: python3 campick.py forest.json HERO_DEF [hero_distance]"""
import json
import math
import sys

J = json.load(open(sys.argv[1]))
hero, want = sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 11.0
W, H, T = J["region"]["w"], J["region"]["h"], J["terrain"]
trees = [p for p in J["plants"] if p["tree"]]
low = [p for p in J["plants"] if not p["tree"]]
rocks = [q for q in J["props"] if q["group"] == "canopy_rock" and max(q["sx"], q["sy"]) > 0.9]
out = []
heroes = [p for p in J["plants"] if p["def"] == hero]
for h in heroes[:: max(1, len(heroes) // 40)]:  # a sample: every one takes minutes
    for k in range(24):
        a = k * math.pi / 12
        x, y = h["x"] + math.cos(a) * want, h["y"] + math.sin(a) * want
        if not (6 < x < W - 6 and 6 < y < H - 6) or T[int(y) * W + int(x)] in (0, 5):
            continue
        vx, vy = -math.cos(a), -math.sin(a)

        def rel(p):
            dx, dy = p["x"] - x, p["y"] - y
            return dx * vx + dy * vy, abs(dx * vy - dy * vx), math.hypot(dx, dy)
        s = 0.0
        for p in trees:
            f, side, d = rel(p)
            if d < 2.6 or (0 < f < 6 and side < 0.45 * f and p is not h):
                s -= 12
            elif (0 < f < want - 2 and side < 0.35 * f and p is not h):
                s -= 4
            elif 0 < f < 40 and side < 0.8 * f:
                s += 0.12
        for p in low:
            f, side, d = rel(p)
            if 1.5 < f < 14 and side < 0.8 * f:
                s += 0.35
        for q in rocks:
            f, side, d = rel(q)
            if 0 < f < 30 and side < 0.8 * f:
                s -= 6
        out.append((s, x, y, h["x"], h["y"], h["th"] + h["ch"]))
out.sort(reverse=True)
seen = []
for o in out:
    if all(math.hypot(o[1] - q[1], o[2] - q[2]) > 12 for q in seen):
        seen.append(o)
        print("score %.1f  CAM=%.1f,%.1f,1.65,%.1f,%.1f  hero height %.1f" % o)
    if len(seen) == 5:
        break
