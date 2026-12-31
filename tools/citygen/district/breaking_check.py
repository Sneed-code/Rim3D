#!/usr/bin/env python3
"""Every piece of the city must know how it breaks (docs/design/city-breaking.md).

breaking_check.py [placement.json ...]     placements made by build/district add the borrowed pieces they use

Fails when a piece fits no kind of data/city/breaking.json, or a kind lacks what it is made of.
"""
import json
import pathlib
import sys

DATA = pathlib.Path(__file__).resolve().parents[3] / "data" / "city"
ACTS = {"none", "core", "wall", "whole", "holes", "part", "topple"}


def kind_of(kinds, piece):
    """The kind with the longest name start that fits: the same rule as colony::district::BreakRules::kindOf."""
    best, length = None, 0
    for name, kind in kinds.items():
        for start in kind["match"]:
            if piece.startswith(start) and len(start) > length:
                best, length = name, len(start)
    return best


def pieces(placements=()):
    names = set(json.loads((DATA / "district_pieces.json").read_text())["pieces"])
    names |= set(json.loads((DATA / "districts.json").read_text())["sense"]["boxes"])
    names |= {p.split("@")[0] for f in placements for p in json.loads(pathlib.Path(f).read_text())["pieces"]}
    return sorted(names)


def problems(rules, names):
    out = []
    for name, kind in rules["kinds"].items():
        if kind.get("act") not in ACTS:
            out.append(f"kind {name}: act {kind.get('act')!r} is none of {sorted(ACTS)}")
        if kind.get("act") in ("none", "holes") and not kind.get("why"):
            out.append(f"kind {name}: says it does not come down, but not why")
        if kind.get("act") != "none" and kind.get("made") not in rules["made"]:
            out.append(f"kind {name}: made of {kind.get('made')!r}, which has no line in 'made'")
        if kind.get("act") in ("part", "topple") and not kind.get("hp"):
            out.append(f"kind {name}: no hit points")
    starts = [s for k in rules["kinds"].values() for s in k["match"]]
    out += [f"'{s}' stands under two kinds" for s in sorted({s for s in starts if starts.count(s) > 1})]
    out += [f"{n}: no kind of data/city/breaking.json fits it; add its name's start to the kind of thing it is" for n in names if not kind_of(rules["kinds"], n)]
    return out


def main():
    rules = json.loads((DATA / "breaking.json").read_text())
    names = pieces(sys.argv[1:])
    bad = problems(rules, names)
    for line in bad:
        print(line)
    stays = [n for n in names if (k := kind_of(rules["kinds"], n)) and rules["kinds"][k]["act"] == "none"]
    print(f"{len(names)} pieces, {len(names) - len(stays)} of them break, {len(stays)} stay by rule, {len(bad)} problems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
