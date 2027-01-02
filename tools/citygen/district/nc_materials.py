"""The slots of the tower centre's kit (docs/design/city-layers.md): the shared sheets (project files materials/), neon and strips that glow by
themselves, printed signs, and the screens with their adverts. nc_set.py --pictures writes the pictures."""
import json
import os
import re

from calm_metals import SHEETS

HERE = os.path.dirname(os.path.abspath(__file__))
BOOK = os.path.join(HERE, "../../../data/city/district_pieces.json")
NEON = {"Red": (1, .03, .02), "Pink": (1, .06, .42), "Amber": (1, .34, .03), "Cyan": (.05, .85, 1), "Blue": (.05, .16, 1), "Green": (.08, 1, .3), "Violet": (.42, .08, 1), "White": (1, .93, .85),
        "Warm": (1, .62, .3), "Cool": (.62, .82, 1), "Teal": (.06, .9, .75)}


# Coloured bottle glass: what shows of it, and how much of it is solid. And what is in it.
BOTTLES = {"KD_GlassGreen": ((.035, .10, .055), .42), "KD_GlassTeal": ((.05, .16, .16), .34), "KD_GlassSmoke": ((.10, .10, .105), .38)}
FLUIDS = {"KD_FluidAmber": (.20, .065, .016), "KD_FluidGreen": (.12, .20, .09)}


def slots():
    out = set()
    for name, row in json.load(open(BOOK, encoding="utf-8"))["pieces"].items():
        if name.startswith(("NC_", "RS_")):   # and the stalls of the other races (rs_set.py), which wear the same sheets
            out |= set(row["slots"])
    return sorted(out)


def build(picture_mat, glow, simple, clear_glass, advert, office):
    for s in slots():
        if s[3:] in SHEETS and s.startswith("KD_"):   # without clouds: calm_metals.py
            picture_mat(s, *["T_%s%s_%s.jpg" % (a, s[3:], k) for a, k in (("KDC_", "BaseColor"), ("KDC_", "ORM"), ("KD_", "Normal"))])
        elif s == "KD_BlackOak":   # its own sheet is blacker than soot: rs_set.py LIGHTER
            picture_mat(s, "T_KDC_BlackOak_BaseColor.jpg", "T_KD_BlackOak_ORM.jpg", "T_KD_BlackOak_Normal.jpg")
        elif s in BOTTLES:
            clear_glass(s, BOTTLES[s][0], .05, BOTTLES[s][1])
        elif s in FLUIDS:
            simple(s, FLUIDS[s], .05)
        elif s.startswith("KD_"):
            picture_mat(s, *["T_%s_%s.jpg" % (s, k) for k in ("BaseColor", "ORM", "Normal")])
        elif re.match("NC_(NEON|STRIP)_", s):
            glow(s, NEON[s.split("_")[2]], 14.0 if "NEON" in s else 7.0)
        elif s.startswith("NC_PRINT"):
            picture_mat(s, "T_NC_Print%s_BaseColor.jpg" % s[-1], "T_KD_PowderCoat_ORM.jpg", "T_KD_PowderCoat_Normal.jpg", False, "T_NC_Print%s_Emissive.jpg" % s[-1], 3.5)
        elif s == "NC_CLEAR":
            clear_glass(s, (.86, .93, .93), .04)
        elif s == "OFFICE":
            office(s, .85)
        elif s == "NC_WATER":
            simple(s, (.02, .11, .13), .05)
    # Eight pictures to a sheet; `calm`: from which one on they are the Concord's own, which stand still and never flicker.
    advert("NC_SCREENW", "T_NC_AdsLying.jpg", 2, 4, 6, 9.0)
    advert("NC_SCREENT", "T_NC_AdsStanding.jpg", 4, 2, 5, 9.0)
    advert("NC_SCREENK", "T_NC_AdsStrip.jpg", 1, 2, 0, 0.0)
