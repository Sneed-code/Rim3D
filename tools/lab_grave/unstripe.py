"""Takes warning stripes and safety yellow off finished models (sneed: no safety colours on buildings):
python3 unstripe.py <in folder> <out folder> [Name ...]        reads and writes <folder>/<Name>/<Name>.glb

Works on the texture sheets inside the GLB (colour and shine), nothing else in the file changes. Two rules, by pixel:
- narrow yellow (stripes, trim, warning signs) takes the dark paint beside it, so a striped plate becomes one dark worn plate;
- broad yellow (drums, hoppers, panels) becomes the dull paint named in BROAD.
The scratches, chips and rust of the old paint stay. Whatever glows (lamps, screens) is never touched, nor are the areas in KEEP."""
import io
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as nd

# The vat was measured by hand first: [x0, y0, x1, y1] of each striped patch, [x, y] of the worn steel to lay there, on a 2048 sheet.
PATCHES = {"GrowthVat": ([[1596, 1276, 1854, 1314], [0, 1792, 106, 1816], [832, 1796, 938, 1816]], [20, 172])}
# Dull paint for broad yellow, per model (sRGB). Models not named keep their broad yellow.
BROAD = {"Autobong": (112, 112, 104), "MechBooster": (120, 120, 112), "MechRecharger": (98, 102, 92), "SubcoreEncoder": (104, 108, 108),
         "ToxifierGenerator": (104, 106, 92), "WastepackAtomizer": (92, 98, 88), "BandNode": (110, 112, 104),
         "MechGestator": (100, 104, 98), "SerumCentrifuge": (84, 92, 94), "SubcoreSoftscanner": (96, 104, 104)}
# Half width in pixels up to which yellow counts as narrow; the landing beacon's stripes are huge.
NARROW = {"ShipLandingBeacon": 60, "BiosculpterPod": 30, "SubcoreEncoder": 40}
# Yellow that is right: [x0, y0, x1, y1] on a 2048 sheet (serum in glass vials, a dial).
KEEP = {"MultiAnalyzer": [[0, 1780, 2048, 2048]], "SerumCentrifuge": [[0, 0, 1240, 170], [1860, 0, 2048, 2048]]}
# How strong a colour must be to count as yellow paint; the booster's panels are a pale yellow.
PALE = {"MechBooster": .3}
ALL = "Autobong BandNode BiosculpterPod CryptosleepCasket GeneAssembler GeneBank GeneExtractor HoldingPlatform MechBooster MechGestator " \
      "MechRecharger MultiAnalyzer NeuralSupercharger OrbitalScanner OxygenPump SerumCentrifuge ShipLandingBeacon SubcoreEncoder " \
      "SubcoreRipscanner SubcoreSoftscanner ToxifierGenerator VacBarrier WastepackAtomizer GrowthVat".split()


def patches(sheets, name):
    rects, (sx, sy) = PATCHES[name]
    for kind, a in sheets.items():
        for x0, y0, x1, y1 in rects:
            a[y0:y1, x0:x1] = 0 if kind == "Emissive" else a[sy:sy + y1 - y0, sx:sx + x1 - x0].copy()
    return len(rects), 0


def spread(img, weight, sigma):
    """The colour of the weighted pixels, spread outwards; and how much of it reaches each pixel."""
    w = nd.gaussian_filter(weight, sigma)
    return np.stack([nd.gaussian_filter(img[..., k] * weight, sigma) for k in range(img.shape[2])], -1) / np.maximum(w, 1e-6)[..., None], w


