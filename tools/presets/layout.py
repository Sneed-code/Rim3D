#!/usr/bin/env python3
"""Frontier Tropical presets (docs/design/preset-buildings.md): turns plans.py into one layout per building.

    python3 tools/presets/layout.py [--png]

Writes tools/presets/layouts/<id>.json (every piece instance: piece, cell, level, facing, Blender transform, plus the
terrain floors, the plinth cells, rooms, roof and fittings) and, with --png, tools/presets/plans/<id>.png (a floor
plan per level, for people) and plans/contact_sheet.png. It checks each plan and stops on the first broken rule:
rows the same width, every character known, props on free floor inside the plan, wall-mounted props backed by a
wall, ceilings and upper floors held (over a wall or inside a ring of walls on the level below, as the game asks),
stairs and ladders landing on a floor, every room reachable from outside.

Frames (as the star port's): cell (i, j) with i west to east, j south to north. Blender: x = i + 0.5 - W/2,
y = j + 0.5 - D/2, z = 3 * level, a piece's front (local -Y) turned to face S (rotZ 0), E (90), N (180), W (-90).
"""
import json
import os
import sys
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from kit import KIT  # noqa: E402
from plans import PLANS  # noqa: E402

ROT = {"S": 0, "E": 90, "N": 180, "W": -90}
DIRS = {"N": (0, 1), "S": (0, -1), "E": (1, 0), "W": (-1, 0)}
OPP = {"N": "S", "S": "N", "E": "W", "W": "E"}
CHAR = {v["char"]: k for k, v in KIT.items() if "char" in v}
BLOCKY = set("#wlgFhQitjpHM")        # block-type walls: corners, tees and ends become piers
WALLS = BLOCKY | set("mrcZAz")       # everything that holds a roof
DOORS = set("DdSXCBRVGYEKOW")
FENCES = set("fkxI")
LINKS = WALLS | DOORS | FENCES
HOLDERS = WALLS | (DOORS - set("GKE"))
TERRAIN = {".": "FT_F_Concrete", "T": "FT_F_Tile", "e": "FT_F_Epoxy", "o": "FT_F_Timber", "n": "FT_F_Barn",
           "y": "FT_F_Straw", "P": "FT_F_Stage", "v": "FT_F_Deck", ",": "FT_F_Dock", "_": "FT_F_Yard",
           "b": "FT_F_BeaconPad"}
UPPER = {"u": "FT_U_Floor", "U": "FT_U_Gallery", "q": "FT_U_Catwalk", "J": "FT_U_CatwalkEnd"}
OPEN_AIR = set(" _b^/,vUI")           # a wall's outside faces these
GROUND = set(" _b^/") | set("fkGKzVZI")   # on the natural ground; everything else stands on the 0.5 m plinth
PLINTH_M, STAGE_M = 0.5, 0.75
STAIRS = ("FT_Stair", "FT_H_Stair")
CEILING_REACH = 6                     # cells a ceiling may lie from what holds it (Rules ceilingSupportCells)


class PlanError(Exception):
    pass


def grid_of(p):
    """{level: {(i, j): char}}, W, D; upperRows (sparse rows for a level) are merged in."""
    levels = {}
    W = D = None
    for lv, rows in sorted(p["levels"].items()):
        widths = {len(r) for r in rows}
        if len(widths) != 1:
            bad = [(len(rows) - 1 - k, len(r)) for k, r in enumerate(rows)]
            raise PlanError(f"{p['id']} level {lv}: rows differ in width (j, width): {bad}")
        w, d = widths.pop(), len(rows)
        if W is None:
            W, D = w, d
        elif (w, d) != (W, D):
            raise PlanError(f"{p['id']} level {lv}: {w} x {d}, level 0 is {W} x {D}")
        levels[lv] = {(i, d - 1 - k): ch for k, r in enumerate(rows) for i, ch in enumerate(r)}
    for lv, rows in p.get("upperRows", {}).items():
        g = levels.setdefault(lv, {(i, j): " " for i in range(W) for j in range(D)})
        for j, r in rows.items():
            if len(r) != W:
                raise PlanError(f"{p['id']} level {lv} row {j}: width {len(r)}, plan is {W}")
            for i, ch in enumerate(r):
                g[(i, j)] = ch
    for lv, g in levels.items():
        for (i, j), ch in g.items():
            if ch != " " and ch not in CHAR and ch not in TERRAIN and ch not in UPPER and ch not in "#^/":
                raise PlanError(f"{p['id']} level {lv} cell {i},{j}: unknown character {ch!r}")
    return levels, W, D


