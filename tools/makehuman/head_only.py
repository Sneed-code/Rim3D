"""A race's head step moves the head and the neck it stands on, and nothing of the body (sneed 2027-01-01: nothing of the body changes unasked;
docs/design/races.md "The head step"). Points in metres, z up, as MakeHuman's figure stands with its arms out; eye: the middle between the eyes."""
import json
import os
import re

import numpy as np

LOW = 0.26      # metres under the eyes: the foot of the neck. Every head shape has ended here
WIDE = 0.18     # metres from the middle, under the jaw: from here on it is shoulder and arm
HERE = os.path.dirname(os.path.abspath(__file__))
# MakeHuman's own skin points that are body, as runs of point numbers [first, last]: what the shape files are tested against
NUMBERS = os.path.join(HERE, "..", "..", "assets", "mh_races", "body_points.json")
# The shape files that belong to a head
HEAD_FILE = re.compile(r"(mh_races/[mf]_\w+_(head|ears|eyes|face\d+|blink\d+)|people_faces/\d+|mh_uneven/\w+)\.target\.gz$")


def body(points, eye):
    """Which points are body: no head step may move them."""
    p = np.asarray(points, dtype=np.float64) - np.asarray(eye, dtype=np.float64)
    return (p[:, 2] < -LOW) | ((np.abs(p[:, 0]) > WIDE) & (p[:, 2] < -0.12))


def share(points, eye):
    """How much of a head's move each point takes, for a shape made over the whole figure: 1 on the head, 0 on the body, eased down the neck."""
    p = np.asarray(points, dtype=np.float64) - np.asarray(eye, dtype=np.float64)
    down = np.clip((p[:, 2] + LOW) / (LOW - 0.16), 0, 1)
    out = np.where(p[:, 2] < -0.12, np.clip((WIDE - np.abs(p[:, 0])) / 0.06, 0, 1), 1.0)
    return down * down * (3 - 2 * down) * out * out * (3 - 2 * out)


def held(points, eye):
    """The same for a shape that already ends at the neck (the animal heads). Their thicker neck was drawn on purpose, out to 16 cm from the middle and
    down to LOW (tools/kin/design.py, "the neck alone: the shoulders at the same height stay"), and stays as made; what is eased off beyond it is only
    the shorter face, which has no such edge and lifted the shoulders with it."""
    p = np.asarray(points, dtype=np.float64) - np.asarray(eye, dtype=np.float64)
    return np.clip((p[:, 2] + LOW) / 0.003, 0, 1) * np.where(p[:, 2] < -0.12, np.clip((WIDE - np.abs(p[:, 0])) / 0.02, 0, 1), 1.0)


def body_numbers():
    with open(NUMBERS, encoding="utf-8") as f:
        return np.concatenate([np.arange(a, b + 1) for a, b in json.load(f)["body"]])
