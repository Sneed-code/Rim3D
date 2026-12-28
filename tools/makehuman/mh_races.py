"""The races that are people with bodies of their own (docs/design/races.md "The looks"; sneed 2026-12-23: "the others need different
looking features on bodies etc as they are different races"), written as ordinary MakeHuman target files,
assets/mh_races/<f|m>_<race>_<part>.target.gz, which creator.json's morphs name as "{races}/m_orc_head". From there on they are
shapes of the body like any other: garments, hair, eyes, faces and builds follow by the usual steps.

A race is rules, not a sculpt: MakeHuman's own sculpted targets (CC0) for what they know (a nose's width, an ear's point) and, for the
bones under the face that no human slider has, pushes at places of the skull, given in centimetres on the average man's head from the
point between the eyes (x to the side, y back, z up) and scaled to any other head. Eyeballs stay round: whatever moves the skin round
them moves the ball as one piece.

    python tools/makehuman/mh_races.py <MakeHuman data folder>     (needs numpy; the folder is mh_data.py's or MakeHuman's own)"""
import gzip
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_builds

OUT = os.path.join(HERE, "..", "..", "assets", "mh_races")
PARTS = ("head", "body", "hands", "feet")   # hands and feet apart: gloves and shoes are made for the pawn's own


def both(name, w):
    return {"l-" + name: w, "r-" + name: w}


def push(at, size, move):
    """Skin round `at` (a soft ball of `size`, one number or three) moves by `move`; the other side by its mirror picture."""
    size = (size,) * 3 if np.isscalar(size) else size
    return np.array(at, float), np.array(size, float), np.array(move, float)


