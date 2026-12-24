"""How the children move: free recordings (CMU motion capture lab, free for any use) turned onto their skeleton, each a loop on the spot."""
import os
import sys

import numpy as np

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mocap"))
from cmu_pair import frame, read  # noqa: E402

# clip: take, from and to (seconds; None: all), the shortest and longest loop, frames blended over the seam
MOVES = {"Idle": ("141_20", None, 3.0, 6.0, 12), "Walk": ("39_01", None, 0.8, 1.35, 5), "Run": ("09_01", None, 0.5, 0.85, 4),
         "Play": ("143_31", None, 1.6, 3.4, 8), "Sit": ("82_05", (5.0, 16.0), 5.0, 10.0, 15)}
WHOLE = {"pelvis": "root", "spine_01": "lowerback", "spine_02": "upperback", "spine_03": "thorax", "neck_01": "lowerneck", "head": "head"}
FPS = 30


def straight(m):
    u, _, w = np.linalg.svd(m)
    return u @ w


def spin(a):
    c, s, o = np.cos(a), np.sin(a), 0 * a
    return np.stack([np.stack([c, -s, o], -1), np.stack([s, c, o], -1), np.stack([o, o, o + 1], -1)], -2)


def solve(path, at, parents, heads):
    """World turns from rest by bone (frames, 3, 3), the pelvis' place, and how fast it went (metres a second)."""
    turns, places = read(path)
    aim = {ours: turns[theirs] for ours, theirs in WHOLE.items()}
    forward = np.array([0.0, -1.0, 0.0])
    for s, out in (("l", 1.0), ("r", -1.0)):
        across = np.array([out, 0.0, 0.0])
        upper, fore = at[f"{s}-elbow"] - at[f"{s}-shoulder"], at[f"{s}-hand"] - at[f"{s}-elbow"]
        aim["clavicle_" + s] = turns[s + "clavicle"]
        aim["upperarm_" + s] = turns[s + "humerus"] @ frame(across, forward) @ frame(upper, fore).T
        aim["lowerarm_" + s] = turns[s + "radius"] @ frame(across, forward) @ frame(fore, -upper).T
        hand, thumb = at[f"{s}-finger-3-1"] - at[f"{s}-hand"], at[f"{s}-finger-1-1"] - at[f"{s}-hand"]
        aim["hand_" + s] = turns[s + "wrist"] @ frame(across, forward) @ frame(hand, thumb).T
        for ours, theirs, end, bone in (("thigh_", "femur", "tibia", at[f"{s}-knee"] - at[f"{s}-upper-leg"]),
                                        ("calf_", "tibia", "foot", at[f"{s}-ankle"] - at[f"{s}-knee"])):
            along = turns[s + theirs][0].T @ (places[s + end][0] - places[s + theirs][0])
            aim[ours + s] = turns[s + theirs] @ frame(along, -forward) @ frame(bone, -forward).T
        aim["foot_" + s], aim["ball_" + s] = turns[s + "foot"], turns[s + "toes"]
    theirs = np.linalg.norm(places["ltibia"][0] - places["lfemur"][0]) + np.linalg.norm(places["lfoot"][0] - places["ltibia"][0])
    ours = np.linalg.norm(at["l-knee"] - at["l-upper-leg"]) + np.linalg.norm(at["l-ankle"] - at["l-knee"])
    middle = 0.5 * (places["lfemur"] + places["rfemur"]) * ours / theirs
    offset = 0.5 * (at["l-upper-leg"] + at["r-upper-leg"]) - heads["pelvis"]
    return aim, middle - np.einsum("fij,j->fi", aim["pelvis"], offset)


