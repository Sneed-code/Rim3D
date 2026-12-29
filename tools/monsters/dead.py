"""The armed dead (docs/design/undead.md): real skeletons in what they were buried in.

  python3 tools/monsters/dead.py <Skeleton|DeadGuard|DeadKnight> <out.npz> [--draft]"""
import math
import sys

import numpy as np

import wear
from undead import SIDES, Dead, V

TAU = 2 * math.pi
WHO, OUT = sys.argv[1], sys.argv[2]
FINE = 1 if "--draft" in sys.argv else 2


def panel(b, name, side, w, z0, z1, y0, y1, kind="cloth", seed=1, torn=6, holes=3, chains=2, tail=0.7, bone="Body"):
    """A strip of cloth in front (side -1) or behind."""
    rows = [[b.at("Body", (x * w * (1 + 0.15 * t), 0.028 + side * (y0 + (y1 - y0) * t), z0 + (z1 - z0) * t)) for x in np.linspace(-1, 1, 15)] for t in np.linspace(0, 1, 30)]
    b.cloth(name, rows, 2, [bone], chains=chains, links=3, hang=2, parent=bone, closed=False, torn=torn, holes=holes, tail=tail, kind=kind, seed=seed, frames=45)


def cape(b, width, top, length, seed, hold=("Chest",), kind="cloth"):
    """What is left of a cloak, behind it only."""
    n, m = 54, 36
    A = np.linspace(0.62 * math.pi, 1.38 * math.pi, n)
    rows = []
    for t in np.linspace(0, 1, m):
        k = min(1.0, t * 6)
        rows.append([b.at("Chest", (math.sin(a) * (width * (0.72 + 0.28 * k) + 0.10 * t) * (1 + 0.05 * t * math.sin(9 * a)), 0.040 - math.cos(a) * (0.105 + 0.03 * k + 0.16 * t), top - 0.035 * k - (length - 0.035) * t)) for a in A])
    b.cloth("Cloak", rows, 3, list(hold), chains=5, links=4, hang=5, parent="Chest", closed=False, torn=14, holes=7, tail=0.8, kind=kind, seed=seed, frames=50, stiff=1.4)


def skirts(b, z0, z1, kind="mail", seed=3, name="Skirt", flare=0.05, torn=8, tail=0.5, thick=0.005):
    n, m = 72, 24
    A = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rows = [[b.at("Body", wear.ellipse((0, 0.028 + 0.01 * t, z0 + (z1 - z0) * t), 0.142 + (0.02 + flare) * t, 0.116 + (0.035 + flare) * t, a)) for a in A] for t in np.linspace(0, 1, m)]
    b.cloth(name, rows, 2, ["Body"], chains=8, links=2, hang=3, parent="Body", torn=torn, holes=5, tail=tail, kind=kind, seed=seed, frames=40, thick=thick, stiff=0.7)