# ---------------------------------------------------------------- the races
# MakeHuman's "eye-corner1" is the outer corner, "corner2" the inner one.
# "targets": MakeHuman's own, by part. "bones": pushes on the head in the order they are done. "ears": MakeHuman's
# too, a part of their own. "f": what is different on a woman ("soft": how much of the pushes she has).
RACES = {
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
    # Small, dry and sharp: a wedge of a face with wide cheekbones and a narrow jaw, big slanting eyes, two ridges of bone running
    # up the forehead into the horns, bat's ears, long fingers and toes.
    "imp": {
        "head": {"head-invertedtriangular": 0.9, "head-scale-depth-decr": 0.3, "chin-triangle": 1.0, "chin-width-decr": 0.9,
                 "chin-bones-decr": 0.8, "chin-prominent-incr": 0.5, "nose-point-width-decr": 0.7, "nose-scale-horiz-decr": 0.35,
                 "nose-hump-incr": 0.35, "nose-point-down": 0.15, "nose-flaring-incr": 0.35,
                 "mouth-scale-horiz-incr": 0.75, "mouth-lowerlip-volume-decr": 0.4, "mouth-upperlip-volume-decr": 0.4,
                 "mouth-angles-up": 0.35, "forehead-temple-incr": 0.5, "eyebrows-angle-down": 0.3,
                 **both("cheek-bones-incr", 0.25), **both("cheek-volume-decr", 0.4), **both("cheek-inner-decr", 0.3),
                 **both("cheek-trans-up", 0.4), **both("eye-height2-decr", 0.4), **both("eye-scale-incr", 0.6), **both("eye-corner1-up", 1.0),
                 **both("eye-corner2-down", 0.35)},
        "body": {"neck-scale-horiz-decr": 0.6, "neck-scale-depth-decr": 0.3, "torso-scale-depth-decr": 0.3,
                 **both("lowerarm-scale-horiz-decr", 0.4), **both("lowerleg-scale-horiz-decr", 0.4), "measure-waist-circ-decr": 0.5},
        "hands": {**both("hand-fingers-length-incr", 1.0), **both("hand-fingers-diameter-decr", 0.45), **both("hand-scale-incr", 0.25)},
        "feet": {**both("foot-scale-depth-incr", 0.6), **both("foot-scale-horiz-decr", 0.3)},
        "bones": [
            push((1.5, 0.0, 3.0), (0.75, 1.5, 0.9), (0, -0.40, 0)),         # the ridges, from the brow
            push((2.3, 0.5, 4.4), (0.75, 1.6, 0.9), (0.05, -0.45, 0.08)),
            push((3.1, 1.5, 5.9), (0.95, 1.7, 1.0), (0.12, -0.52, 0.22)),   # to a boss under each horn
            push((3.6, 2.6, 7.2), (1.3, 1.6, 1.2), (0.25, -0.40, 0.42)),
            push((0, 0.3, 4.6), (0.9, 1.6, 2.0), (0, 0.22, 0)),             # hollow between them
            push((4.4, 1.6, 2.2), (1.3, 1.8, 0.8), (0.25, -0.40, 0.35)),    # brows flying up and out
            push((5.8, 3.4, -1.6), (1.6, 2.2, 0.9), (0.22, -0.40, 0.35)),   # cheekbones high and sharp
            push((4.6, 3.2, -5.2), (1.6, 2.4, 1.6), (-0.38, 0.20, 0)),      # the cheek under them hollow
            push((5.6, 7.4, -7.2), (2.2, 3.2, 2.6), (-0.60, 0, 0.45)),      # a slight jaw
            push((0, 0.8, -10.8), (1.3, 2.2, 1.5), (0, -0.75, -0.85)),      # a chin like a point
            push((0, 0.6, -6.4), (3.0, 2.6, 2.0), (0, -0.25, 0)),
        ],
        "ears": {**both("ear-shape-pointed", 2.2), **both("ear-wing-incr", 1.6), **both("ear-scale-incr", 0.5)},
        "f": {"soft": 0.8, "head": {"mouth-lowerlip-volume-decr": 0.0, "mouth-upperlip-volume-decr": 0.0, "nose-hump-incr": 0.2},
              "builds": {"Thin": 0.55, "Muscular": 0.35}},
        "builds": {"Thin": 0.65, "Muscular": 0.5},
    },
    # Fine but strong: a long oval with high broad cheekbones over cheeks that are flat, not starved, a straight short nose with a fine
    # bridge, almond eyes set deep and a little aslant under a clear brow, full lips, a clean jaw and a firm chin, a long neck, long hands,
    # and ears a hand's length, up and out past the hair. Who is broad, lean, soft or hard among them is RaceFaces.json's faces, not here.
    "drow": {
        "head": {"head-oval": 0.2, "head-scale-horiz-decr": 0.2, "chin-width-decr": 0.35, "chin-triangle": 0.2,
                 "chin-prominent-incr": 0.30, "nose-scale-vert-decr": 0.6, "nose-scale-depth-decr": 0.5, "nose-point-width-decr": 0.8, "nose-greek-incr": 0.2,
                 "nose-scale-horiz-decr": 0.45, "nose-width1-decr": 0.35, "nose-width2-decr": 0.45, "nose-hump-decr": 0.5,
                 "nose-flaring-decr": 0.3, "nose-point-up": 0.5, "mouth-lowerlip-volume-incr": 0.2,
                 "mouth-upperlip-volume-incr": 0.15, "mouth-cupidsbow-incr": 0.4, "mouth-scale-horiz-incr": 0.3,
                 "eyebrows-angle-down": 0.1, "mouth-trans-up": 0.35, **both("eye-height1-decr", 0.2), **both("eye-height2-decr", 0.15),
                 **both("cheek-trans-up", 0.15),
                 "chin-bones-incr": 0.35, **both("eye-scale-incr", 0.7), **both("eye-corner1-up", 0.55), **both("eye-corner2-down", 0.15), **both("eye-trans-in", 0.15)},
        "body": {"neck-scale-horiz-decr": 0.5, "neck-scale-depth-decr": 0.3, "torso-scale-depth-decr": 0.25,
                 "measure-waist-circ-decr": 0.4, **both("lowerarm-scale-horiz-decr", 0.3)},
        "hands": {**both("hand-fingers-length-incr", 0.9), **both("hand-fingers-diameter-decr", 0.6)},
        "feet": {**both("foot-scale-horiz-decr", 0.5)},
        "bones": [
            push((3.0, 0.2, 2.2), (2.2, 1.8, 0.9), (0, -0.25, 0.05)),       # a clear brow over the eye,
            push((4.6, 1.6, 2.4), (1.4, 1.8, 0.8), (0.08, -0.25, 0.28)),    # its outer end high
            push((5.8, 3.2, -1.9), (2.2, 2.6, 1.6), (0.0, -0.12, 0.12)),   # cheekbones, over full cheeks
            push((6.0, 7.4, -7.0), (2.0, 3.0, 2.0), (0.0, 0, -0.10)),       # the jaw's corner to be seen
            push((0, 0.4, -9.8), (2.2, 2.4, 1.5), (0, -0.28, -0.10)),       # a firm chin
        ],
        "ears": {**both("ear-shape-pointed", 2.0), **both("ear-wing-incr", 0.8)},
        # Fitted, not set by eye: each face's eyes, lips, nose, cheeks and jaw to a table of measures against the face's
        # height (docs/design/photoreal-people.md "Drow heads"). No push here may dent a cheek.
        # Fitted, not set by eye: each face's eyes, lips, nose, cheeks and jaw to a table of measures against the face's
        # height (docs/design/photoreal-people.md "Drow heads"). No push here may dent a cheek.
        # Fitted, not set by eye: each face's eyes, lips, nose, cheeks and jaw to a table of measures against the face's
        # height (docs/design/photoreal-people.md "Drow heads"). No push here may dent a cheek.
        # Fitted, not set by eye: each face's eyes, lips, nose, cheeks and jaw to a table of measures against the face's
        # height (docs/design/photoreal-people.md "Drow heads"). No push here may dent a cheek.
        "faces": {
            "f": [
                # a soft oval: calm wide-set eyes, a straight nose, a small full mouth, a fine chin
                {"head": {"head-diamond": 0.57, "head-invertedtriangular": 0.37, "head-fat-decr": 0.28, "chin-height-incr": 0.34,
                          "chin-bones-decr": 0.19, "chin-triangle": 0.16, "nose-scale-vert-incr": 0.86, "mouth-scale-horiz-decr": 0.36,
                          "mouth-scale-vert-incr": 0.14, "mouth-upperlip-height-incr": 0.14, "mouth-lowerlip-height-incr": 0.39,
                          "mouth-upperlip-volume-incr": 0.14, "mouth-lowerlip-volume-incr": 0.08, "mouth-trans-down": 0.21,
                          "eyebrows-trans-up": 0.12, **both("eye-scale-incr", 0.27), **both("eye-trans-out", 0.72),
                          **both("eye-height2-decr", 0.45), **both("eye-corner1-down", 0.16), **both("eye-corner2-up", 0.41)},
                 "bones": []},
                # angular: level brows, a longer nose, wider lips, a clearer jaw
                {"head": {"eyebrows-angle-down": 0.12, "head-square": 0.15, "head-diamond": 0.39, "head-invertedtriangular": 0.34,
                          "head-fat-decr": 0.09, "chin-width-decr": 0.09, "chin-height-incr": 0.22, "chin-bones-decr": 0.05,
                          "chin-triangle": 0.15, "nose-scale-vert-incr": 0.96, "nose-scale-horiz-incr": 0.11, "nose-width3-incr": 0.16,
                          "mouth-scale-horiz-decr": 0.22, "mouth-scale-vert-incr": 0.09, "mouth-upperlip-height-incr": 0.21,
                          "mouth-lowerlip-height-incr": 0.28, "mouth-upperlip-volume-incr": 0.22, "mouth-lowerlip-volume-incr": 0.06,
                          "mouth-trans-down": 0.41, "eyebrows-trans-down": 0.54, **both("eye-scale-decr", 0.22),
                          **both("eye-trans-out", 0.71), **both("eye-height2-decr", 0.29), **both("eye-corner1-down", 0.35),
                          **both("eye-corner2-up", 0.44)},
                 "bones": []},
                # a heart: broad cheekbones over a small chin, eyes a little aslant, a thin nose
                {"head": {"eyebrows-angle-down": 0.35, "chin-triangle": 0.4, "head-oval": 0.14, "head-diamond": 0.55,
                          "head-invertedtriangular": 0.85, "chin-width-decr": 0.21, "chin-height-decr": 0.97, "chin-bones-decr": 0.19,
                          "nose-scale-vert-incr": 0.66, "mouth-scale-horiz-decr": 0.28, "mouth-upperlip-height-decr": 0.57,
                          "mouth-lowerlip-height-incr": 0.24, "mouth-lowerlip-volume-incr": 0.13, "eyebrows-trans-up": 0.28,
                          **both("cheek-volume-incr", 0.35), **both("eye-trans-out", 0.77), **both("eye-height2-decr", 0.75),
                          **both("eye-corner1-up", 0.29), **both("eye-corner2-down", 0.41)},
                 "bones": []},
                # round-boned: a wider nose, full lips, eyes far apart
                {"head": {"eyebrows-angle-down": 0.1, "head-oval": 0.05, "head-round": 0.19, "head-square": 0.12, "head-diamond": 0.42,
                          "head-invertedtriangular": 0.46, "head-fat-incr": 0.14, "chin-height-decr": 0.64, "nose-scale-vert-decr": 0.1,
                          "nose-scale-horiz-incr": 0.18, "nose-width3-incr": 0.23, "nose-width3-decr": 0.16, "mouth-scale-vert-incr": 0.25,
                          "mouth-upperlip-height-incr": 0.15, "mouth-lowerlip-height-incr": 0.43, "mouth-upperlip-volume-incr": 0.17,
                          "mouth-lowerlip-volume-incr": 0.16, "eyebrows-trans-up": 0.35, **both("cheek-volume-incr", 0.11),
                          **both("eye-scale-decr", 0.11), **both("eye-trans-out", 0.76), **both("eye-height2-decr", 0.76),
                          **both("eye-corner1-down", 0.16), **both("eye-corner2-up", 0.33)},
                 "bones": []},
            ],
            "m": [
                # broad: a heavy level brow, a straight nose, a deep square jaw
                {"head": {"head-fat-decr": 0.06, "nose-point-up": 0.3, "chin-prominent-incr": 0.3, "chin-height-incr": 0.4,
                          "head-rectangular": 0.3, "chin-width-incr": 0.07, "nose-scale-vert-incr": 0.24, "nose-scale-horiz-incr": 0.14,
                          "nose-width3-incr": 0.19, "mouth-scale-vert-incr": 0.1, "mouth-upperlip-height-incr": 0.4,
                          "mouth-lowerlip-height-decr": 0.07, "mouth-trans-down": 0.16, "eyebrows-trans-down": 1.0,
                          **both("cheek-bones-incr", 0.2), **both("eye-scale-incr", 0.15), **both("eye-trans-out", 0.59),
                          **both("eye-height2-decr", 0.11), **both("eye-corner1-up", 0.24), **both("eye-corner2-down", 0.44)},
                 "bones": [push((6.0, 7.4, -7.2), (1.8, 2.8, 1.8), (0.25, 0, -0.2)), push((0, 0.4, -9.8), (2.4, 2.4, 1.6), (0, -0.3, -0.1)), push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.2, -0.1))]},
                # lean: high bones, a long chin, narrow eyes
                {"head": {"head-fat-decr": 0.12, "nose-point-up": 0.25, "chin-height-incr": 0.35, "head-rectangular": 0.25,
                          "chin-prominent-incr": 0.3, "chin-width-incr": 0.33, "nose-scale-vert-incr": 0.26, "nose-scale-horiz-incr": 0.11,
                          "nose-width3-incr": 0.17, "mouth-scale-vert-incr": 0.07, "mouth-upperlip-height-incr": 0.54,
                          "mouth-lowerlip-height-decr": 0.2, "mouth-trans-down": 0.07, "eyebrows-trans-down": 0.92,
                          **both("cheek-bones-incr", 0.35), **both("eye-trans-out", 0.39), **both("eye-height2-decr", 0.5),
                          **both("eye-corner1-up", 0.25), **both("eye-corner2-up", 0.18)},
                 "bones": [push((6.0, 7.4, -7.2), (1.8, 2.8, 1.8), (0.25, 0, -0.2)), push((0, 0.4, -9.8), (2.4, 2.4, 1.6), (0, -0.3, -0.1)), push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.2, -0.1))]},
                # fine and young: a smooth oval, big eyes, a softer mouth
                {"head": {"head-fat-decr": 0.12, "nose-point-up": 0.4, "chin-prominent-incr": 0.2, "eyebrows-angle-down": 0.1,
                          "head-age-decr": 0.3, "chin-height-incr": 0.15, "chin-triangle": 0.09, "nose-scale-vert-incr": 0.38,
                          "nose-scale-horiz-incr": 0.14, "nose-width3-incr": 0.2, "mouth-scale-horiz-incr": 0.37,
                          "mouth-scale-vert-incr": 0.07, "mouth-upperlip-height-incr": 0.3, "mouth-lowerlip-height-incr": 0.08,
                          "mouth-lowerlip-volume-incr": 0.11, "mouth-trans-down": 0.27, "eyebrows-trans-down": 1.0,
                          **both("cheek-bones-incr", 0.2), **both("eye-scale-incr", 0.76), **both("eye-trans-out", 0.77),
                          **both("eye-corner2-down", 0.16)},
                 "bones": [push((0, 0.4, -9.8), (2.4, 2.4, 1.6), (0, -0.3, -0.1)), push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.2, -0.1))]},
                # weathered: a long head, an arched nose, thin lips, a cleft chin
                {"head": {"head-fat-decr": 0.05, "nose-point-up": 0.1, "chin-prominent-incr": 0.4, "head-rectangular": 0.5,
                          "nose-hump-incr": 0.5, "chin-cleft-incr": 0.4, "chin-height-incr": 0.3, "chin-width-incr": 0.32,
                          "chin-triangle": 0.1, "nose-scale-vert-incr": 0.95, "nose-scale-horiz-incr": 0.27, "nose-width3-incr": 0.42,
                          "nose-width3-decr": 0.19, "mouth-scale-horiz-incr": 0.45, "mouth-upperlip-height-decr": 0.59,
                          "mouth-lowerlip-height-decr": 0.1, "mouth-trans-down": 0.55, "eyebrows-trans-down": 1.0,
                          **both("cheek-bones-incr", 0.1), **both("eye-trans-out", 0.07), **both("eye-height2-decr", 0.5),
                          **both("eye-corner1-up", 0.18), **both("eye-corner2-down", 0.37)},
                 "bones": [push((6.0, 7.4, -7.2), (1.8, 2.8, 1.8), (0.25, 0, -0.2)), push((0, 0.4, -9.8), (2.4, 2.4, 1.6), (0, -0.3, -0.1)), push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.2, -0.1))]},
            ],
        },
        "f": {"soft": 0.8, "head": {"head-scale-horiz-decr": 0.55, "mouth-trans-up": 0.15, "eyebrows-angle-down": 0.05, "chin-width-decr": 0.6, "chin-triangle": 0.35, "chin-prominent-incr": 0.2, "nose-point-up": 0.3, "chin-bones-incr": 0.0,
                                   "nose-scale-vert-decr": 0.1, "nose-scale-depth-decr": 0.12, "nose-hump-decr": 0.35,
                                   **both("eye-height2-decr", 0.2), "forehead-scale-vert-decr": 0.25, **both("cheek-volume-incr", 0.3),
                                   **both("eye-height1-decr", 0.0), **both("eye-scale-incr", 0.55), "chin-height-decr": 0.35}, "builds": {"Thin": 0.35, "Muscular": 0.25},
              "body": {"neck-scale-horiz-decr": 0.8, "neck-scale-depth-decr": 0.45}},
        "builds": {"Thin": 0.35, "Muscular": 0.4},
    },
    # Miners of the deep: short, broad, heavy-boned; a wide low face, big pale eyes, small ears, shovel hands.
    "delver": {
        "head": {"head-round": 0.7, "head-scale-horiz-incr": 0.35, "head-scale-vert-decr": 0.45, "nose-flaring-incr": 0.6,
                 "nose-point-width-incr": 0.7, "nose-width2-incr": 0.6, "nose-scale-vert-decr": 0.3, "chin-width-incr": 0.7,
                 "chin-height-decr": 0.4, "mouth-scale-horiz-incr": 0.5, "mouth-upperlip-volume-decr": 0.3,
                 **both("eye-scale-incr", 1.0), **both("eye-height2-incr", 0.6), **both("ear-scale-decr", 0.6),
                 **both("ear-shape-round", 0.8), **both("eye-bag-incr", 0.4)},
        "body": {"neck-scale-horiz-incr": 0.6, "torso-scale-depth-incr": 0.4, "torso-scale-horiz-incr": 0.35,
                 **both("lowerarm-muscle-incr", 0.8), **both("lowerarm-scale-horiz-incr", 0.6)},
        "hands": {**both("hand-scale-incr", 0.95), **both("hand-fingers-diameter-incr", 1.0), "measure-wrist-circ-incr": 0.8},
        "feet": {**both("foot-scale-incr", 0.3), **both("foot-scale-horiz-incr", 0.7)},
        "bones": [
            push((0, 1.5, 3.2), (6.0, 2.6, 1.2), (0, -0.55, -0.1)),
            push((5.6, 3.2, -2.6), (2.0, 2.6, 1.6), (0.7, -0.35, 0)),
            push((6.0, 7.0, -7.0), (2.4, 3.4, 2.6), (0.8, 0, 0)),
            push((0, 0.6, -10.0), (3.4, 3.4, 2.0), (0, -0.55, 0.15)),
        ],
        "f": {"soft": 0.7, "builds": {"BigBoned": 0.7, "Muscular": 0.45, "Heavy": 0.2}},
        "builds": {"BigBoned": 0.9, "Muscular": 0.7, "Heavy": 0.25},
    },
    # Of ruined worlds: gaunt and grey, long-skulled, hollow at eye and temple, almost no nose bridge or lips.
    "ash": {
        "head": {"head-rectangular": 0.4, "head-scale-vert-incr": 0.35, "head-fat-decr": 0.9, "nose-volume-decr": 0.5,
                 "nose-hump-decr": 0.7, "nose-width1-incr": 0.5, "nose-flaring-decr": 0.4, "mouth-lowerlip-volume-decr": 0.9,
                 "mouth-upperlip-volume-decr": 0.9, "chin-jaw-drop-incr": 0.3, "mouth-scale-horiz-incr": 0.35,
                 **both("cheek-volume-decr", 1.0), **both("cheek-inner-decr", 0.9), **both("cheek-bones-incr", 0.8),
                 **both("eye-bag-in", 0.6), **both("ear-scale-decr", 0.35), **both("ear-lobe-decr", 0.8)},
        "body": {"neck-scale-horiz-decr": 0.3, "torso-scale-depth-decr": 0.3},
        "hands": {**both("hand-fingers-length-incr", 0.6), **both("hand-fingers-diameter-decr", 0.4)},
        "feet": {},
        "bones": [
            push((0, 1.6, 6.8), (6.0, 4.0, 3.0), (0, -0.40, 0.55)),
            push((5.6, 3.6, 3.2), (1.8, 2.4, 1.8), (-0.60, 0.25, 0)),       # temples
            push((3.2, 0.6, 0.0), (1.7, 2.2, 1.1), (0, 0.40, 0)),
            push((2.9, 0.2, 2.2), (2.0, 1.8, 0.8), (0, -0.40, 0)),
            push((0, -1.8, -1.6), (1.0, 2.2, 1.8), (0, 0.55, 0)),
            push((4.8, 3.2, -5.2), (1.7, 2.6, 1.8), (-0.70, 0.40, 0)),
        ],
        "f": {"soft": 0.75, "builds": {"Thin": 0.6, "Muscular": 0.2}},
        "builds": {"Thin": 0.7, "Muscular": 0.35},
    },
    # Bred for war: the human skull made heavier where a blow lands.
    "war": {
        "head": {"head-square": 0.55, "head-scale-horiz-incr": 0.15, "chin-width-incr": 0.6, "chin-bones-incr": 0.6,
                 "chin-prominent-incr": 0.5, "chin-cleft-incr": 0.4, "nose-width2-incr": 0.4, "nose-hump-incr": 0.3,
                 "mouth-upperlip-volume-decr": 0.3, **both("cheek-bones-incr", 0.6), **both("cheek-volume-decr", 0.5),
                 **both("ear-scale-decr", 0.3), **both("ear-wing-decr", 0.5)},
        "body": {"neck-scale-horiz-incr": 0.7, "neck-scale-depth-incr": 0.5, "torso-vshape-incr": 0.6,
                 **both("upperarm-shoulder-muscle-incr", 0.6)},
        "hands": {**both("hand-scale-incr", 0.25), **both("hand-fingers-diameter-incr", 0.5)},
        "feet": {},
        "bones": [
            push((2.9, 0.4, 2.3), (2.2, 2.0, 1.0), (0.05, -0.60, -0.15)),
            push((0, 0.0, 2.2), (1.6, 2.0, 1.1), (0, -0.40, 0)),
            push((6.1, 7.6, -7.2), (2.4, 3.4, 2.8), (0.55, 0, -0.2)),
            push((0, 0.8, -10.4), (2.6, 2.6, 1.8), (0, -0.45, -0.2)),
        ],
        "f": {"soft": 0.6, "builds": {"BigBoned": 0.25, "Muscular": 0.75, "Massive": 0.05}},
        "builds": {"BigBoned": 0.5, "Muscular": 1.0, "Massive": 0.22},
    },
    # Of the ice: a big frame under thick hair, broad flat face, wide nose that warms the air, heavy brow.
    "frost": {
        "head": {"head-round": 0.3, "head-scale-horiz-incr": 0.3, "nose-flaring-incr": 0.7, "nose-width1-incr": 0.6,
                 "nose-width2-incr": 0.7, "nose-width3-incr": 0.6, "nose-point-width-incr": 0.8, "nose-scale-vert-incr": 0.2,
                 "chin-width-incr": 0.5, "mouth-scale-horiz-incr": 0.35, **both("cheek-bones-incr", 0.7),
                 **both("eye-scale-decr", 0.15), **both("eye-epicanthus-in", 0.5), **both("ear-shape-pointed", 0.45),
                 **both("ear-scale-incr", 0.2)},
        "body": {"neck-scale-horiz-incr": 0.6, "neck-scale-depth-incr": 0.5, "torso-scale-depth-incr": 0.4,
                 "torso-scale-horiz-incr": 0.25},
        "hands": {**both("hand-scale-incr", 0.4), **both("hand-fingers-diameter-incr", 0.6)},
        "feet": {**both("foot-scale-incr", 0.45), **both("foot-scale-horiz-incr", 0.6)},
        "bones": [
            push((0, 0.0, 2.2), (1.8, 2.0, 1.1), (0, -0.55, -0.1)),
            push((3.0, 0.4, 2.3), (2.2, 2.0, 1.0), (0.1, -0.80, -0.2)),
            push((5.9, 3.0, -2.2), (2.0, 2.6, 1.5), (0.65, -0.55, 0)),
            push((0, 0, -5.4), (3.8, 3.0, 2.8), (0, -0.55, 0)),
            push((0, 0.6, -10.0), (4.0, 3.6, 2.2), (0, -0.55, -0.2)),
        ],
        "f": {"soft": 0.65, "builds": {"BigBoned": 0.6, "Muscular": 0.5, "Heavy": 0.2}},
        "builds": {"BigBoned": 0.85, "Muscular": 0.8, "Heavy": 0.25, "Massive": 0.1},
    },
}


