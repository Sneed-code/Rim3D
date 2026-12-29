"""The orc as it was before sneed's pictures: MakeHuman's sliders and pushes (mh_races.py until 2026-12-29). The fit of the woman's body starts from its hands and feet."""
import sys
sys.path.insert(0, "/home/user/rim3d/tools/makehuman")
from mh_races import both, push  # noqa: E402
ORC = {
    # A brute's skull: brow ridge right across, low sloping forehead, deep small eyes, flat broad nose, the lower jaw heavier than the
    # upper and in front of it, cheekbones wide; bull neck, thick hands and feet.
    "orc": {
        "head": {"head-square": 0.35, "forehead-trans-backward": 0.7, "forehead-temple-decr": 0.5, "nose-flaring-incr": 1.0,
                 "nose-width1-incr": 0.9, "nose-width2-incr": 1.0, "nose-width3-incr": 0.9, "nose-point-width-incr": 1.0,
                 "nose-nostrils-width-incr": 0.8, "nose-nostrils-angle-up": 0.7, "nose-scale-vert-decr": 0.35, "nose-point-up": 0.45,
                 "nose-hump-decr": 0.4, "mouth-scale-horiz-incr": 0.9, "mouth-lowerlip-volume-incr": 0.35,
                 "mouth-upperlip-volume-decr": 0.4, "mouth-angles-down": 0.35, "chin-width-incr": 0.6, "chin-cleft-incr": 0.3,
                 **both("eye-scale-decr", 0.30), **both("eye-bag-incr", 0.35), **both("cheek-inner-decr", 0.4),
                 **both("ear-shape-pointed", 0.9), **both("ear-scale-incr", 0.35), **both("ear-rot-backward", 0.5),
                 **both("ear-wing-incr", 0.7), **both("ear-lobe-incr", 0.4)},
        "body": {"neck-scale-horiz-incr": 0.9, "neck-scale-depth-incr": 0.7, "neck-back-scale-depth-incr": 0.6,
                 "torso-scale-depth-incr": 0.45, "torso-scale-horiz-incr": 0.35, "torso-muscle-dorsi-incr": 0.6,
                 **both("upperarm-shoulder-muscle-incr", 0.7), **both("lowerarm-muscle-incr", 0.9),
                 **both("lowerarm-scale-horiz-incr", 0.5), **both("upperarm-scale-horiz-incr", 0.3)},
        "hands": {**both("hand-scale-incr", 0.55), **both("hand-fingers-diameter-incr", 1.0),
                  **both("hand-fingers-length-decr", 0.35), "measure-wrist-circ-incr": 0.8},
        "feet": {**both("foot-scale-incr", 0.35), **both("foot-scale-horiz-incr", 0.7), "measure-ankle-circ-incr": 0.6},
        "bones": [
            push((0, 2.0, 7.2), (7.0, 4.0, 3.2), (0, 1.9, -0.5)),           # the forehead falls back at once
            push((0, 9.0, 10.5), (7.0, 7.0, 4.5), (0, 0.6, -0.9)),          # a low crown
            push((0, 0.0, 2.2), (1.6, 2.0, 1.1), (0, -0.9, -0.15)),         # the ridge: over the nose,
            push((2.9, 0.4, 2.3), (1.9, 2.0, 1.0), (0.1, -1.25, -0.25)),    # over the eye,
            push((5.0, 2.2, 1.9), (1.5, 2.0, 1.1), (0.55, -0.75, -0.2)),    # and round its corner
            push((3.2, 0.6, 0.0), (1.6, 2.2, 1.0), (0, 0.75, 0.05)),        # the eyes deep under it
            push((5.9, 3.4, -2.3), (1.9, 2.6, 1.3), (0.85, -0.55, 0.1)),    # cheekbones
            push((0, -2.0, -1.4), (1.1, 2.2, 1.7), (0, 0.65, 0)),           # the bridge flat
            push((0, 0, -6.2), (3.6, 3.2, 2.3), (0, -0.85, 0)),             # the mouth stands forward
            push((0, 0.5, -9.6), (4.2, 4.5, 2.6), (0, -1.75, -0.75)),       # the lower jaw more, and deep
            push((0, -0.6, -7.5), (2.8, 2.0, 0.9), (0, -0.55, 0.12)),       # its lip in front of the upper
            push((3.6, 2.0, -9.6), (2.2, 3.0, 1.9), (0.7, -0.35, -0.35)),
            push((6.2, 7.6, -7.4), (2.4, 3.4, 2.8), (1.35, 0.2, -0.45)),    # the corners of the jaw
            push((6.0, 5.2, -4.8), (1.7, 2.5, 2.2), (0.65, 0, 0)),          # and the chewing muscle on it
            push((2.05, -0.9, -8.3), (0.85, 1.4, 1.0), (0.12, -0.42, 0.05)),  # over the tusks' roots
            push((2.3, -0.4, -4.4), (0.8, 1.6, 1.2), (0.1, 0.40, 0)),       # the fold from nose to mouth
        ],
        "f": {"soft": 0.68, "builds": {"BigBoned": 0.5, "Muscular": 0.75, "Massive": 0.12, "Heavy": 0.1},
              "head": {"mouth-upperlip-volume-decr": 0.0, "mouth-lowerlip-volume-incr": 0.5, "nose-flaring-incr": 0.75, "chin-width-incr": 0.3}},
        "builds": {"BigBoned": 0.8, "Muscular": 1.0, "Massive": 0.38, "Heavy": 0.15},
    },
}["orc"]
