"""Unreal's film step (the documented Slope/Toe/Shoulder curve in ACES colours) worked out again in numpy, and its way back.

Used by make_curves.py (the colour tables the game loads) and preview.py. Colours are float arrays (..., 3).
"""
import numpy as np

# Linear sRGB (D65) to ACES AP1/AP0 (D60, Bradford), as in ACESCommon.ush.
SRGB_XYZ = np.array([[0.4123907993, 0.3575843394, 0.1804807884], [0.2126390059, 0.7151686788, 0.0721923154], [0.0193308187, 0.1191947798, 0.9505321522]])
D65_D60 = np.array([[1.01303, 0.00610531, -0.014971], [0.00769823, 0.998165, -0.00503203], [-0.00284131, 0.00468516, 0.924507]])
AP1_XYZ = np.array([[0.6624541811, 0.1340042065, 0.1561876870], [0.2722287168, 0.6740817658, 0.0536895174], [-0.0055746495, 0.0040607335, 1.0103391003]])
AP0_XYZ = np.array([[0.9525523959, 0.0, 0.0000936786], [0.3439664498, 0.7281660966, -0.0721325464], [0.0, 0.0, 1.0088251844]])
SRGB_AP1 = np.linalg.inv(AP1_XYZ) @ D65_D60 @ SRGB_XYZ
AP1_SRGB = np.linalg.inv(SRGB_AP1)
AP1_AP0 = np.linalg.inv(AP0_XYZ) @ AP1_XYZ
AP0_AP1 = np.linalg.inv(AP1_AP0)
AP1_Y = AP1_XYZ[1]
LUMA = SRGB_XYZ[1]

ENGINE = dict(slope=0.88, toe=0.55, shoulder=0.26, black=0.0, white=0.04, blue=0.6, gamut=1.0)


def mul(m, c):
    return c @ m.T


def to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - 0.055)


def to_linear(x):
    return np.where(x <= 0.04045, x / 12.92, ((np.maximum(x, 0.0) + 0.055) / 1.055) ** 2.4)


def desat(c, keep):
    y = (c @ AP1_Y)[..., None]
    return y + (c - y) * keep


def curve(x, f):
    """The film curve itself, one channel at a time."""
    lg = np.log10(np.maximum(x, 1e-10))
    slope, toe, shoulder, black, white = f["slope"], f["toe"], f["shoulder"], f["black"], f["white"]
    toe_scale, shoulder_scale = 1 + black - toe, 1 + white - shoulder
    if toe > 0.8:
        toe_match = (1 - toe - 0.18) / slope + np.log10(0.18)
    else:
        bt = (0.18 + black) / toe_scale - 1
        toe_match = np.log10(0.18) - 0.5 * np.log((1 + bt) / (1 - bt)) * (toe_scale / slope)
    straight_match = (1 - toe) / slope - toe_match
    shoulder_match = shoulder / slope - straight_match
    straight = slope * (lg + straight_match)
    t = -black + 2 * toe_scale / (1 + np.exp(-2 * slope / toe_scale * (lg - toe_match)))
    s = (1 + white) - 2 * shoulder_scale / (1 + np.exp(2 * slope / shoulder_scale * (lg - shoulder_match)))
    t = np.where(lg < toe_match, t, straight)
    s = np.where(lg > shoulder_match, s, straight)
    w = np.clip((lg - toe_match) / (shoulder_match - toe_match), 0, 1)
    if shoulder_match < toe_match:
        w = 1 - w
    w = (3 - 2 * w) * w * w
    return t + (s - t) * w