def settings(race, sex):
    """A race's rules for one sex, and the builds (body sliders' shapes) that go with it."""
    r = RACES[race]
    if sex == "m":
        return r
    out = {k: v for k, v in r.items() if k != "f"}
    for k, v in r["f"].items():
        out[k] = {**r[k], **v} if k in PARTS else v
    return out


class Head:
    """Where a head's places are: the average man's centimetres on any figure (from mh_builds.macro)."""

    def __init__(self, human, p):
        def place(name):
            d = np.linalg.norm(human.target(name)[:mh_builds.SKIN], axis=1)
            return p[:mh_builds.SKIN][d > 0.3 * d.max()].mean(0)
        eyes = (place("l-eye-scale-incr") + place("r-eye-scale-incr")) / 2
        chin, brow = place("chin-prominent-incr"), place("eyebrows-trans-forward")
        self.unit = (brow[2] - chin[2]) / 0.1310 * 0.01      # one of the man's centimetres
        self.zero = np.array([0.0, eyes[1] - 1.1 * self.unit, eyes[2]])
        ball = [p[mh_builds.SKIN:][np.linalg.norm(p[mh_builds.SKIN:] - place(s + "-eye-scale-incr") - [0, 0.012, 0], axis=1) < 0.018] for s in "lr"]
        self.balls = [(b.mean(0), 0.0118 * self.unit / 0.01) for b in ball]

    def to(self, p):
        return (p - self.zero) / self.unit


