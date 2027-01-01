"""Draws the plan of the Lanterns, Thalassa's tower centre (docs/design/city-layers.md): a grid of blocks, towers and podiums in the middle, a
raised floor for people on foot between them, lower houses round it. Everything else follows from the rules of the character `lanterns` in
data/city/districts.json.

    python3 tools/citygen/district/lanterns.py            writes data/city/scenes/lanterns.json
    python3 tools/citygen/district/lanterns.py --map PNG  and a picture of the plan from above
"""
import argparse
import json
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))
SCENE = os.path.join(HERE, "../../../data/city/scenes/lanterns.json")

HALF = 500          # of the tile
STEP = 120          # from one avenue to the next
BLOCK = 48          # half a block
ROAD, PAVE = 14, 5  # an avenue: carriageway, and the pavement either side
LANE = 12           # between the quarters of a block, wall to wall
QUARTER = 42        # a quarter's side
CORE, MIDDLE = 1, 2 # blocks from the middle one, either way
HOUSE = "LN.b6_4.ne"
SQUARE = 6          # of the raised floor; everything in the core lies on multiples of it


def quarters(cx, cy):
    """The four quarters of a block: name, middle, and which way its lanes lie."""
    off = LANE / 2 + QUARTER / 2
    return [("%s%s" % (a, b), cx + (off if b == "e" else -off), cy + (off if a == "n" else -off)) for a in "sn" for b in "we"]


def plan(seed):
    rng = random.Random(seed)
    streets, plots = {}, {}
    floors, holes, stairs, hand = [], [], [], []

    def street(name, kind, width, *points):
        streets[name] = {"kind": kind, "district": "LN", "width": width, "points": [list(p) for p in points]}

    def plot(name, kind, x, y, w, d, yaw, storeys):
        plots[name] = {"type": kind, "x": x, "y": y, "w": w, "d": d, "yaw": yaw, "storeys": storeys, "access": ""}

    lines = [k * STEP + STEP / 2 for k in range(-4, 4)]
    for k, at in enumerate(lines):
        if abs(at) < HALF:
            street("LN.X%d" % k, "Boulevard", ROAD, (at, -HALF), (at, HALF))
            street("LN.Y%d" % k, "Boulevard", ROAD, (-HALF, at), (HALF, at))

    for by in range(-4, 5):
        for bx in range(-4, 5):
            ring = max(abs(bx), abs(by))
            cx, cy = bx * STEP, by * STEP
            block = "LN.b%d_%d" % (bx + 4, by + 4)
            if ring == 4:
                continue  # half blocks on the tile's side: the houses along the avenues are enough
            edge = BLOCK + PAVE
            street(block + ".x", "Lane", LANE - 2 * PAVE, (cx - edge, cy), (cx + edge, cy))
            street(block + ".y", "Lane", LANE - 2 * PAVE, (cx, cy - edge), (cx, cy + edge))
            if ring <= CORE:
                floors.append([cx - BLOCK, cy - BLOCK, cx + BLOCK, cy + BLOCK])
                uses = ["tower", "tower", "podium", "court"] if ring else ["tower", "tower", "tower", "court"]
            elif ring == MIDDLE:
                uses = ["mid", "mid", "mid", rng.choice(["garden", "low", "low"])]
            else:
                uses = [rng.choice(["old", "old", "row"]) for _ in range(4)]
            rng.shuffle(uses)
            for (name, qx, qy), use in zip(quarters(cx, cy), uses):
                key = "%s.%s" % (block, name)
                out = 180 if name[0] == "n" else 0  # its front looks at the avenue
                if use == "tower":
                    if not hand:  # dealt, not drawn: every round has offices of all outlines and the great houses between them
                        hand += ["CorpSlab", "CorpTaper", "CorpRound", "CorpChamfer", "CorpBrace", "MegaZiggurat", "MegaHead", "MegaRibs", "CorpSlab", "GlassTower", "PadTower", "SignTower"]
                        rng.shuffle(hand)
                    kind = hand.pop()
                    side = rng.choice([30, 36, 36, 42])
                    deep = rng.choice([30, 36, 42]) if side < 42 else 36
                    if kind.startswith("Mega"):
                        side, deep = 42, 36
                    elif kind == "CorpRound":
                        side = deep = 36
                    # Against the avenue; what is left lies towards the lanes, under the raised floor.
                    x = qx + (1 if name[1] == "e" else -1) * (QUARTER - side) / 2
                    y = qy + (1 if name[0] == "n" else -1) * (QUARTER - deep) / 2
                    tall = rng.randrange(44, 74) if ring == 0 else rng.randrange(26, 60)
                    plot(key, kind, x, y, side, deep, out, tall)
                    # The strips left behind and beside it are the tower's yards: no old house squeezes in against its wall.
                    if deep < QUARTER:
                        plot(key + ".yard", "Yard", qx, qy - (1 if name[0] == "n" else -1) * deep / 2, QUARTER, QUARTER - deep, (out + 180) % 360, 0)
                    if side < QUARTER:
                        plot(key + ".side", "Yard", qx - (1 if name[1] == "e" else -1) * side / 2, y, QUARTER - side, deep, out, 0)
                elif use == "podium":
                    plot(key, "Podium", qx, qy, QUARTER, QUARTER, out, 2)
                elif use == "court":
                    # A well in the raised floor, a stair and a moving one up out of it, a market at the bottom.
                    up = 1 if name[0] == "s" else -1       # they climb towards the block's middle
                    end = qy + up * 15                     # where they arrive: on a line of the squares
                    holes.append([qx - 9, min(end, end - up * 30), qx + 9, max(end, end - up * 30)])
                    yaw = 0 if up > 0 else 180
                    for aside, piece in ((-1.5, "NC_DeckStair"), (1.5, "NC_DeckEscalator")):
                        stairs.append({"x": qx + aside * up, "y": end - up * 7.5, "yaw": yaw, "piece": piece})
                    plot(key, "Court", qx, qy, QUARTER, QUARTER, out, 0)
                elif use == "mid":
                    side = rng.choice([30, 36, 42])
                    plot(key, rng.choice(["CorpMid", "CorpMid", "CorpStep", "GlassMid", "BlockMid"]), qx, qy, side, QUARTER if side < 42 else 36, out, rng.randrange(10, 26))
                elif use == "low":
                    plot(key, "BlockMid", qx, qy, QUARTER, 30, out, rng.randrange(5, 9))
                elif use == "garden":
                    plot(key, "Garden", qx, qy, QUARTER, QUARTER, out, 0)
                elif use == "old":
                    plot(key, rng.choice(["Office", "HighRise", "Megablock", "Tenement"]), qx, qy, 34, 34, out, rng.randrange(9, 24))

    # The tower of the main story's seventh chapter (docs/design/story.md "The Count's mission") has a quarter of the middle ring.
    del plots[HOUSE]
    hx, hy = 2 * STEP, 0
    venue = {"id": "regency_house", "type": "Preset", "preset": "story/FT_RegencyTower", "x": hx + QUARTER / 2 + LANE / 2, "y": hy + BLOCK - 18, "yaw": 180,
             "wide": 30, "deep": 28, "street": 8, "over": {"rule": "nc_over_regency", "storeys": 46, "wide": 30, "deep": 24, "y": 5, "z": 12.3}}

    # Over the avenues: a bridge as wide as the lanes in the middle of every block's side; one stretch is roofed over from end to end.
    for k in range(-CORE, CORE + 1):
        for side in (-1, 1):
            near, far = side * BLOCK, side * (STEP - BLOCK)
            lo, hi = min(near, far), max(near, far)
            at = k * STEP
            covered = BLOCK if (k, side) == (0, 1) else SQUARE
            floors.append([lo, at - covered, hi, at + covered])
            floors.append([at - SQUARE, lo, at + SQUARE, hi])
    return {"focus": [0.0, 0.0], "radius": 215.0, "seed": seed, "streets": streets, "plots": plots, "terrain": {"water": []}, "character": "lanterns", "pieces": [],
            "raised": {"floors": floors, "holes": holes, "stairs": stairs}, "venues": [venue]}