def repaint(sheets, name):
    col, orm, glow = sheets["BaseColor"], sheets["ORM"], sheets["Emissive"]
    c = col[..., :3].astype(np.float32)
    hi, lo = c.max(-1), c.min(-1)
    hue = 60 * (c[..., 1] - c[..., 2]) / np.maximum(hi - lo, 1)  # only means something where red leads
    yellow = (c[..., 0] >= hi) & (hue > 28) & (hue < 58) & (hi > 95) & ((hi - lo) / np.maximum(hi, 1) > PALE.get(name, .48))
    yellow &= nd.maximum_filter(glow[..., :3].max(-1), 5) < 24
    for x0, y0, x1, y1 in KEEP.get(name, []):
        yellow[y0:y1, x0:x1] = False
    lab, n = nd.label(nd.binary_closing(yellow, iterations=1))
    size = np.bincount(lab.ravel(), minlength=n + 1)
    keep = size >= 10
    keep[0] = False
    yellow = keep[lab] & yellow | (keep[lab] & (nd.uniform_filter(yellow.astype(np.float32), 3) > .5))
    lim = NARROW.get(name, 13)
    core = nd.distance_transform_edt(np.pad(nd.binary_closing(yellow, iterations=2), 1))[1:-1, 1:-1]
    wide = nd.maximum(core, lab, index=np.arange(n + 1)) > lim
    wide[0] = False
    broad = yellow & wide[lab]
    pure = yellow & ~wide[lab]
    # The stripe's own soft edge and the paint worn half through: yellowish, right beside it. Clean neighbours stay as they are.
    tinted = (hue > 18) & (hue < 62) & (c[..., 0] >= hi) & (hi - lo > .16 * hi) & (hi > 48)
    thin = pure | nd.binary_dilation(pure, iterations=4) & tinted & ~broad
    lum = c @ np.array([.3, .59, .11], np.float32)
    out, rough = c.copy(), orm[..., :3].astype(np.float32)
    if thin.any():
        free = ~nd.binary_dilation(yellow, iterations=2) & ~thin
        dark = (free & (lum < 75)).astype(np.float32)
        sigma = 16 if lim > 20 else 7
        near, wn = spread(c, dark, sigma)
        far, _ = spread(c, free.astype(np.float32), sigma * 2)
        k = np.clip(wn / .04, 0, 1)[..., None]
        fill = near * k + far * (1 - k)
        inner = nd.binary_erosion(pure, iterations=1)
        m, _ = spread(lum[..., None], inner.astype(np.float32), 5)
        grain = np.where(inner, np.clip(lum / np.maximum(m[..., 0], 1), .75, 1.3), 1)
        out[thin] = (fill * grain[..., None])[thin]
        rn, _ = spread(rough, dark, sigma)
        rough[thin] = (rn * k + rough * (1 - k))[thin]
    if broad.any() and name in BROAD:
        edge = nd.gaussian_filter(nd.binary_dilation(broad, iterations=2).astype(np.float32), .8)[..., None]
        mid = np.median(lum[broad])
        paint = np.array(BROAD[name], np.float32) * (lum / mid)[..., None]
        out = out * (1 - edge) + (paint * .92 + c * .08) * edge
    col[..., :3] = np.clip(out, 0, 255).round()
    orm[..., :3] = np.clip(rough, 0, 255).round()
    return int(thin.sum()), int(broad.sum()) if name in BROAD else 0


def one(src, dst, name):
    raw = Path(src).read_bytes()
    n = struct.unpack("<I", raw[12:16])[0]
    doc, blob = json.loads(raw[20:20 + n]), raw[28 + n:]
    sheets, view = {}, {}
    for im in doc["images"]:
        kind = im["name"].split("_")[-1]
        if "Glass" in im["name"]:
            continue
        v = doc["bufferViews"][im["bufferView"]]
        at = v.get("byteOffset", 0)
        sheets[kind], view[kind] = np.array(Image.open(io.BytesIO(blob[at:at + v["byteLength"]]))), im["bufferView"]
    was = {k: a.copy() for k, a in sheets.items()}
    done = (patches if name in PATCHES else repaint)(sheets, name)
    new = {}
    for kind, a in sheets.items():
        if (a != was[kind]).any():
            f = io.BytesIO()
            Image.fromarray(a).save(f, "PNG")
            new[view[kind]] = f.getvalue()
    out = b""
    for i, v in enumerate(doc["bufferViews"]):
        at = v.get("byteOffset", 0)
        part = new.get(i, blob[at:at + v["byteLength"]])
        v["byteOffset"], v["byteLength"] = len(out), len(part)
        out += part + b"\0" * (-len(part) % 4)
    doc["buffers"][0]["byteLength"] = len(out)
    head = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode()
    head += b" " * (-len(head) % 4)
    Path(dst).parent.mkdir(parents=True, exist_ok=True)
    Path(dst).write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(out)) + struct.pack("<I4s", len(head), b"JSON") + head
                          + struct.pack("<I4s", len(out), b"BIN\0") + out)
    print(name, "narrow, broad:", *done, flush=True)


if __name__ == "__main__":
    a, b = sys.argv[1:3]
    for m in sys.argv[3:] or ALL:
        one(f"{a}/{m}/{m}.glb", f"{b}/{m}/{m}.glb", m)
