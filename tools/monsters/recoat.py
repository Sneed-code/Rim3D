"""Another coat of paint or another cloth for a body that is painted already: one colour of its hard sheet turned into another, with all its wear,
rust, grain and trim left as they are. Seconds instead of a bake.

  python3 tools/monsters/recoat.py <who> <folder with its sheets> [<coat> ...]

  python3 tools/monsters/recoat.py <who> <folder> --lift      nothing blacker than soot (check_surfaces.py "dark"): what is darker is brought up to it, on all its colour sheets

Writes T_<who>_<coat>_Hard_BaseColor.png (and _Skin_ where the coat has a skin of its own) for pack.py --coat. A new one: a row below."""
import glob
import os
import sys

import cv2
import numpy as np

# coat: sheet -> [(the colour it was, the colour it is, how near a point's hue must be, how light it may be at most: teeth and gold are lighter)], linear.
COATS = {
    "MimicCrate": {"sand": {"Hard": [((0.050, 0.061, 0.023), (0.30, 0.215, 0.115), 0.34, 0.36)]}, "navy": {"Hard": [((0.050, 0.061, 0.023), (0.050, 0.075, 0.115), 0.34, 0.36)]}},
    "MimicChest": {"painted": {"Hard": [((0.100, 0.058, 0.034), (0.028, 0.072, 0.066), 0.30, 0.45)]}},
    "Mindleech": {"umber": {"Hard": [((0.014, 0.006, 0.016), (0.046, 0.021, 0.009), 0.55, 0.16)], "Skin": [((0.150, 0.095, 0.140), (0.085, 0.120, 0.135), 0.9, 9)]}},
    "MindHusk": {"ashen": {"Hard": [((0.026, 0.020, 0.015), (0.082, 0.077, 0.070), 0.35, 0.22)], "Skin": [((0.125, 0.150, 0.133), (0.200, 0.150, 0.120), 0.9, 9)]}},
}


def turned(sheet, was, now, near, most):
    """`sheet` (linear) with `was` made `now`: what is lighter or darker than it stays so."""
    was, now = np.asarray(was, np.float32), np.asarray(now, np.float32)
    light = sheet.sum(2, keepdims=True) + 1e-5
    far = np.abs(sheet / light - was / was.sum()).sum(2, keepdims=True)
    much = np.clip((near - far) / (near * 0.45), 0, 1) * np.clip((most * 1.4 - light) / (most * 0.4), 0, 1)
    return sheet * (1 - much) + now * np.clip(light / was.sum(), 0, 2.6) * much


def lifted(sheet, least=0.026):
    """No darker than soot, softly: what is a little lighter hardly changes, and its own colour stays."""
    light = (sheet @ np.array((0.2126, 0.7152, 0.0722), np.float32))[..., None]
    up = np.sqrt(light * light + least * least)
    much = np.clip(light / least, 0, 1)
    return np.where(sheet.max(2, keepdims=True) > 1e-4, sheet * (up / np.maximum(light, 1e-4)) * much + (sheet * 0.5 + up * 0.75) * (1 - much), sheet)


if __name__ == "__main__":
    who, folder = sys.argv[1:3]
    if "--lift" in sys.argv:
        for file in sorted(glob.glob(os.path.join(folder, f"T_{who}_*BaseColor.png"))):
            sheet = lifted((cv2.imread(file, cv2.IMREAD_COLOR).astype(np.float32)[..., ::-1] / 255) ** 2.2)
            cv2.imwrite(file, (np.clip(sheet, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)[..., ::-1])
        sys.exit()
    for coat in sys.argv[3:] or COATS[who]:
        for tag, turns in COATS[who][coat].items():
            own = cv2.imread(os.path.join(folder, f"T_{who}_{tag}_BaseColor.png"), cv2.IMREAD_COLOR)[..., ::-1]
            sheet = (own.astype(np.float32) / 255) ** 2.2
            for turn in turns:
                sheet = turned(sheet, *turn)
            out = (np.clip(sheet, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)
            cv2.imwrite(os.path.join(folder, f"T_{who}_{coat}_{tag}_BaseColor.png"), out[..., ::-1])
            print(who, coat, tag, f"{100 * (np.abs(out.astype(int) - own).max(2) > 6).sum() / max((own.max(2) > 3).sum(), 1):.0f}% of the sheet")
