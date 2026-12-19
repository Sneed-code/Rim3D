"""Shared rules of realistic destruction (docs/design/breakage.md): which models break, what each part of a model is
made of, and which inside material its cracks show. Plain Python (no Blender), so list_models.py, fracture.py (inside
Blender) and the tests share it.

The material of a part is guessed twice over: from its def (a prior: stuff categories, what it costs, words in its name)
and from how the part looks (its average colour, metalness and roughness, sampled from the model's own textures). A
steel-framed bed with a mattress comes out a metal frame with soft cushions; a wooden chair all wood.
"""
import colorsys
import glob
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
CONFIG = ROOT / "assets" / "breakage.json"
DEFS = ROOT / "data" / "defs" / "Things"

CLASSES = ("wood", "stone", "brick", "concrete", "metal", "hightech", "plastic", "rubber", "soft", "straw", "glass", "ceramic", "card")


def load_config(path=CONFIG):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def load_defs(folder=DEFS):
    defs = {}
    for file in sorted(glob.glob(str(Path(folder) / "*.json"))):
        for entry in json.loads(Path(file).read_text(encoding="utf-8")):
            if isinstance(entry, dict) and "defName" in entry:
                defs[entry["defName"]] = entry
    return defs


def resolve(defs, name, key, default=None):
    """A def's field, following parents (the defs' inheritance)."""
    seen = set()
    entry = defs.get(name)
    while entry is not None and name not in seen:
        seen.add(name)
        if key in entry:
            return entry[key]
        name = entry.get("parent")
        entry = defs.get(name) if name else None
    return default


def building_models(defs):
    """(defName, mesh path, stuff name or None) for every non-abstract building drawn with its own model, one per
    stuff variant (visual.stuffMesh)."""
    out = []
    for name, entry in sorted(defs.items()):
        if entry.get("abstract") or resolve(defs, name, "category") != "Building":
            continue
        visual = resolve(defs, name, "visual") or {}
        mesh = visual.get("mesh")
        if not mesh:
            continue
        out.append((name, mesh, None))
        for stuff, path in sorted((visual.get("stuffMesh") or {}).items()):
            if path:
                out.append((name, path, stuff))
    return out


def mesh_name(path):
    """/Game/X/SM_Bed.SM_Bed -> SM_Bed"""
    return path.rsplit("/", 1)[-1].split(".")[0]


def prior_for(defs, name, config):
    """How likely each material is for a model of this def, before looking at it: {class: weight}."""
    weights = {"metal": 0.5, "plastic": 0.4, "wood": 0.35, "hightech": 0.3, "stone": 0.25, "soft": 0.2, "rubber": 0.15,
               "concrete": 0.1, "brick": 0.05, "ceramic": 0.05, "card": 0.02, "straw": 0.0, "glass": 0.0}

    def lift(cls, w):
        weights[cls] = max(weights.get(cls, 0.0), w)

    for pattern, cls in config.get("nameHints", []):
        if re.search(pattern, name):
            lift(cls, 1.0)
            if cls in ("soft", "straw"):  # a frame under the cushions
                lift("wood", 0.7)
                lift("metal", 0.7)
            break
    # The first stuff category is what it is usually made of (a dining chair: wood before metal).
    for i, cat in enumerate(resolve(defs, name, "stuffCategories") or []):
        cls = config["stuffCategories"].get(cat)
        if cls:
            lift(cls, (0.9, 0.75)[i] if i < 2 else 0.5)
    costs = resolve(defs, name, "costs") or {}
    if costs:
        top = max(costs.items(), key=lambda kv: kv[1])[0]
        cls = config["costClasses"].get(top)
        if cls:
            lift(cls, 0.8)
        for item in costs:
            other = config["costClasses"].get(item)
            if other:
                lift(other, 0.55)
    for pattern in config.get("glassAllowed", []):
        if re.search(pattern, name):
            lift("glass", 0.6)
    return weights


def default_class(prior):
    return max(sorted(prior), key=lambda k: prior[k])