def pushed(head, p, pushes, soft=1.0):
    """Points `p` after the pushes, one after the other, eyeballs kept whole."""
    q = head.to(p)
    first = q.copy()
    for at, size, move in pushes:
        for side in ((1.0, -1.0) if at[0] else (1.0,)):
            flip = np.array([side, 1.0, 1.0])
            w = np.exp(-(((q - at * flip) / size) ** 2).sum(1))
            q = q + (w * soft)[:, None] * move * flip
    move = q - first
    for centre, radius in head.balls:
        c, r = head.to(centre), radius / head.unit
        away = np.linalg.norm(first - c, axis=1)
        inside = away < r * 1.02
        if not inside.any():
            continue
        whole = move[inside].mean(0)
        w = 1.0 - np.clip((away - r * 1.12) / 1.1, 0, 1)
        w = w * w * (3 - 2 * w)
        move += w[:, None] * (whole - move) * 0.85
        move[inside] = whole
    return p + move * head.unit


def shapes(human, race, sex):
    """{part: how far each of MakeHuman's points moves, metres, z up}."""
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    r = settings(race, sex)
    out = {}
    for part in PARTS:
        d = np.zeros_like(human.rest)
        for name, w in r.get(part, {}).items():
            if w:
                d += human.target(name, w)
        out[part] = mh_builds.metres(d)
    head = Head(human, p)
    q = pushed(head, p + out["head"], r["bones"], r.get("soft", 1.0))
    before = q.copy()        # the long ears are a part of their own: a hat that comes down over them takes them off
    if r.get("ears"):
        # MakeHuman's own pointed ear, further than its slider goes: it moves the ear alone, so nothing of the skull comes along.
        q += mh_builds.metres(sum(human.target(name, w) for name, w in r["ears"].items()))
    out["ears"] = q - before
    out["head"] = before - p
    # Faces of the race's own: whole heads that differ, each on top of the race's.
    # Only the face: the skull above the brow and behind the ears stays the race's, and with it the fit of hair and hats.
    at = head.to(before)
    under = 1.0 - np.clip((at[:, 2] - 2.6) / 4.4, 0, 1)
    under *= 1.0 - np.clip((at[:, 1] - 8.5) / 4.0, 0, 1)
    under = under * under * (3 - 2 * under)
    for i, face in enumerate(r.get("faces", {}).get(sex, [])):
        d = mh_builds.metres(sum(human.target(name, w) for name, w in face["head"].items()))
        out["face%d" % i] = (pushed(head, before + d, face["bones"]) - before) * under[:, None]
    # Nothing of the head's reaches the shoulders, and the body's ends under the jaw.
    neck, top = p[human.joint_verts["neck_01"]].mean(0)[2], p[human.joint_verts["head"]].mean(0)[2]
    fade = np.clip((p[:, 2] - neck) / (top - neck), 0, 1)
    fade = np.where(np.abs(p[:, 0]) > 0.16, 0.0, fade * fade * (3 - 2 * fade))
    for part in out:
        if part == "head" or part.startswith("face"):
            out[part] *= fade[:, None]
    return out