def picture(scene, path):
    from PIL import Image, ImageDraw
    s = 1.4
    im = Image.new("RGB", (int(1000 * s), int(1000 * s)), "#cfcab8")
    d = ImageDraw.Draw(im)
    at = lambda x, y: ((x + 500) * s, (y + 500) * s)
    for q in scene["streets"].values():
        d.line([at(*p) for p in q["points"]], fill="#6b6b70", width=int(q["width"] * s))
    for r in scene["raised"]["floors"]:
        d.rectangle([at(r[0], r[1]), at(r[2], r[3])], fill="#7fb0b8")
    for r in scene["raised"]["holes"]:
        d.rectangle([at(r[0], r[1]), at(r[2], r[3])], fill="#cfcab8")
    for q in scene["plots"].values():
        c = {"Court": None, "Garden": "#7a9a58", "Yard": "#b9b4a6", "Podium": "#a7c4c8"}.get(q["type"], "#3a3f63" if q["storeys"] > 25 else "#80759a" if q["type"].endswith("Mid") else "#a58c78")
        if c:
            d.rectangle([at(q["x"] - q["w"] / 2, q["y"] - q["d"] / 2), at(q["x"] + q["w"] / 2, q["y"] + q["d"] / 2)], fill=c, outline="#222222")
    for q in scene["raised"]["stairs"]:
        d.rectangle([at(q["x"] - 1.4, q["y"] - 7.5), at(q["x"] + 1.4, q["y"] + 7.5)], fill="#ff7a2a")
    im.save(path)


if __name__ == "__main__":
    ask = argparse.ArgumentParser()
    ask.add_argument("--seed", type=int, default=2077)
    ask.add_argument("--out", default=SCENE)
    ask.add_argument("--map")
    a = ask.parse_args()
    scene = plan(a.seed)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(scene, f, separators=(",", ":"))
        f.write("\n")
    if a.map:
        picture(scene, a.map)
    print(len(scene["streets"]), "streets,", len(scene["plots"]), "plots,", len(scene["raised"]["stairs"]), "ways up")
