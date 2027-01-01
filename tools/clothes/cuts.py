"""What each garment is (docs/design/casual-clothes.md): its parts and where their edges run on the plain body, in metres there.

A new garment is one entry here, one line in assets/makehuman_garments.json and its name in a def's visual.cuts; paint.py paints
it from its "cloth". Heights on the plain woman (1.56 m): knee .45, crotch .715, hips .80, waist 1.00, bust 1.12, armpit 1.17,
shoulder 1.27; on the plain man (1.75 m): knee .51, crotch .79, hips .93, waist 1.12, chest 1.28, armpit 1.32, shoulder 1.44.
"""
import numpy as np

from shape import ease, smin

FAR = 9.0


def neck(X, J, wide, front, back, vee=0.0):
    """Metres outside the neck's opening: `wide` to each side, so deep in front and behind under the shoulder's height; vee 1: a point."""
    x, y, z = np.abs(X[:, 0]), X[:, 1], X[:, 2]
    top, front, back = J["upperarm_l"][2] + .090, front + .035, back + .035
    f = np.clip((J["upperarm_l"][1] + .035 - y) / .05 + .5, 0, 1)
    f = f * f * (3 - 2 * f)
    deep = back + (front - back) * f
    fall = np.minimum(z - top, 0) / (deep + .001)
    round_ = ((x / wide) ** 2.7 + np.abs(fall) ** 2.7) ** (1 / 2.7)
    point = x / wide + np.abs(fall)
    pointed = vee * f
    return ((round_ * (1 - pointed) + point * pointed) - 1) * np.where(fall < 0, np.minimum(wide, deep) * .5 + wide * .5, wide)


def armhole(X, J, out, low, scoop=.09, racer=0.0):
    """Metres inside a sleeveless top's armholes: `out` from the middle at the shoulder, cut in below it; racer: how far it runs in behind."""
    x, y, z = np.abs(X[:, 0]), X[:, 1], X[:, 2]
    sh = J["upperarm_l"][2]
    behind = ease(J["upperarm_l"][1] - .01, J["upperarm_l"][1] + .03, y)
    cut = np.clip((sh - low - z) / .07, 0, 1) ** 2 * scoop
    run_in = racer * behind * np.exp(-((z - (sh - .045)) / .050) ** 2)
    return out + cut - run_in - x


def tee(hem, wide, front, back, sleeve, vee=0.0):
    def inside(X, arms, J, along):
        d = smin(neck(X, J, wide, front, back, vee), X[:, 2] - hem, .01)
        return np.minimum(d, np.where(arms, sleeve - along, FAR))
    return inside


def sleeveless(hem, wide, front, back, out, low, vee=0.0, racer=0.0, scoop=.09):
    def inside(X, arms, J, along):
        d = smin(neck(X, J, wide, front, back, vee), armhole(X, J, out, low, scoop, racer), .012)
        d = np.where(arms, np.minimum(d, -.004), d)
        return np.where(X[:, 2] < hem + .08, np.minimum(d, X[:, 2] - hem), d)
    return inside


def bustier(hem, top, dip, behind):
    """A top without shoulders (straps are parts of their own): straight behind, two soft curves in front."""
    def inside(X, arms, J, along):
        x, y, z = np.abs(X[:, 0]), X[:, 1], X[:, 2]
        f = ease(J["upperarm_l"][1] + .005, J["upperarm_l"][1] - .05, y)
        edge = behind + (top - dip * np.exp(-(x / .038) ** 2) - behind) * f - .020 * np.exp(-((x - .150) / .03) ** 2)
        return np.where(arms, -.004, np.minimum(edge - z, z - hem))
    return inside


def torn(inside, hem, deep=.007):
    """The same top with its hem torn off by hand: no two centimetres of it end at one height."""
    def ragged(X, arms, J, along):
        turn = np.arctan2(X[:, 0], -X[:, 1] + .02)
        up = deep * (np.sin(turn * 7 + .6) + .6 * np.sin(turn * 17 + 2.1) + .4 * np.sin(turn * 31)) / 2
        return np.where(X[:, 2] < hem + .06, np.minimum(inside(X, arms, J, along), X[:, 2] - hem - up - deep), inside(X, arms, J, along))
    return ragged


def open_front(inside, top, foot, high, low):
    """The same top left open down the middle: half so wide at the height `high`, and at `low`."""
    def parted(X, arms, J, along):
        half = np.interp(X[:, 2], (low, high), (foot, top))
        front = X[:, 1] < J["upperarm_l"][1]
        return np.where(front, np.minimum(inside(X, arms, J, along), np.abs(X[:, 0]) - half), inside(X, arms, J, along))
    return parted


def legs(waist, hem, rise=.012):
    def inside(X, arms, J, along):
        w = waist + rise * np.clip((X[:, 1] - J["thigh_l"][1]) / .1, -1, 1)
        d = np.minimum(w - X[:, 2], X[:, 2] - hem)
        return np.where(arms, -.004, d)
    return inside


def under(waist, hem):
    """The short lining every skirt and dress has: nothing shows when it swings."""
    return {"kind": "cut", "inside": legs(waist, hem), "legs": True, "gap": .0024, "hem": .0012, "low": hem, "crotch": .715, "taut": 14, "lining": True}