def loop(name, folder, at, parents, heads):
    take, span, least, most, blend = MOVES[name]
    aim, hips = solve(os.path.join(folder, take + ".glb"), at, parents, heads)
    if span:
        cut = slice(int(span[0] * FPS), int(span[1] * FPS))
        aim, hips = {b: m[cut] for b, m in aim.items()}, hips[cut]
    # Which way it faces: always ours, however the take turns.
    face = np.einsum("fij,j->fi", aim["pelvis"], np.array([0.0, -1.0, 0.0]))
    way = np.unwrap(np.arctan2(face[:, 0], -face[:, 1]))
    reach = min(len(way) // 2, 20)
    pad = np.pad(way, reach, mode="edge")
    way = np.convolve(pad, np.ones(2 * reach + 1) / (2 * reach + 1), "valid")
    back = spin(-way)
    aim = {b: back @ m for b, m in aim.items()}
    if name == "Idle":  # it looks ahead, whatever the one recorded was looking at
        look = np.einsum("fij,j->fi", aim["head"], np.array([0.0, -1.0, 0.0]))
        a = np.mean(np.arctan2(look[:, 2], np.linalg.norm(look[:, :2], axis=1))) - 0.03
        for b, share in (("neck_01", 0.5), ("head", 1.0)):
            c, s = np.cos(a * share), np.sin(a * share)
            aim[b] = np.array([[1, 0, 0], [0, c, -s], [0, s, c]]) @ aim[b]
    pace = np.linalg.norm(hips[-1, :2] - hips[0, :2]) / (len(hips) - 1) * FPS
    t = np.arange(len(hips))
    for k in (0, 1):  # on the spot: only its sway about its own way stays
        path = np.polyval(np.polyfit(t, hips[:, k], 1 if name in ("Walk", "Run") else 5), t)
        hips[:, k] -= path
    hips[:, :2] = np.einsum("fij,fj->fi", back[:, :2, :2], hips[:, :2])
    # The best place to join end and beginning.
    pose = np.concatenate([aim[b].reshape(len(hips), -1) for b in ("pelvis", "spine_03", "thigh_l", "thigh_r", "calf_l", "calf_r", "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r")]
                          + [hips * 6], 1)
    best = (9e9, 0, 0)
    for size in range(int(least * FPS), int(most * FPS) + 1):
        for a in range(0, len(hips) - size - 1):
            b = a + size
            cost = np.square(pose[a] - pose[b]).sum() + 4 * np.square((pose[a + 1] - pose[a]) - (pose[b + 1] - pose[b])).sum()
            cost -= 0.02 * size / FPS
            if cost < best[0]:
                best = (cost, a, b)
    _, a, b = best
    size = b - a

    def seam(m):
        out = m[a:b].copy()
        for i in range(min(blend, a)):  # the frames before the start lead into it
            w = (i + 1) / (min(blend, a) + 1)
            j = size - min(blend, a) + i
            out[j] = (1 - w) * m[a + j] + w * m[a - min(blend, a) + i]
        gap = m[b] - m[a] if min(blend, a) == 0 else 0
        if min(blend, a) == 0:
            out = out - gap * (np.arange(size) / size).reshape(-1, *[1] * (m.ndim - 1))
        return out
    aim = {b_: straight(seam(m)) for b_, m in aim.items()}
    hips = seam(hips)
    return aim, hips, pace


def placed(aim, hips, parents, heads, order):
    """Every bone's turn and head on every frame."""
    turn, place = {}, {}
    n = len(hips)
    for b in order:
        p = parents[b]
        if not p or b == "Root":
            turn[b], place[b] = np.repeat(np.eye(3)[None], n, 0), np.zeros((n, 3)) + heads[b]
            continue
        turn[b] = aim.get(b, turn[p])
        place[b] = hips if b == "pelvis" else place[p] + np.einsum("fij,j->fi", turn[p], heads[b] - heads[p])
    return turn, place


def grounded(name, turn, place, heads, sole):
    """Up or down until what is lowest touches the ground as it does at rest."""
    feet = np.stack([place[b][:, 2] - heads[b][2] for b in ("ball_l", "ball_r", "foot_l", "foot_r")], 1).min(1)
    low = np.percentile(feet, 8)
    if name == "Sit":  # the seat of its trousers, not its feet, carries it
        low = np.percentile(place["pelvis"][:, 2], 50) - sole
    for b in place:
        if b != "Root":
            place[b] = place[b] - [0, 0, low]