def at(g, i, j):
    return g.get((i, j), " ")


def wall_piece(g, i, j, ch):
    """The piece and facing for a wall, door or fence cell."""
    joins = LINKS if ch in FENCES or ch in "GKE" else (WALLS | DOORS)   # fences only join walls they run into
    linked = {d: at(g, i + dx, j + dy) in joins for d, (dx, dy) in DIRS.items()}
    open_side = {d: at(g, i + dx, j + dy) in OPEN_AIR for d, (dx, dy) in DIRS.items()}
    along_x = linked["E"] or linked["W"]
    along_y = linked["N"] or linked["S"]
    straight = (along_x and not along_y) or (along_y and not along_x)
    if along_x and not along_y:
        face = "N" if open_side["N"] and not open_side["S"] else "S"
    elif along_y and not along_x:
        face = "E" if open_side["E"] and not open_side["W"] else "W"
    else:
        face = next((d for d in "SWNE" if open_side[d]), "S")
    if ch == "M" and not straight:
        return "FT_W_BunkerPier", face, False
    if ch in BLOCKY and not straight:
        outside = any(at(g, i + dx, j + dy) in OPEN_AIR for dx in (-1, 0, 1) for dy in (-1, 0, 1))
        return ("FT_W_Pier" if outside else "FT_W_PierInner"), face, ch != "#" and ch not in "ihtp"
    if ch == "#":
        return ("FT_W_Block_A" if (i + j) % 2 == 0 else "FT_W_Block_B"), face, False
    return CHAR[ch], face, False


def outside_of(g, W, D):
    """Cells of this level that lie outside the building: everything a flood from the plan's edge reaches."""
    out = {(i, j) for i in range(-1, W + 1) for j in range(-1, D + 1) if not (0 <= i < W and 0 <= j < D)}
    q = deque(out)
    while q:
        x, y = q.popleft()
        for dx, dy in DIRS.values():
            n = (x + dx, y + dy)
            if n not in out and 0 <= n[0] < W and 0 <= n[1] < D and at(g, *n) not in LINKS:
                out.add(n)
                q.append(n)
    return out


def own_wall(own, g, out, i, j, lv):
    """A plan with its own walls (plans.py "own"): the piece and facing for a wall or door cell. Corners and tees are pieces
    that turn: a corner's arms point at its back and right, a tee's stem at its back."""
    ch = at(g, i, j)
    linked = {d for d, (dx, dy) in DIRS.items() if at(g, i + dx, j + dy) in LINKS}
    is_out = {d for d, (dx, dy) in DIRS.items() if (i + dx, j + dy) in out}
    outer = any((i + dx, j + dy) in out for dx in (-1, 0, 1) for dy in (-1, 0, 1))
    if len(linked) == 4:
        raise PlanError(f"level {lv} cell {i},{j}: four walls meet, the kit has no piece for that")
    if len(linked) == 3:
        return own["tee" if outer else "innerTee"], next(d for d in "SENW" if d not in linked)
    if len(linked) == 2 and linked not in ({"N", "S"}, {"E", "W"}):
        if not outer:
            raise PlanError(f"level {lv} cell {i},{j}: an inner corner, the kit has no piece for that")
        return own["corner"], {"NE": "S", "NW": "E", "SW": "N", "ES": "W"}["".join(sorted(linked, key="NESW".index))]
    along_x = linked & {"E", "W"}
    sides = ("S", "N") if along_x else ("W", "E")
    face = next((d for d in sides if d in is_out), sides[0])
    names = own["walls"].get((ch, lv)) or own["walls"][ch]
    if isinstance(names, str):
        return names, face
    return names[1 if own["second"](i, j, bool(along_x)) else 0], face