def _glow_red(c):
    """RRT glow and red modifier, on AP0."""
    mx, mn = c.max(-1), c.min(-1)
    sat = (np.maximum(mx, 1e-10) - np.maximum(mn, 1e-10)) / np.maximum(mx, 1e-2)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    chroma = np.sqrt(np.maximum(b * (b - g) + g * (g - r) + r * (r - b), 0))
    yc = (b + g + r + 1.75 * chroma) / 3
    x = (sat - 0.4) / 0.2
    t = np.maximum(1 - np.abs(0.5 * x), 0)
    s = 0.5 * (1 + np.sign(x) * (1 - t * t))
    gain = 0.05 * s
    glow = np.where(yc <= 2 / 3 * 0.08, gain, np.where(yc >= 0.16, 0, gain * (0.08 / np.maximum(yc, 1e-9) - 0.5)))
    c = c * (1 + glow)[..., None]
    hue = np.degrees(np.arctan2(np.sqrt(3) * (c[..., 1] - c[..., 2]), 2 * c[..., 0] - c[..., 1] - c[..., 2]))
    w = np.clip(1 - np.abs(2 * hue / 135), 0, 1)
    w = (w * w * (3 - 2 * w)) ** 2
    out = c.copy()
    out[..., 0] += w * sat * (0.03 - c[..., 0]) * (1 - 0.82)
    return out


BLUE_FIX = np.array([[0.9404372683, -0.0183068787, 0.0778696104], [0.0083786969, 0.8286599939, 0.1629613092], [0.0005471261, -0.0008833746, 1.0003362486]])
BLUE_UNFIX = np.array([[1.06318, 0.0233956, -0.0865726], [-0.0106337, 1.20632, -0.19569], [-0.000590887, 0.00105248, 0.999538]])
WIDE_AP1 = np.linalg.inv(AP1_XYZ) @ np.array([[0.5441691, 0.2395926, 0.1666943], [0.2394656, 0.7021530, 0.0583814], [-0.0023439, 0.0361834, 1.0552183]])


def film(c, f=ENGINE):
    """Linear sRGB scene colour (0.18 mid grey, exposure done) to linear sRGB film colour, before clamping to 0..1."""
    a = mul(SRGB_AP1, c)
    if f["gamut"] > 0:
        y = np.maximum(a @ AP1_Y, 1e-9)
        chroma = a / y[..., None]
        d = ((chroma - 1) ** 2).sum(-1)
        amount = (1 - np.exp2(-4 * d)) * (1 - np.exp2(-4 * f["gamut"] * y * y))
        a = a + (mul(WIDE_AP1 @ AP1_SRGB, a) - a) * amount[..., None]
    if f["blue"] > 0:
        a = a + (mul(AP0_AP1 @ BLUE_FIX @ AP1_AP0, a) - a) * f["blue"]
    w = np.maximum(mul(AP0_AP1, _glow_red(mul(AP1_AP0, a))), 0)
    a = np.maximum(desat(curve(desat(w, 0.96), f), 0.93), 0)
    if f["blue"] > 0:
        a = a + (mul(AP0_AP1 @ BLUE_UNFIX @ AP1_AP0, a) - a) * f["blue"]
    return np.maximum(mul(AP1_SRGB, a), 0)


_x = 10 ** np.linspace(-7, 5, 60001)


def unfilm(c, f, most=1e5):
    """The way back: linear sRGB film colour to the scene colour that gives it, no channel brighter than `most`."""
    y = curve(_x, f)
    a = desat(mul(SRGB_AP1, c), 1 / 0.93)
    w = np.minimum(np.interp(np.clip(a, y[0], y[-1]), y, _x), most)
    if f["gamut"] == 0 and f["blue"] == 0:
        target = mul(AP1_AP0, desat(w, 1 / 0.96))
        s = target.copy()
        for _ in range(30):  # glow and the red step are small: walk back to the colour that lands on it
            s = s + (target - _glow_red(s))
        return mul(AP1_SRGB @ AP0_AP1, s)
    s = mul(AP1_SRGB, w)
    for _ in range(60):
        s = np.maximum(s * np.clip(np.maximum(c, 1e-6) / np.maximum(film(s, f), 1e-6), 0.5, 2) ** 0.6, 1e-7)
    return s