def lie_on(b, chest=True):
    b.lie_on(["hip_", "sacrum", "femur", "tibia", "patella"] + (["rib_", "scapula", "clavicle"] if chest else []))
    if not chest:
        b.capsule(b.at("Chest", (0, 0.035, 1.16)), b.at("Chest", (0, 0.035, 1.32)), 0.158 * b.scale, 0.172 * b.scale)
    for _, s in SIDES:
        b.capsule(b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"], 0.05 * b.scale, 0.04 * b.scale)
    b.solid(np.array([(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)]) + (0, 0, b.floor), [(0, 1, 2, 3)])


def skeleton():
    """One of many: a short sword, a board, a rag round its hips and a strap or two; some of it is missing."""
    b = Dead(1.03, arms=20, elbows=14, seed=5, stoop=16)
    b.bones(fine=FINE, less=("rib_10_L", "rib_08_R", "rib_09_R", "tooth_U3_L", "tooth_D5_R", "tooth_U6_R"), wear=1.25)
    wear.belt(b, 1.0, 0.146, 0.118)
    wear.pauldrons(b, plates=3, size=0.088, kind="iron", trim="steel", only="R")
    b.shell("leather", [[b.at("Chest", (x + 0.020 * e, y - 0.0, z)) for x, y, z in ((-0.125, -0.030, 1.445), (-0.100, -0.080, 1.40), (-0.050, -0.122, 1.33), (0.010, -0.142, 1.26), (0.075, -0.142, 1.19), (0.130, -0.105, 1.12), (0.158, -0.030, 1.08))] for e in (-1, 1)], 0.005, "Chest", 0.001, False, 1)
    wear.arms(b, "iron", "steel", only="L", fingers=False)
    wear.sword(b, 0.62, 0.025, 0.10, "iron", "steel", broken=0.08)
    wear.shield(b)
    lie_on(b)
    panel(b, "RagA", -1, 0.105, 1.005, 0.62, 0.128, 0.19, seed=4)
    panel(b, "RagB", 1, 0.120, 1.005, 0.56, 0.128, 0.20, seed=6)
    b.save(OUT, {"bone": 34000, "cloth": 2600, "wood": 1500}, legs=np.array(["L", "R"]))


def guard():
    """A levy who is still on watch: an iron hat, a coat of rings, a spear."""
    b = Dead(1.07, arms=22, elbows=14, seed=8, stoop=12)
    b.bones(fine=FINE, less=("tooth_U2_R", "tooth_D3_L"), wear=1.1)
    wear.kettle_hat(b)
    wear.arms(b, "iron", "steel", fingers=False)
    wear.legs(b, "iron", "steel", only="L")
    lie_on(b)
    n, m = 72, 40                                             # the coat of rings, from its shoulders to its thighs
    A = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rows = []
    for t in np.linspace(0, 1, m):
        k = min(1.0, t * 5)
        z = 1.452 - 0.055 * k - max(0.0, t - 0.1) / 0.9 * 0.60
        rx = np.interp(t, (0, 0.2, 0.45, 0.62, 1), (0.085, 0.182, 0.172, 0.158, 0.215))
        ry = np.interp(t, (0, 0.2, 0.45, 0.62, 1), (0.074, 0.150, 0.170, 0.150, 0.200))
        rows.append([b.at("Chest" if t < 0.5 else "Body", wear.ellipse((0, 0.034, z), rx, ry, a)) for a in A])
    b.cloth("Coat", rows, 5, ["Chest", "Spine2", "Spine1", "Body"], chains=8, links=2, hang=25, parent="Body", torn=9, holes=9, tail=0.4, kind="mail", seed=3, frames=40, thick=0.005, stiff=0.7)
    b.capsule(b.at("Body", (-0.03, 0.028, 1.0)), b.at("Body", (0.03, 0.028, 1.0)), 0.13 * b.scale, 0.13 * b.scale)
    wear.belt(b, 1.0, 0.172, 0.142, trim="steel")
    for k, s in SIDES:                                        # short sleeves of the same
        a, e = b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"]
        d = (e - a) / np.linalg.norm(e - a)
        x = np.cross(d, (0, 1, 0))
        x /= np.linalg.norm(x)
        rows = [[a + d * (t * 0.27 - 0.05) * b.scale + (x * math.sin(g) + np.cross(d, x) * math.cos(g)) * (0.062 + 0.012 * t) * b.scale for g in np.linspace(0, TAU, 30, endpoint=False)] for t in np.linspace(0, 1, 16)]
        b.cloth(f"Sleeve{s}", rows, 3, [f"Shoulder{s}", f"Arm{s}_Upper"], torn=3, holes=3, tail=0.3, kind="mail", seed=5 + k, frames=35, thick=0.005, stiff=0.7)
    panel(b, "RagA", -1, 0.100, 1.005, 0.50, 0.150, 0.23, "cloth2", seed=14)
    wear.spear(b)
    b.save(OUT, {"bone": 32000, "mail": 6500, "cloth2": 1300}, legs=np.array(["L", "R"]))


def knight():
    """The lord's own: plate from head to foot, a sword as long as a man, and what is left of his colours."""
    b = Dead(1.20, arms=26, elbows=14, seed=12, stoop=9)
    b.bones(fine=FINE, wear=1.0)
    for k in (-1, 1):
        b.lathe("glow", b.at("Head", (k * 0.0315, -0.050, 1.5925)), (0, -1, 0), [(0.0001, -0.0050), (0.0036, -0.0034), (0.0052, 0), (0.0036, 0.0036), (0.0001, 0.0060)], "Head", 14, 8)
    wear.great_helm(b)
    wear.cuirass(b)
    wear.fauld(b)
    wear.pauldrons(b, plates=4, size=0.108, spikes=3)
    wear.arms(b)
    wear.legs(b)
    lie_on(b, chest=False)
    b.capsule(b.at("Body", (-0.04, 0.028, 0.99)), b.at("Body", (0.04, 0.028, 0.99)), 0.145 * b.scale, 0.145 * b.scale)
    panel(b, "TabardA", -1, 0.085, 0.985, 0.36, 0.180, 0.30, "cloth2", seed=21, torn=8)
    skirts(b, 0.985, 0.70, "mail", seed=9, flare=0.02)
    cape(b, 0.20, 1.44, 1.18, 23, ("Chest", "ShoulderL", "ShoulderR"))
    wear.sword(b, 1.15, 0.032, 0.30, seed=17, guard=0.15)
    b.save(OUT, {"bone": 26000, "cloth": 6000, "mail": 3000, "cloth2": 1400}, legs=np.array(["L", "R"]))


{"Skeleton": skeleton, "DeadGuard": guard, "DeadKnight": knight}[WHO]()