def lamp_cells(g, W, D, gap):
    """Ceiling lamps: for every closed room of a level, cells at least `gap` apart and off the walls where the room allows."""
    seen, lamps = set(), set()
    for c0 in sorted(g):
        if c0 in seen or at(g, *c0) in LINKS or at(g, *c0) in GROUND:
            continue
        room, q = {c0}, deque([c0])
        while q:
            x, y = q.popleft()
            for dx, dy in DIRS.values():
                n = (x + dx, y + dy)
                if n in g and n not in room and at(g, *n) not in LINKS and at(g, *n) not in GROUND:
                    room.add(n)
                    q.append(n)
        seen |= room
        mine = []
        for edge in (False, True):
            for c in sorted(room):
                off = all((c[0] + dx, c[1] + dy) in room for dx, dy in DIRS.values())
                if (off or edge and not mine) and all(abs(c[0] - o[0]) + abs(c[1] - o[1]) >= gap for o in mine):
                    mine.append(c)
        lamps |= set(mine)
    return lamps


def check_own(own, levels, inst):
    """Upstairs walls stand on walls (no hole in the ceiling below), and every floor and roof cell is within reach of one."""
    reach = own.get("reach", CEILING_REACH)
    for lv, g in levels.items():
        if lv == 0:
            continue
        for (i, j), ch in g.items():
            if ch in LINKS and at(levels[lv - 1], i, j) not in LINKS:
                raise PlanError(f"level {lv} cell {i},{j}: a wall with no wall under it")
    for e in inst:
        if e["kind"] == "upper":
            g = levels[e["level"] - 1]
            if not any(at(g, e["i"] + a, e["j"] + b) in HOLDERS for a in range(-reach, reach + 1)
                       for b in range(-reach + abs(a), reach - abs(a) + 1)):
                raise PlanError(f"level {e['level']} cell {e['i']},{e['j']}: more than {reach} cells from any wall below")


def footprint(piece, i, j, face):
    sx, sy = KIT[piece]["size"]
    if face in ("E", "W"):
        sx, sy = sy, sx
    return [(i + a, j + b) for a in range(sx) for b in range(sy)], sx, sy


def blender_of(i, j, sx, sy, level, face, W, D, climbs=False):
    """climbs: a stair's face is the way it climbs (its own +Y), not where its front looks."""
    cx, cy = i + sx / 2.0, j + sy / 2.0
    return {"x": round(cx - W / 2.0, 3), "y": round(cy - D / 2.0, 3), "z": 3.0 * level, "rotZ": ROT[OPP[face]] if climbs else ROT[face]}


def ramps_of(g, pid):
    """Runs of three '/' cells: (i, j, face, cells) per ramp; face points down the ramp, (i, j) its south-west cell."""
    seen, out = set(), []
    for (i, j), ch in sorted(g.items()):
        if ch != "/" or (i, j) in seen:
            continue
        for d in ("E", "N"):
            dx, dy = DIRS[d]
            cells = [(i + dx * k, j + dy * k) for k in range(3)]
            if not all(at(g, *c) == "/" and c not in seen for c in cells):
                continue
            before, after = at(g, i - dx, j - dy), at(g, i + 3 * dx, j + 3 * dy)
            if after not in GROUND and before in GROUND:
                face = OPP[d]
            elif before not in GROUND and after in GROUND:
                face = d
            else:
                continue
            out.append((i, j, face, cells))
            seen.update(cells)
            break
        else:
            raise PlanError(f"{pid}: ramp cell {i},{j} is not part of a 3-cell run from the ground up to the plinth")
    return out


def holders_ring(g, i, j):
    """True if cell (i, j) on this level is a holder, or a flood fill through non-holders stays inside the plan."""
    if at(g, i, j) in HOLDERS:
        return True
    xs = [c[0] for c in g]
    ys = [c[1] for c in g]
    W, D = max(xs) + 1, max(ys) + 1
    q, seen = deque([(i, j)]), {(i, j)}
    while q:
        x, y = q.popleft()
        for dx, dy in DIRS.values():
            n = (x + dx, y + dy)
            if not (0 <= n[0] < W and 0 <= n[1] < D):
                return False
            if n in seen or at(g, *n) in HOLDERS:
                continue
            seen.add(n)
            q.append(n)
    return True


