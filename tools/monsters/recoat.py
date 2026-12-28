"""Another coat of paint or another cloth for a body that is painted already: one colour of its hard sheet turned into another, with all its wear,
rust, grain and trim left as they are. Seconds instead of a bake.

  python3 tools/monsters/recoat.py <who> <folder with its sheets> [<coat> ...]

Writes T_<who>_<coat>_Hard_BaseColor.png (and _Skin_ where the coat has a skin of its own) for pack.py --coat. A new one: a row below."""
import os
import sys

import cv2
import numpy as np

# coat: sheet -> [(the colour it was, the colour it is, how near a point's hue must be, how light it may be at most: teeth and gold are lighter)], linear.
COATS = {
    "MimicCrate": {"sand": {"Hard": [((0.050, 0.061, 0.023), (0.30, 0.215, 0.115), 0.42, 9)]}, "navy": {"Hard": [((0.050, 0.061, 0.023), (0.050, 0.075, 0.115), 0.42, 9)]}},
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


if __name__ == "__main__":
    who, folder = sys.argv[1:3]
    for coat in sys.argv[3:] or COATS[who]:
        for tag, turns in COATS[who][coat].items():
            own = cv2.imread(os.path.join(folder, f"T_{who}_{tag}_BaseColor.png"), cv2.IMREAD_COLOR)[..., ::-1]
            sheet = (own.astype(np.float32) / 255) ** 2.2
            for turn in turns:
                sheet = turned(sheet, *turn)
            out = (np.clip(sheet, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)
            cv2.imwrite(os.path.join(folder, f"T_{who}_{coat}_{tag}_BaseColor.png"), out[..., ::-1])
            print(who, coat, tag, f"{100 * (np.abs(out.astype(int) - own).max(2) > 6).sum() / max((own.max(2) > 3).sum(), 1):.0f}% of the sheet")