def morph(race, part):
    """The creator morph's name (creator.json, RaceArt.h)."""
    return "Race" + race.capitalize() + part.capitalize()


FINGERS = ("index", "middle", "ring", "pinky")


def reach(human, race, sex, made=None):
    """What the skeleton does of a race's arms, hands and feet, or a fist would close where a human's fingers bend: how far out
    the shoulder joint sits (metres), and the arms' and fingers' length and the hands' and feet's size, times a human's.
    creator.json's "races" and RaceArt.h hold these numbers; mh_build_keys.races_carry takes them out of the shapes."""
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    made = made or shapes(human, race, sex)

    def joint(name, part=None):
        at = human.joint_verts[name + "_l"]
        return p[at].mean(0) + (made[part][at].mean(0) if part else 0.0)

    def size(pairs, part):
        """How much longer the lines between joints got, all together."""
        old = sum(np.linalg.norm(joint(b) - joint(a)) for a, b in pairs)
        return sum(np.linalg.norm(joint(b, part) - joint(a, part)) for a, b in pairs) / old
    hand = size([("hand", f + "_01") for f in FINGERS], "hands")
    fingers = size([(f + "_01", f + "_02") for f in FINGERS] + [(f + "_02", f + "_03") for f in FINGERS], "hands")
    out = {"arm": abs(joint("upperarm", "body")[0]) - abs(joint("upperarm")[0]),
           "armLength": size([("upperarm", "lowerarm"), ("lowerarm", "hand")], "body"),
           "hand": hand, "finger": fingers / hand, "foot": size([("foot", "ball")], "feet")}
    plain = {"arm": 0.0, "armLength": 1.0, "hand": 1.0, "finger": 1.0, "foot": 1.0}
    return {k: round(float(v), 4) if abs(v - plain[k]) > 0.004 else plain[k] for k, v in out.items()}