def build(p):
    pid = p["id"]
    levels, W, D = grid_of(p)
    own = p.get("own")
    inst, terrain, plinth, notes = [], [], {}, []
    floors = {**TERRAIN, **own["floors"]} if own else TERRAIN
    for lv, g in sorted(levels.items()):
        out = outside_of(g, W, D) if own else None
        lamps = lamp_cells(levels[lv - 1], W, D, own["lampGap"]) if own and lv else set()
        for (i, j), ch in sorted(g.items()):
            if own and ch in LINKS:
                try:
                    piece, face = own_wall(own, g, out, i, j, lv)
                except PlanError as e:
                    raise PlanError(f"{pid} {e}")
                inst.append({"piece": piece, "i": i, "j": j, "level": lv, "face": face, "kind": "door" if ch in DOORS else "wall"})
            elif own and ch in UPPER and lv:
                piece = own["upper"](i, j, lv, (i, j) in lamps)
                piece, face = piece if isinstance(piece, tuple) else (piece, "S")
                inst.append({"piece": piece, "i": i, "j": j, "level": lv, "face": face, "kind": "upper"})
            elif ch in LINKS:
                piece, face, lost = wall_piece(g, i, j, ch)
                if lost:
                    notes.append(f"level {lv} cell {i},{j}: '{ch}' at a corner/tee became {piece}")
                kind = "door" if ch in DOORS else "fence" if ch in FENCES else "wall"
                inst.append({"piece": piece, "i": i, "j": j, "level": lv, "face": face, "kind": kind})
            elif ch in TERRAIN and lv == 0:
                terrain.append({"floor": floors[ch], "i": i, "j": j})
            elif ch in UPPER:
                if lv == 0:
                    raise PlanError(f"{pid}: upper floor '{ch}' on the ground at {i},{j}")
                inst.append({"piece": UPPER[ch], "i": i, "j": j, "level": lv, "face": "S", "kind": "upper"})
            elif ch == "^":
                nb = [d for d, (dx, dy) in DIRS.items() if at(g, i + dx, j + dy) not in GROUND]
                if len(nb) != 1:
                    raise PlanError(f"{pid}: steps at {i},{j} must touch the plinth on exactly one side, not {nb}")
                inst.append({"piece": "FT_Steps", "i": i, "j": j, "level": lv, "face": OPP[nb[0]], "kind": "access"})
            if lv == 0 and ch not in GROUND and not own:
                plinth[(i, j)] = STAGE_M if ch == "P" else PLINTH_M
        if lv == 0:
            for mi, mj, face, cells in ramps_of(g, pid):
                inst.append({"piece": "FT_Ramp", "i": mi, "j": mj, "level": 0, "face": face, "kind": "access"})

    # Ceilings and upper floors must be held (the game's "only over walls" rule) on the level below.
    stairwells = set()
    for t in p.get("props", []):
        piece, i, j, face = t[:4]
        lv = t[4] if len(t) > 4 else 0
        if piece in STAIRS + ("FT_Ladder",):
            cells, _, _ = footprint(piece, i, j, face)
            for c in cells:
                stairwells.add((c[0], c[1], lv + 1))
    occupied_upper = {(e["i"], e["j"], e["level"]) for e in inst if e["kind"] == "upper"}
    walls_at = {(e["i"], e["j"], e["level"]) for e in inst if e["kind"] in ("wall", "door", "fence")}
    for key, rects in (("roof", "FT_U_Ceiling"), ("meshRoof", "FT_U_MeshRoof"), ("slab", "FT_U_Slab")):
        for (i0, j0, i1, j1, lv) in p.get(key, []):
            for i in range(i0, i1 + 1):
                for j in range(j0, j1 + 1):
                    if (i, j, lv) in occupied_upper or (i, j, lv) in walls_at or (i, j, lv) in stairwells:
                        continue
                    piece = rects + ("", "_B", "_C")[(i * 7 + j * 5 + i * j) % 3] if key == "slab" else rects
                    inst.append({"piece": piece, "i": i, "j": j, "level": lv, "face": "S", "kind": "upper"})
    for e in inst:
        if e["kind"] == "upper":
            below = levels.get(e["level"] - 1)
            if below is None or not holders_ring(below, e["i"], e["j"]):
                raise PlanError(f"{pid}: {e['piece']} at {e['i']},{e['j']} level {e['level']} is not over a wall or "
                                f"inside a ring of walls on the level below")
            if (e["i"], e["j"], e["level"]) in stairwells:
                raise PlanError(f"{pid}: floor over the stairs at {e['i']},{e['j']} level {e['level']}")

    if own:
        try:
            check_own(own, levels, inst)
        except PlanError as e:
            raise PlanError(f"{pid} {e}")

    # Props.
    floor_at = {}
    for t in terrain:
        floor_at[(t["i"], t["j"], 0)] = True
    for e in inst:
        if e["kind"] == "upper":
            floor_at[(e["i"], e["j"], e["level"])] = True
    for lv, g in levels.items():
        for (i, j), ch in g.items():
            if lv == 0 and ch == " ":
                floor_at.setdefault((i, j, 0), "ground")
    taken = {}
    for e in inst:
        if e["kind"] in ("wall", "door", "fence", "access"):
            cells, _, _ = footprint(e["piece"], e["i"], e["j"], e["face"])
            for c in cells:
                taken[(c[0], c[1], e["level"])] = e["piece"]
    props = []
    for t in p.get("props", []):
        piece, i, j, face = t[:4]
        lv = t[4] if len(t) > 4 else 0
        if piece not in KIT:
            raise PlanError(f"{pid}: unknown piece {piece}")
        cells, sx, sy = footprint(piece, i, j, face)
        for c in cells:
            key = (c[0], c[1], lv)
            if not (0 <= c[0] < W and 0 <= c[1] < D):
                raise PlanError(f"{pid}: {piece} at {i},{j} {face} level {lv} runs off the plan at {c}")
            if key in taken:
                raise PlanError(f"{pid}: {piece} at {i},{j} {face} level {lv} overlaps {taken[key]} at {c}")
            if not floor_at.get(key):
                raise PlanError(f"{pid}: {piece} at {i},{j} level {lv}: no floor at {c}")
        if KIT[piece].get("wall"):
            dx, dy = DIRS[OPP[face]]
            back = at(levels[lv], i + dx, j + dy)
            if back not in BLOCKY and back not in "#":
                raise PlanError(f"{pid}: wall-mounted {piece} at {i},{j} facing {face} has no wall behind it ({back!r})")
        for c in cells:
            taken[(c[0], c[1], lv)] = piece
        kind = "access" if piece in STAIRS + ("FT_Ladder",) else "prop"
        props.append({"piece": piece, "i": i, "j": j, "level": lv, "face": face, "kind": kind})
    for e in props:
        if e["kind"] == "access":
            cells, _, _ = footprint(e["piece"], e["i"], e["j"], e["face"])
            dx, dy = DIRS[e["face"]]
            if e["piece"] in STAIRS:
                top = (cells[-1][0] + dx, cells[-1][1] + dy) if e["face"] in ("N", "E") else (cells[0][0] + dx, cells[0][1] + dy)
            else:
                top = (e["i"] + dx, e["j"] + dy)
            up = levels.get(e["level"] + 1, {})
            ch = at(up, *top)
            if ch not in UPPER and ch not in DOORS:
                raise PlanError(f"{pid}: {e['piece']} at {e['i']},{e['j']} level {e['level']} lands on {top} "
                                f"level {e['level'] + 1}, which is {ch!r}, not a floor or door")
    inst.extend(props)

    # Auto lights and fans: each roofed room gets a pendant light every ~5 m and a fan if it is 16 cells or more.
    rooms_out = {}
    for name, (ri, rj, lv) in p.get("rooms", {}).items():
        g = levels[lv]
        if at(g, ri, rj) in LINKS or at(g, ri, rj) == " " and lv == 0:
            raise PlanError(f"{pid}: room {name} cell {ri},{rj} level {lv} is {at(g, ri, rj)!r}")
        q, seen = deque([(ri, rj)]), {(ri, rj)}
        while q:
            x, y = q.popleft()
            for dx, dy in DIRS.values():
                n = (x + dx, y + dy)
                if n in seen or not (0 <= n[0] < W and 0 <= n[1] < D):
                    continue
                c = at(g, *n)
                if c in LINKS or c in GROUND or (lv > 0 and c == " "):
                    continue
                seen.add(n)
                q.append(n)
        rooms_out[name] = {"level": lv, "cells": len(seen), "cell": [ri, rj], "_cells": sorted(seen)}
        overhead = {(e["i"], e["j"]) for e in inst if e["kind"] == "upper" and e["level"] == lv + 1}
        roofed = any(c in overhead for c in seen)
        if own or not roofed or name.lower() in ("deck", "veranda", "waiting veranda", "balcony", "exercise yard"):
            continue
        # Hanging lights need a ceiling right above: a hall two storeys high gets wall lights from its plan instead.
        free = sorted(c for c in seen if (c[0], c[1], lv) not in taken and c in overhead)
        placed = []
        for c in free:
            if all(abs(c[0] - o[0]) + abs(c[1] - o[1]) >= 5 for o in placed) and \
                    all((c[0] + dx, c[1] + dy) in seen for dx, dy in DIRS.values()):
                placed.append(c)
        for c in placed:
            inst.append({"piece": "FT_P_CeilingLight", "i": c[0], "j": c[1], "level": lv, "face": "S", "kind": "prop",
                         "auto": True})
            taken[(c[0], c[1], lv)] = "FT_P_CeilingLight"
        if len(seen) >= 16:
            mid = sorted(free, key=lambda c: (abs(c[0] - sum(x for x, _ in seen) / len(seen)) +
                                              abs(c[1] - sum(y for _, y in seen) / len(seen))))
            for c in mid:
                if (c[0], c[1], lv) not in taken:
                    inst.append({"piece": "FT_P_CeilingFan", "i": c[0], "j": c[1], "level": lv, "face": "S",
                                 "kind": "prop", "auto": True})
                    taken[(c[0], c[1], lv)] = "FT_P_CeilingFan"
                    break

    for e in inst:
        cells, sx, sy = footprint(e["piece"], e["i"], e["j"], e["face"])
        e["size"] = KIT[e["piece"]]["size"]
        e["blender"] = blender_of(e["i"], e["j"], sx, sy, e["level"], e["face"], W, D,
                                  e["piece"] == "FT_H_Stair")
    if not own:
        # What stands upstairs stands on a floor; only a wall on the wall below needs none (docs/design/construction.md).
        have = {(e["i"], e["j"], e["level"]): e["piece"] for e in inst if e["kind"] == "upper"}
        walls = {(e["i"], e["j"], e["level"]) for e in inst if e["kind"] == "wall"}
        for e in [e for e in inst if e["level"] and e["kind"] in ("wall", "door")]:
            c = (e["i"], e["j"], e["level"])
            if c in have or (e["kind"] == "wall" and (c[0], c[1], c[2] - 1) in walls):
                continue
            beside = [have[n] for n in ((c[0] + dx, c[1] + dy, c[2]) for dx, dy in DIRS.values()) if n in have]
            have[c] = beside[0] if beside else "FT_U_Floor"
            inst.append({"piece": have[c], "i": c[0], "j": c[1], "level": c[2], "face": "S", "kind": "upper", "size": [1, 1],
                         "blender": blender_of(c[0], c[1], 1, 1, c[2], "S", W, D, False)})
    # Ramps' and steps' plinth side is reachable; every room must be reachable from outside (ground or steps).
    reach_check(p, levels, inst, W, D, rooms_out)
    pieces = sorted({e["piece"] for e in inst})
    slab = {"slab": [list(r) for r in p["slab"]]} if p.get("slab") else {}
    return {"id": pid, "name": p["name"], "size": p["sizeText"], "why": p["why"], "cellsX": W, "cellsY": D,
            "frame": "cell (i, j): i west->east, j south(front)->north; Blender x = i + 0.5 - W/2, y = j + 0.5 - D/2, "
                     "z = 3 * level; front of a piece = its local -Y",
            "plinth": [{"i": i, "j": j, "lift": v} for (i, j), v in sorted(plinth.items())],
            "terrain": terrain, "rooms": rooms_out, "roof": [list(r) for r in p.get("roof", [])],
            "meshRoof": [list(r) for r in p.get("meshRoof", [])],
            "fittings": [{"piece": f[0], "i": f[1], "j": f[2], "face": f[3]} for f in p.get("fittings", [])],
            "zones": p.get("zones", []), "pieces": pieces, "count": len(inst), "instances": inst, "notes": notes,
            **({"own": True} if own else {}),
            "rows": {str(lv): ["".join(at(g, i, j) for i in range(W)) for j in range(D - 1, -1, -1)]
                     for lv, g in levels.items()}, **slab}