def _bump(x, lo, hi, soft=0.08):
    """1 inside [lo, hi], falling off linearly over `soft` outside."""
    if lo <= x <= hi:
        return 1.0
    d = lo - x if x < lo else x - hi
    return max(0.0, 1.0 - d / soft)


def srgb(c):
    """Linear 0..1 -> sRGB 0..1 (to judge colours as a person would)."""
    return tuple(12.92 * v if v <= 0.0031308 else 1.055 * (v ** (1 / 2.4)) - 0.055 for v in c)


def appearance(color_linear, metal, rough):
    """How much a part with this look seems to be each material, 0..1 each."""
    r, g, b = srgb(color_linear)
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    hue = h * 360.0
    out = {}
    # Many models paint their metal with no metalness map: a plain grey part still reads as painted metal.
    out["metal"] = _bump(metal, 0.45, 1.0, 0.25) * 1.2 + 0.35 * _bump(s, 0.0, 0.12) * _bump(l, 0.12, 0.8, 0.1)
    woodish = _bump(hue, 12.0, 48.0, 14.0) * _bump(s, 0.18, 0.8, 0.12) * _bump(l, 0.08, 0.62, 0.1)
    out["wood"] = woodish * _bump(metal, 0.0, 0.3, 0.2)
    grey = _bump(s, 0.0, 0.16, 0.1)
    out["stone"] = grey * _bump(rough, 0.55, 1.0, 0.2) * _bump(metal, 0.0, 0.25, 0.15)
    out["concrete"] = out["stone"] * _bump(l, 0.3, 0.75, 0.1)
    out["brick"] = _bump(hue, 0.0, 26.0, 10.0) * _bump(s, 0.35, 0.85) * _bump(l, 0.12, 0.45) * _bump(metal, 0.0, 0.2, 0.1)
    # Cushions are dyed: a plain grey rough part is painted metal or stone far more often than grey cloth.
    out["soft"] = _bump(rough, 0.72, 1.0, 0.15) * _bump(metal, 0.0, 0.15, 0.1) * (0.6 + 0.4 * (1.0 - woodish)) * (0.25 + 0.75 * _bump(s, 0.18, 1.0, 0.1))
    out["straw"] = out["soft"] * _bump(hue, 30.0, 60.0, 12.0) * _bump(s, 0.25, 0.8)
    # A brown, grain-coloured part is wood before it is plastic.
    out["plastic"] = _bump(rough, 0.2, 0.65, 0.15) * _bump(metal, 0.0, 0.2, 0.1) * max(_bump(s, 0.3, 1.0, 0.15), _bump(l, 0.0, 0.12), _bump(l, 0.85, 1.0)) * (1.0 - 0.5 * woodish)
    out["hightech"] = max(_bump(metal, 0.2, 0.6, 0.15), 0.6 * _bump(l, 0.0, 0.2) * _bump(rough, 0.2, 0.6, 0.2), 0.35 * _bump(s, 0.0, 0.12) * _bump(l, 0.12, 0.8, 0.1))
    out["rubber"] = _bump(l, 0.0, 0.14) * _bump(rough, 0.7, 1.0, 0.15) * _bump(metal, 0.0, 0.1, 0.1)
    out["glass"] = _bump(rough, 0.0, 0.22, 0.08) * _bump(metal, 0.0, 0.2, 0.1) * max(_bump(l, 0.0, 0.2), _bump(s, 0.0, 0.25))
    out["ceramic"] = _bump(l, 0.75, 1.0) * grey * _bump(rough, 0.0, 0.45, 0.15)
    out["card"] = 0.3 * woodish * _bump(rough, 0.8, 1.0, 0.1)
    for cls in CLASSES:
        out.setdefault(cls, 0.0)
        out[cls] = min(1.2, out[cls]) + 0.02  # nothing is ever quite ruled out by looks alone
    return out


