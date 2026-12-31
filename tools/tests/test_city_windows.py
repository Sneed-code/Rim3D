"""Every window of the city shows something behind its glass (sneed 2026-12-31: no blank panes): what a pane is made of must be glass one
looks through or a drawn room, never one flat colour. How the drawn rooms look is checked by tools/citygen/district/window_sheet.py."""
import json
import os
import re

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
SEEN_THROUGH = {"lit_window", "tower_glass", "hall_window", "clear_glass"}
OTHER = {"AV_GLASS", "NOISEGLASS"}    # tinted car windows, road noise screens
WALLS = re.compile(r"DX_(Window|Tower)|ST_Face(Home|Deck)|CC_Face(Fin|Grid|Tray)|PA_FaceHall|HG_FaceBay|FU_FaceShed")


def load(name):
    with open(os.path.join(ROOT, "data/city", name), encoding="utf-8") as f:
        return json.load(f)


def test_every_pane_has_something_behind_it():
    table = load("district_materials.json")
    used = {s for p in load("district_pieces.json")["pieces"].values() for s in p["slots"]}
    panes = {s for s in used if re.search(r"GLASS|PANE$|LITWIN", s)}
    assert {"LITWIN", "PANE", "TOWERGLASS"} <= panes
    flat = [s for s in sorted(panes - OTHER) if table[s]["kind"] not in SEEN_THROUGH and table[s]["kind"] not in ("lamp_glass", "dial_glass", "glow")]
    assert not flat, "panes of one flat colour: %s" % flat


def test_window_pieces_have_panes():
    pieces = load("district_pieces.json")["pieces"]
    bare = [k for k, p in pieces.items() if WALLS.match(k) and not {"LITWIN", "PANE", "TOWERGLASS"} & set(p["slots"])]
    assert not bare, "facade pieces without glass: %s" % bare


def test_the_game_knows_every_kind_of_pane():
    with open(os.path.join(ROOT, "game/Source/Rim3DEditor/DistrictArtCommandlet.cpp"), encoding="utf-8") as f:
        code = f.read()
    assert all('Kind == TEXT("%s")' % k in code for k in SEEN_THROUGH)