def reach_check(p, levels, inst, W, D, rooms):
    """Walk from the map edge over open cells, doors, steps, ramps, stairs and ladders; every room cell must be hit."""
    blocked = set()
    for e in inst:
        if e["kind"] in ("wall", "fence") or (e["kind"] == "prop" and not e.get("auto")):
            cells, _, _ = footprint(e["piece"], e["i"], e["j"], e["face"])
            standable = KIT[e["piece"]].get("ceiling") or KIT[e["piece"]].get("walk") or e["piece"] in ("FT_P_Plant",)
            if not standable:
                for c in cells:
                    blocked.add((c[0], c[1], e["level"]))
    climbs, feet = [], []
    for e in inst:
        if e["piece"] in STAIRS + ("FT_Ladder",):
            cells, _, _ = footprint(e["piece"], e["i"], e["j"], e["face"])
            dx, dy = DIRS[e["face"]]
            along = sorted(cells, key=lambda c: c[0] * dx + c[1] * dy)
            foot = (along[0][0] - dx, along[0][1] - dy, e["level"])          # stepped on from here, as in the game
            head = (along[-1][0] + dx, along[-1][1] + dy, e["level"] + 1)
            climbs.append((foot, head))
            feet.append((e["piece"], foot, head))
            for c in cells:
                blocked.add((c[0], c[1], e["level"]))

    def walkable(c):
        i, j, lv = c
        if not (0 <= i < W and 0 <= j < D) or c in blocked:
            return False
        ch = at(levels.get(lv, {}), i, j)
        if lv > 0:
            return ch in UPPER or ch in DOORS or any(e["level"] == lv and e["piece"] in ("FT_U_Ceiling",) and
                                                     e["i"] == i and e["j"] == j for e in ())
        return ch not in WALLS and ch not in FENCES

    for piece, foot, head in feet:
        for what, c in (("foot", foot), ("top", head)):
            if not walkable(c):
                raise PlanError(f"{p['id']}: the {what} of {piece} at {c[0]},{c[1]} level {c[2]} is not free")

    start = [(i, j, 0) for i in range(W) for j in (0, D - 1)] + [(i, j, 0) for j in range(D) for i in (0, W - 1)]
    q = deque(c for c in start if walkable(c) and at(levels[0], c[0], c[1]) in GROUND)
    seen = set(q)
    while q:
        c = q.popleft()
        nxt = [(c[0] + dx, c[1] + dy, c[2]) for dx, dy in DIRS.values()]
        for a, b in climbs:
            if c == a:
                nxt.append(b)
            if c == b:
                nxt.append(a)
        for n in nxt:
            if n not in seen and walkable(n):
                seen.add(n)
                q.append(n)
    for name, r in rooms.items():
        cells = r.pop("_cells")
        if not any((i, j, r["level"]) in seen for i, j in cells):
            raise PlanError(f"{p['id']}: room {name} at {r['cell']} level {r['level']} can't be reached from outside")