def classify(color_linear, metal, rough, prior):
    """The material of one part: looks times the def's prior."""
    looks = appearance(color_linear, metal, rough)
    # Only materials the def makes likely enough: a steel table's grey paint is not stone (PC test 2026-12-11: tables,
    # beds and stairs came out all stone from their plain grey textures).
    top = max(prior.values()) if prior else 0.0
    # Cushions, plastic trim and glass are told by look alone (any chair may have a cushion).
    gated = ("stone", "concrete", "brick", "wood", "metal", "hightech", "straw", "card")
    scores = {cls: (looks[cls] * prior.get(cls, 0.0) if cls not in gated or prior.get(cls, 0.0) >= 0.6 * top else -1.0) for cls in CLASSES}
    return max(CLASSES, key=lambda c: (scores[c], -CLASSES.index(c)))


def tone(color_linear, metal=0.0):
    """light / mid / dark, or a special tone some classes have (warm, white, gold, rust)."""
    r, g, b = srgb(color_linear)
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    hue = h * 360.0
    if metal > 0.5 and 35 <= hue <= 60 and s > 0.45 and l > 0.35:
        return "gold"
    if metal > 0.4 and 10 <= hue <= 35 and s > 0.4:
        return "warm"
    if 15 <= hue <= 35 and s > 0.35 and l < 0.4 and metal < 0.5:
        return "rust" if metal > 0.2 else "warm"
    if l > 0.82 and s < 0.12:
        return "white"
    if l > 0.55:
        return "light"
    if l > 0.25:
        return "mid"
    return "dark"


def inside_for(config, cls, color_linear, metal=0.0, cross=False):
    """The inside material id for a cut through a part of this class and colour (cross: across the grain)."""
    spec = config["classes"][cls]
    table = spec.get("cross") if cross and spec.get("cross") else spec["inside"]
    t = tone(color_linear, metal)
    if t in table:
        return table[t]
    fallback = {"white": "light", "gold": "light", "warm": "mid", "rust": "dark"}.get(t, "mid")
    return table.get(fallback) or table.get("mid") or next(iter(table.values()))


def cells_for(config, cls, size_m):
    """How many pieces a part cracks into, by its class and its longest side in metres."""
    lo, hi = config["classes"][cls]["cells"]
    if size_m < 0.09:
        return 1
    t = max(0.0, min(1.0, (size_m - 0.09) / 0.9))
    return max(1, int(round(lo + (hi - lo) * t)) if size_m >= 0.25 else min(lo, 2))


def damage_threshold(config, cls):
    return config["baseThreshold"] * config["classes"][cls]["strength"]


def inside_ids(config):
    return sorted(config["insides"])


def bone_name(part, cell, cls, inside, tint):
    """Encodes what the game needs to know about a piece in its bone name (P<part>_C<cell>|class|rrggbb)."""
    r, g, b = (max(0, min(255, int(round(v * 255)))) for v in srgb(tint))
    return f"P{part:02d}_C{cell:02d}|{cls}|{r:02x}{g:02x}{b:02x}"


def parse_bone_name(name):
    m = re.match(r"P(\d+)_C(\d+)\|(\w+)\|([0-9a-f]{6})$", name)
    if not m:
        return None
    hexa = m.group(4)
    return {"part": int(m.group(1)), "cell": int(m.group(2)), "class": m.group(3),
            "color": tuple(int(hexa[i:i + 2], 16) / 255.0 for i in (0, 2, 4))}


def hash_noise(x, y, seed):
    """Deterministic value noise, -1..1, smooth (for crack surfaces)."""
    def h(i, j):
        n = (i * 374761393 + j * 668265263 + seed * 2147483647) & 0xFFFFFFFF
        n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
        return ((n ^ (n >> 16)) & 0xFFFF) / 32767.5 - 1.0
    xi, yi = math.floor(x), math.floor(y)
    fx, fy = x - xi, y - yi
    sx, sy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = h(xi, yi), h(xi + 1, yi)
    c, d = h(xi, yi + 1), h(xi + 1, yi + 1)
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy


def fbm(x, y, seed, octaves=3):
    total, amp, freq, norm = 0.0, 1.0, 1.0, 0.0
    for o in range(octaves):
        total += amp * hash_noise(x * freq, y * freq, seed + o * 17)
        norm += amp
        amp *= 0.5
        freq *= 2.0
    return total / norm