CUTS = {
    "SportsBra": {"sex": "f", "cloth": "sport", "parts": [
        {"kind": "cut", "inside": sleeveless(1.043, .066, .112, .075, .125, .050, racer=.070), "gap": .0026, "taut": 12, "least": .0020}]},
    "CropTee": {"sex": "f", "cloth": "jersey", "parts": [
        {"kind": "cut", "inside": tee(1.005, .074, .058, .020, .100), "gap": .0040, "taut": 12, "from": 1.115, "loose": .010, "taper": .10, "folds": .005,
         "sleeve": .009, "sleeve_long": .10}]},
    "Camisole": {"sex": "f", "cloth": "satin", "parts": [
        {"kind": "cut", "inside": bustier(.875, 1.175, .024, 1.120), "gap": .0032, "taut": 10, "from": 1.11, "loose": .012, "taper": .12, "folds": .006},
        {"kind": "strap", "front": (.082, 1.170), "back": (.070, 1.118), "wide": .009}]},
    "SkirtDenim": {"sex": "f", "cloth": "denim", "parts": [
        {"kind": "skirt", "top": .950, "hem": .578, "gap": .0055, "flare": .10, "folds": .0022, "waves": (3, 5, 8), "band": .036},
        under(.850, .598)]},
    "SkirtPleated": {"sex": "f", "cloth": "twill", "parts": [
        {"kind": "skirt", "top": .975, "hem": .575, "gap": .0045, "flare": .30, "folds": .016, "pleats": 26, "band": .034, "columns": 208},
        under(.850, .598)]},
    "ShortsDenim": {"sex": "f", "cloth": "denim", "parts": [
        {"kind": "cut", "inside": legs(.955, .592), "legs": True, "gap": .0040, "hem": .011, "low": .592, "crotch": .715, "taut": 9}]},
    "Leggings": {"sex": "f", "cloth": "sport", "parts": [
        {"kind": "cut", "inside": legs(.975, .115), "legs": True, "gap": .0022, "hem": .0, "low": .115, "crotch": .715, "taut": 9, "least": .0016}]},
    "SunDress": {"sex": "f", "cloth": "print", "parts": [
        {"kind": "cut", "inside": bustier(.985, 1.180, .034, 1.110), "gap": .0032, "taut": 12},
        {"kind": "strap", "front": (.084, 1.176), "back": (.068, 1.108), "wide": .014},
        {"kind": "skirt", "top": 1.000, "hem": .500, "gap": .0058, "flare": .30, "folds": .013, "waves": (8, 11, 15, 19), "band": .022, "dip": .004, "columns": 192, "rows": 34},
        under(.850, .598)]},
    "WrapDress": {"sex": "f", "cloth": "crepe", "parts": [
        {"kind": "cut", "inside": tee(.985, .084, .165, .030, .115, vee=.8), "gap": .0038, "taut": 11, "sleeve": .010, "sleeve_long": .115},
        {"kind": "skirt", "top": 1.000, "hem": .405, "gap": .0060, "flare": .19, "folds": .010, "waves": (6, 9, 13), "band": .030, "dip": .006, "columns": 176, "rows": 38},
        under(.850, .598)]},
    "KnitDress": {"sex": "f", "cloth": "rib", "parts": [
        {"kind": "cut", "inside": sleeveless(.985, .078, .088, .055, .126, .045, scoop=.080), "gap": .0034, "taut": 12},
        {"kind": "skirt", "top": .998, "hem": .420, "gap": .0046, "flare": .0, "folds": .0030, "waves": (3, 5, 7), "band": .006, "rows": 38},
        under(.850, .598)]},
    # Wren Kessock's outfit (docs/design/story.md): a band's shirt with sleeves and hem torn off, studded tartan, a cut-off denim jacket.
    "PunkTop": {"sex": "f", "cloth": "tour", "parts": [
        {"kind": "cut", "inside": torn(sleeveless(.985, .088, .082, .030, .138, .078, scoop=.060), .985), "gap": .0036, "taut": 12, "from": 1.115, "loose": .007, "taper": .12, "folds": .004}]},
    "PunkSkirt": {"sex": "f", "cloth": "tartan", "parts": [
        {"kind": "skirt", "top": .965, "hem": .580, "gap": .0050, "flare": .30, "folds": .015, "pleats": 22, "band": .040, "columns": 220},
        under(.850, .598)]},
    "PunkVest": {"sex": "f", "cloth": "battle", "parts": [
        {"kind": "cut", "inside": open_front(sleeveless(.965, .080, .070, .018, .150, .070, scoop=.050), .046, .062, 1.20, .965), "gap": .0105, "taut": 12, "from": 1.115, "loose": .022,
         "taper": .12, "folds": .003, "least": .0095}]},
    "ShortsChino": {"sex": "m", "cloth": "twill", "parts": [
        {"kind": "cut", "inside": legs(1.040, .560), "legs": True, "gap": .0045, "hem": .018, "low": .560, "crotch": .791, "taut": 9}]},
    "MuscleTee": {"sex": "m", "cloth": "jersey", "parts": [
        {"kind": "cut", "inside": sleeveless(.930, .078, .066, .024, .160, .060, scoop=.045), "gap": .0042, "taut": 11, "from": 1.27, "loose": .012, "taper": .16, "folds": .005,
         "middle": -.02}]},
    "Henley": {"sex": "m", "cloth": "waffle", "parts": [
        {"kind": "cut", "inside": tee(.925, .078, .050, .020, .165), "gap": .0042, "taut": 11, "from": 1.27, "loose": .012, "taper": .16, "folds": .005,
         "sleeve": .009, "sleeve_long": .165, "middle": -.02}]},
}