def main():
    out_dir = os.path.join(HERE, "layouts")
    os.makedirs(out_dir, exist_ok=True)
    total, errors = 0, []
    docs = []
    for pid, p in PLANS.items():
        try:
            doc = build(p)
        except PlanError as e:
            errors.append(str(e))
            continue
        docs.append(doc)
        with open(os.path.join(out_dir, pid + ".json"), "w") as f:
            json.dump(doc, f, indent=0)
        total += doc["count"]
        print(f"{pid}: {doc['cellsX']} x {doc['cellsY']}, {doc['count']} pieces placed, {len(doc['pieces'])} kinds"
              + (f"; notes: {doc['notes']}" if doc["notes"] else ""))
    used = sorted({x for d in docs for x in d["pieces"]} | {f["piece"] for d in docs for f in d["fittings"]} |
                  {t["floor"] for d in docs for t in d["terrain"]})
    with open(os.path.join(out_dir, "_index.json"), "w") as f:
        json.dump({"buildings": [d["id"] for d in docs], "piecesUsed": used,
                   "unused": sorted(set(KIT) - set(used))}, f, indent=1)
    if errors:
        print("\n".join("ERROR " + e for e in errors))
        sys.exit(1)
    print(f"{len(docs)} buildings, {total} placements, {len(used)} of {len(KIT)} kit pieces used")
    if "--png" in sys.argv:
        import plan_png
        plan_png.draw_all(docs, os.path.join(HERE, "plans"))


if __name__ == "__main__":
    main()