def write_config(human, path=os.path.join(HERE, "creator.json")):
    """The races' shapes and what the skeleton does of them, in the creator's own list of morphs."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    config = json.loads(text)
    for base in config["bases"]:
        sex = "f" if base["name"] == "CreatorFemale" else "m"
        morphs = {k: v for k, v in base["morphs"].items() if not k.startswith("Race")}
        base["config"]["races"] = {}
        for race in RACES:
            made = shapes(human, race, sex)
            for part in made:
                if os.path.exists(os.path.join(OUT, f"{sex}_{race}_{part}.target.gz")):
                    morphs[morph(race, part)] = {"targets": {f"{{races}}/{sex}_{race}_{part}": 1.0}}
            base["config"]["races"]["Race" + race.capitalize()] = reach(human, race, sex, made)
        base["morphs"] = morphs
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(config, indent=2) + ("\n" if text.endswith("\n") else ""))


def main(data):
    human = mh_builds.Human(data)
    os.makedirs(OUT, exist_ok=True)
    for sex in "fm":        # the plain skin the parts were made on, to find the same place on the finished body
        skin = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))[:mh_builds.SKIN]
        np.savez_compressed(os.path.join(OUT, f"skin_{sex}.npz"), p=skin.astype("f4"))
    for race in RACES:
        for sex in "fm":
            for part, d in shapes(human, race, sex).items():
                u = mh_builds.units(d)
                at = np.nonzero(np.abs(u).max(1) > 5e-4)[0]
                if len(at) == 0:
                    continue
                name = os.path.join(OUT, f"{sex}_{race}_{part}.target.gz")
                text = "".join("%d %.4g %.4g %.4g\n" % (i, *u[i]) for i in at)
                with gzip.GzipFile(name, "wb", mtime=0) as f:
                    f.write(("# Rim3D race shape, tools/makehuman/mh_races.py\n" + text).encode())
                print(os.path.basename(name), len(at), "points, up to %.1f cm" % (np.linalg.norm(d, axis=1).max() * 100))
    write_config(human)


if __name__ == "__main__":
    main(sys.argv[1])
