"""Turns the Astra tank's rig.json into the game's tank rig (docs/design/tank.md "How it is drawn").

    python tools/tank/tank_rig.py <rig.json> [assets/tank/Vehicle_TankBulwark.json]

rig.json is in Blender's frame and metres (the model brief, tools/tank/Tank_Bulwark.md "rig.json"); the game's rig is in
the imported model's frame, centimetres: Unreal X = Blender X, Unreal Y = -Blender Y, Unreal Z = Blender Z (the same flip
tools/codex_prep.py makes). It keeps what UAircraftSubsystem's tank layer reads: both track loops (resampled evenly),
the link part, pitch and count, the exhausts, engine, ammunition and muzzle marks, and the barrel's recoil. It also
prints the hit spheres and mass to check against data/defs/Things/Tank.json.

rig.json keys are read leniently (Astra writes what the brief asks, the exact nesting may vary): trackPath {L, R} or
trackPathL/trackPathR; empties {NAME: [x, y, z]} or {NAME: {"location": [...]}}; recoil / barrelRecoil in metres.
"""

import json
import math
import sys


def to_unreal(p):
    return [round(p[0] * 100.0, 2), round(-p[1] * 100.0, 2), round(p[2] * 100.0, 2)]


def find(d, *names):
    """The first of `names` found anywhere in the nested dict d (depth first)."""
    if isinstance(d, dict):
        for n in names:
            if n in d:
                return d[n]
        for v in d.values():
            hit = find(v, *names)
            if hit is not None:
                return hit
    elif isinstance(d, list):
        for v in d:
            hit = find(v, *names)
            if hit is not None:
                return hit
    return None


def point(v):
    if isinstance(v, dict):
        v = v.get("location") or v.get("position") or v.get("co") or v.get("origin")
    if isinstance(v, (list, tuple)) and len(v) >= 3 and all(isinstance(x, (int, float)) for x in v[:3]):
        return [float(x) for x in v[:3]]
    return None


def path_of(rig, side):
    tp = find(rig, "trackPath", "trackPaths")
    raw = None
    if isinstance(tp, dict):
        raw = tp.get(side) or tp.get("Track" + side) or tp.get(side.lower()) or tp.get("left" if side == "L" else "right")
    if raw is None:
        raw = find(rig, "trackPath" + side, "trackPath_" + side, "track" + side + "Path")
    if isinstance(raw, dict):
        raw = raw.get("points") or raw.get("path")
    pts = [p for p in (point(x) for x in (raw or [])) if p]
    if len(pts) > 1 and math.dist(pts[0], pts[-1]) < 1e-4:
        pts = pts[:-1]  # closed loop given with its first point repeated
    return pts


def resample(pts, n):
    """n points evenly spaced round the closed loop."""
    segs = [math.dist(pts[i], pts[(i + 1) % len(pts)]) for i in range(len(pts))]
    total = sum(segs)
    out = []
    i, acc = 0, 0.0
    for k in range(n):
        d = total * k / n
        while acc + segs[i] < d and i < len(pts) - 1:
            acc += segs[i]
            i += 1
        t = (d - acc) / segs[i] if segs[i] > 0 else 0.0
        a, b = pts[i], pts[(i + 1) % len(pts)]
        out.append([a[j] + (b[j] - a[j]) * t for j in range(3)])
    return out, total


def main():
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else "assets/tank/Vehicle_TankBulwark.json"
    rig = json.load(open(src, encoding="utf-8"))
    out = {"comment": "Made by tools/tank/tank_rig.py from the Astra model's rig.json: the model's frame (Unreal, cm). "
                      "Read by UAircraftSubsystem (AircraftTank.cpp) through assets/aircraft.json tank.rig.",
           "linkPart": "TrackLink"}
    count = int(find(rig, "linkCount") or 0)
    pitch = float(find(rig, "linkPitch") or 0.0)
    for side in ("L", "R"):
        pts = path_of(rig, side)
        if len(pts) < 8:
            sys.exit(f"tank_rig: no track path for side {side} in {src}")
        even, total = resample(pts, 240)
        out["path" + side] = [to_unreal(p) for p in even]
        print(f"track {side}: {len(pts)} points, loop {total:.3f} m")
        if count and pitch and abs(count * pitch - total) > 0.01:
            print(f"  WARNING: linkCount x linkPitch = {count * pitch:.3f} m, loop {total:.3f} m")
    # The game's L is the tank's own left: +X in the model's frame (the nose is +Y there). The model may name its sides
    # the other way round (Astra's L track is at Blender -X, the tank's right), so the loops go by where they are.
    if sum(p[0] for p in out["pathL"]) < sum(p[0] for p in out["pathR"]):
        out["pathL"], out["pathR"] = out["pathR"], out["pathL"]
        print("the model's L track is on the tank's right: swapped (its L wheels turn with the game's right track)")
    out["linkCount"] = count
    out["linkPitchCm"] = round(pitch * 100.0, 3)
    empties = find(rig, "empties", "sockets", "markers") or {}

    def mark(*names):
        for n in names:
            v = point(empties.get(n)) if isinstance(empties, dict) else None
            if v is None:
                v = point(find(rig, n))
            if v:
                return to_unreal(v)
        return None

    out["exhausts"] = [p for p in (mark("EXHAUST_L"), mark("EXHAUST_R")) if p]
    for key, names in (("engine", ("ENGINE",)), ("ammo", ("AMMO",)), ("muzzle", ("MUZZLE",))):
        v = mark(*names)
        if v:
            out[key] = v
        else:
            print(f"WARNING: no {names[0]} empty")
    recoil = find(rig, "barrelRecoil", "recoil", "recoilM")
    if isinstance(recoil, dict):
        recoil = recoil.get("distance") or recoil.get("m")
    if isinstance(recoil, (int, float)):
        out["recoilCm"] = round(float(recoil) * (100.0 if recoil < 5 else 1.0), 2)
    print("mass:", find(rig, "mass", "massKg", "combatWeight"))
    spheres = find(rig, "hitSpheres")
    if spheres:
        flat = []
        for s in spheres:
            c = point(s.get("centre") or s.get("center")) if isinstance(s, dict) else s[:3]
            r = (s.get("radius") if isinstance(s, dict) else s[3])
            # Sim frame: +x the nose (Blender -Y), +y its left (Blender +X, the nose being -Y), z up.
            flat += [round(-c[1], 2), round(c[0], 2), round(c[2], 2), round(r, 2)]
        print("hitSpheres (sim frame, for Tank.json):", json.dumps(flat))
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print("wrote", dst)


if __name__ == "__main__":
    main()
