"""Makes data/looks/<look>.cube: the game's own tone curves as 16-step colour tables (docs/design/look.md, "Tone curves").

    python3 tools/look/make_curves.py            # writes the tables and prints how exact they are
    python3 tools/look/make_curves.py --check    # fails if a table on disk isn't what this file makes

Unreal lays its film curve on the picture first and a colour table after it. With SHAPER as the film settings the film
curve only squeezes the light into the table's range without losing any; the table undoes it and lays our curve on.
"""
import argparse
import sys
from pathlib import Path

import numpy as np

import ue_film as ue

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "looks"
SIZE = 16
# The same numbers stand in data/look.json, "toneCurves.shaper".
SHAPER = dict(slope=0.54, toe=0.4, shoulder=0.4, black=0.0, white=0.04, blue=0.0, gamut=0.0)
# The brightest light each table tells apart (five to six stops over mid grey and all but white): beyond it, the table's last steps would
# stand for colours so far apart that everything between them went blotchy.
MOST = {"natural": 6.0, "film": 12.0}

AGX_IN = np.array([[0.842479062253094, 0.0784335999999992, 0.0792237451477643], [0.0423282422610123, 0.878468636469772, 0.0791661274605434],
                   [0.0423756549057051, 0.0784336, 0.879142973793104]])
AGX_OUT = np.linalg.inv(AGX_IN)


def smooth_curve(x, contrast, toe, shoulder):
    """Mid grey stays 0.18; `contrast` is the steepness there, `toe` softens the way to black, a higher `shoulder` keeps
    the bright half open longer before it bends towards white (never reached)."""
    p = np.maximum(x / 0.18, 1e-9) ** contrast
    q = 0.18 / (1 - 0.18**shoulder) ** (1 / shoulder) * p
    y = q / (1 + q**shoulder) ** (1 / shoulder)
    return y + toe * np.exp(-p * 6) * 0.18 * (np.maximum(x / 0.18, 0) - p)


NATURAL = (1.28, 0.35, 1.5)  # contrast, toe, shoulder


def natural(c):
    """Open shadows and colours that keep their hue as they get brighter; only very bright light fades to white."""
    c = np.maximum(ue.mul(M_WIDE, c), 0)
    each = smooth_curve(c, *NATURAL)
    peak = np.maximum(c.max(-1, keepdims=True), 1e-9)
    norm = 0.5 * peak + 0.5 * (c @ ue.LUMA)[..., None]
    same = c * smooth_curve(norm, *NATURAL) / np.maximum(norm, 1e-9)
    # From four stops up the hue is let go: light that bright pales, and the table's last steps stay even.
    hold = 0.45 / (1 + (norm / 2.5) ** 4)
    out = (1 - hold) * each + hold * same
    out = ue.mul(M_WIDE_BACK, out)
    y = (out @ ue.LUMA)[..., None]
    out = np.maximum(y + (out - y) * 1.04, 0)
    # Too bright for the screen: towards white at the same lightness, not cut off channel by channel.
    y = np.clip((out @ ue.LUMA)[..., None], 0, 1)
    top = out.max(-1, keepdims=True)
    t = np.where(top > 1, (1 - y) / np.maximum(top - y, 1e-9), 1)
    return y + (out - y) * t


def _mix(k):
    return np.eye(3) * (1 - k) + k / 3


M_WIDE = _mix(0.03)
M_WIDE_BACK = np.linalg.inv(M_WIDE)


def filmic(c):
    """Film stock: AgX's soft shoulder, colours that pale as they get brighter, warm lights and cool shadows."""
    v = np.maximum(ue.mul(AGX_IN, np.maximum(c, 0)), 1e-10)
    v = np.clip((np.log2(v) + 12.47393) / 16.5, 0, 1)
    v = 15.5 * v**6 - 40.14 * v**5 + 31.96 * v**4 - 6.868 * v**3 + 0.4298 * v**2 + 0.1191 * v - 0.00232
    v = np.maximum(v, 0) ** 1.12
    y = (v @ ue.LUMA)[..., None]
    v = y + (v - y) * 1.28
    t = np.clip(y, 0, 1)
    v = v * (1 + (t - 0.4) * np.array([0.05, 0.0, -0.07]))
    return np.clip(np.maximum(ue.mul(AGX_OUT, np.maximum(v, 0)), 0) ** 2.2, 0, 1)


LOOKS = {"natural": natural, "film": filmic}


def table(look):
    g = np.linspace(0, 1, SIZE)
    b, gr, r = np.meshgrid(g, g, g, indexing="ij")
    codes = np.stack([r, gr, b], -1).reshape(-1, 3)
    return ue.to_srgb(LOOKS[look](ue.unfilm(ue.to_linear(codes), SHAPER, MOST[look])))


def lookup(tab, code):
    """The engine's read of the table: smooth between its steps."""
    t = tab.reshape(SIZE, SIZE, SIZE, 3)
    p = np.clip(code, 0, 1) * (SIZE - 1)
    i = np.minimum(p.astype(int), SIZE - 2)
    f = p - i
    out = 0
    for n in range(8):
        d = np.array([n & 1, n >> 1 & 1, n >> 2])
        w = np.prod(np.where(d, f, 1 - f), -1, keepdims=True)
        j = i + d
        out = out + w * t[j[..., 2], j[..., 1], j[..., 0]]
    return out


def through_game(tab, c):
    return lookup(tab, ue.to_srgb(ue.film(c, SHAPER)))


def text(look):
    rows = "\n".join("%.5f %.5f %.5f" % tuple(v) for v in table(look))
    return f"# Made by tools/look/make_curves.py, don't edit.\nTITLE \"{look}\"\nLUT_3D_SIZE {SIZE}\n{rows}\n"


def errors(look):
    rng = np.random.default_rng(1)
    base = rng.random((40000, 3)) ** 1.5 * 0.9 + 0.03
    c = base / base.max(-1, keepdims=True) * 0.18 * 2 ** rng.uniform(-7, 5, (40000, 1))
    d = np.abs(through_game(table(look), c) - ue.to_srgb(LOOKS[look](c))).max(-1) * 255
    return d.mean(), np.percentile(d, 95), d.max()


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--check", action="store_true")
    check = a.parse_args().check
    bad = 0
    OUT.mkdir(exist_ok=True)
    for look in LOOKS:
        path, new = OUT / f"{look}.cube", text(look)
        if check:
            if not path.exists() or path.read_text() != new:
                print(f"{path} is out of date: run tools/look/make_curves.py")
                bad = 1
        else:
            path.write_text(new)
        print(look, "steps of 255 off (mean, 95%%, worst): %.1f %.1f %.1f" % errors(look))
    return bad


if __name__ == "__main__":
    sys.exit(main())
