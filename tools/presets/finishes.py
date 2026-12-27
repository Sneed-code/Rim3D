"""The finishes of the pre-made buildings: what their walls, steel and wood are made of, building by building.

    python3 tools/presets/finishes.py <kit pictures folder> <folder for the scans> [--size 4096]

The kit's walls all came in one pale block and green steel (sneed 2026-12-27: "textures exterior too bland"). Their models lay
a wall picture out over 4 m, so another picture in the same slot gives another wall without another model. This makes those
pictures from free scans (Poly Haven, CC0), with the weather a wall gets: streaks from under the eaves, grime (the splashed earth at the
foot, a slow light and dark. The steel's and the wood's come from the kit's own, in other colours. FINISHES says which slots a finish
changes (visual.finish in the defs, make_preset.py), BUILDINGS which building has which; install_pieces.py runs this on the PC.
Pictures: T_FT_X_<name>_BaseColor/_Normal/_ORM.png beside the kit's.
"""
import argparse
import json
import os
import urllib.request

import numpy as np
from PIL import Image

RULES = 1        # raise it when a picture would come out different
METRES = 4.0     # across a wall picture; its v is height / 4 + 0.1, so the foot of the wall is a tenth up
AGENT = {"User-Agent": "game-textures"}

# name: (Poly Haven scan, repeats over 4 m, colour multiplied, saturation, roughness added, metal, weather 0 to 1)
WALLS = {
    "Brick": ("castle_brick_02_red", 3, (1.06, 1.05, 1.04), 0.66, 0.0, 0.0, 0.7),
    "Stone": ("medieval_blocks_02", 2, (1.0, 1.0, 1.0), 0.75, 0.0, 0.0, 0.6),
    "Boards": ("weathered_brown_planks", 2, (1.0, 0.98, 0.95), 0.85, 0.0, 0.0, 0.6),
    "Painted": ("blue_painted_planks", 4, (1.30, 1.24, 1.14), 0.55, 0.0, 0.0, 0.7),
    "Sheet": ("corrugated_iron_03", 2, (1.18, 1.10, 1.04), 0.45, 0.0, 0.55, 1.0),
    "DarkSheet": ("corrugated_iron_02", 2, (0.95, 0.97, 1.0), 0.6, 0.0, 0.3, 0.9),
    "RustSheet": ("rusty_corrugated_iron", 2, (1.0, 1.08, 1.12), 0.72, 0.0, 0.1, 0.8),
    "Ochre": ("yellow_plaster", 2, (1.16, 1.06, 1.08), 0.72, 0.0, 0.0, 1.0),
    "Lime": ("painted_plaster_wall", 2, (1.12, 1.12, 1.06), 0.5, 0.0, 0.0, 1.0),
}
# name: (the kit's slot, colour of its paint)
PAINTS = {"Iron": ("FT_SteelSage", (68, 68, 66)), "Oxide": ("FT_SteelSage", (88, 62, 50)), "Wood": ("FT_Teak", (104, 82, 62)),
          "WoodDoor": ("FT_Shell_Entry", None), "WoodJoinery": ("FT_Shell_Joinery", None),
          "Portal": ("FT_Shell_Portal", (72, 72, 70)), "Connection": ("FT_Base_Connection", (72, 72, 70)),
          "Doors": ("FT_Shell_Doors", (72, 72, 70)), "Yard": ("FT_Shell_Yard", (72, 72, 70))}
STEEL = {"FT_Shell_Portal": "FT_X_Portal", "FT_Base_Connection": "FT_X_Connection", "FT_Shell_Doors": "FT_X_Doors", "FT_Shell_Yard": "FT_X_Yard"}
WOOD = {"FT_Teak": "FT_X_Wood", "FT_Shell_Entry": "FT_X_WoodDoor", "FT_Shell_Joinery": "FT_X_WoodJoinery"}


def finish(wall=None, steel=None):
    out = dict(WOOD)
    if wall:
        out["FT_Render"] = f"FT_X_{wall}"
    if steel:
        out.update(STEEL, FT_SteelSage=f"FT_X_{steel}")      # no green steel left on the building
    return out


FINISHES = {
    "Block": finish(None, "Iron"), "Brick": finish("Brick", "Iron"), "Stone": finish("Stone", "Oxide"),
    "Boards": finish("Boards", "Iron"), "Painted": finish("Painted"), "Sheet": finish("Sheet", "Oxide"),
    "DarkSheet": finish("DarkSheet", "Iron"), "RustSheet": finish("RustSheet", "Iron"), "Ochre": finish("Ochre", "Oxide"),
    "Lime": finish("Lime", "Iron"),
}
# The building: (finish, roof). Stores and works in sheet metal, people's houses in boards and plaster, what must hold in stone.
BUILDINGS = {
    "01_warehouse": ("Sheet", "Rust"), "02_apartments": ("Ochre", "Worn"), "03_barracks": ("Boards", "Dark"),
    "04_messhall": ("Ochre", "Rust"), "05_coldstore": ("Lime", "Worn"), "06_clinic": ("Lime", "Dark"), "07_lab": ("Lime", "Worn"),
    "08_workshop": ("DarkSheet", "Worn"), "09_power": ("Block", "Dark"), "10_hydroponics": ("Sheet", "Worn"),
    "11_prison": ("Stone", "Dark"), "12_rechall": ("Boards", "Rust"), "13_gatehouse": ("Stone", "Rust"),
    "14_tradepost": ("Painted", "Rust"), "15_barn": ("RustSheet", "Worn"), "16_refinery": ("Block", "Rust"),
    "17_hq": ("Brick", "Dark"), "18_cottage": ("Painted", "Worn"), "19_growhall": ("Lime", "Dark"), "20_boathouse": ("Boards", "Worn"),
}


# The roof's sheet (assets/stuff_textures.json). The gable ends are the wall's own material (UPitchedRoofSubsystem::SideOf).
ROOFS = {"Worn": "roof_sheet_worn", "Rust": "roof_sheet_rust", "Dark": "roof_sheet_dark"}
LOUVRES = {"09_power", "15_barn"}      # slats read as bars (sneed 2026-12-27): only where machines and animals need the air
MATERIAL = "/Game/Rim3D/Generated/FrontierTropical/Materials/MI_{s}.MI_{s}"
BOARD = "/Game/Rim3D/Generated/Buildings/FT_X_Board/SM_FT_X_Board.SM_FT_X_Board"
KINDS = {"wall", "door", "fence", "upper", "access"}


def windows(L):
    """The layout with plain glass where the plan has slats, but for the few buildings that keep them."""
    if L.get("id") not in LOUVRES and L.get("id") in BUILDINGS:
        for x in L["instances"]:
            if x["piece"] == "FT_W_Louvre":
                x["piece"] = "FT_W_Glass"
    # A post on every metre of a veranda makes a cage: posts at the ends and every third cell, a rail alone between.
    rails = {(x["i"], x["j"], x["face"] in "EW", x["level"]) for x in L["instances"] if x["piece"] == "FT_W_Rail"}
    for x in L["instances"]:
        if x["piece"] == "FT_W_Rail":
            i, j, side, level = x["i"], x["j"], x["face"] in "EW", x["level"]
            before, after = ((i, j - 1), (i, j + 1)) if side else ((i - 1, j), (i + 1, j))
            x["low"] = (*before, side, level) in rails and (*after, side, level) in rails and (j if side else i) % 3 != 0
    return L


def name_of(building, x, kit, pieces):
    """The def a piece of this building is placed as: with the building's finish, where the piece has anything to change."""
    piece = x["piece"]
    if building not in BUILDINGS or kit[piece]["kind"] not in KINDS or piece not in pieces:
        return piece
    look, roof = BUILDINGS[building]
    slots = set(pieces[piece].get("materials") or [])
    dark = piece == "FT_U_Ceiling" and not (x["i"] % 4 == 1 and x["j"] % 4 == 1)      # one tube in sixteen
    low = bool(x.get("low"))
    if not dark and not low and not slots & set(FINISHES[look]):
        return piece
    return f"{piece}_{look}{roof if kit[piece]['kind'] == 'wall' else ''}{'Dark' if dark else ''}{'Low' if low else ''}"


LOW = "/Game/Rim3D/Generated/Buildings/FT_W_RailLow/SM_FT_W_RailLow.SM_FT_W_RailLow"
LOW_HEIGHT = 1.099      # the post over the handrail; its pieces 2 and 3 of what a broken rail falls into


def child_of(name, parent, look, roof, slots, dark):
    """The piece again in another finish: everything is its parent's, only the materials differ."""
    change = {k: v for k, v in FINISHES[look].items() if k in slots}
    if dark:
        change["FT_Lights"] = "FT_SteelGalv"
    visual = {"finish": {k: MATERIAL.format(s=v) for k, v in sorted(change.items())}, "finishBoard": BOARD}
    if name.endswith("Low"):
        visual["mesh"] = LOW
        for key in ("chunkMeshes", "chunkMass"):
            visual[key] = [v for i, v in enumerate(parent["visual"][key]) if i not in (1, 2)]
    if roof:
        visual["roofSheet"] = ROOFS[roof]
    return {"defName": name, "parent": parent["defName"], "source": parent["source"], "building": {"sameShapeAs": parent["defName"]},
            "visual": visual, "ours": ["everything here: a finish of the parent (tools/presets/finishes.py)"]}


def fetch(scan, folder):
    """A scan's colour, OpenGL normal and roughness at 2K, downloaded once."""
    os.makedirs(folder, exist_ok=True)
    out, files = {}, None
    for kind, name in (("Diffuse", "color"), ("nor_gl", "normal"), ("Rough", "rough")):
        path = os.path.join(folder, f"{scan}_{name}.jpg")
        if not os.path.exists(path):
            def get(url):
                with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=300) as r:
                    return r.read()
            files = files or json.loads(get(f"https://api.polyhaven.com/files/{scan}"))
            data = get(files[kind]["2k"]["jpg"]["url"])
            with open(path + ".part", "wb") as f:
                f.write(data)
            os.replace(path + ".part", path)
        out[name] = Image.open(path).convert("RGB")
    return out


def tiled(im, size, repeats):
    step = -(-size // repeats)
    one = np.asarray(im.resize((step, step), Image.LANCZOS))
    return np.tile(one, (repeats, repeats, 1))[:size, :size].astype(np.float32)


def noise(rng, size, cells):
    """Soft noise 0 to 1 that repeats across; `cells` = (down, across)."""
    n = rng.random(cells, dtype=np.float32)
    n = np.pad(n, 2, mode="wrap")
    big = Image.fromarray(n).resize((size + 4 * size // cells[1], size + 4 * size // cells[0]), Image.BICUBIC)
    a = np.asarray(big)
    dy, dx = 2 * size // cells[0], 2 * size // cells[1]
    return np.clip(a[dy:dy + size, dx:dx + size], 0, 1)


def weather(rng, size):
    """Dark streaks and grime, 0 to 1. Row 0 is the top: height over the floor = (0.9 - row) * 4."""
    high = (0.9 - (np.arange(size, dtype=np.float32) + 0.5) / size)[:, None] * METRES
    slow = noise(rng, size, (5, 7))
    fine = noise(rng, size, (40, 44))
    long = 0.15 + 1.1 * noise(rng, size, (1, 70)) ** 2            # how far each streak runs down from under the eaves
    lines = noise(rng, size, (3, 260)) * 0.6 + noise(rng, size, (3, 90)) * 0.4
    under = np.clip(1.0 - np.maximum(3.0 - high, 0.0) / long, 0, 1) * np.clip(lines * 2.2 - 0.6, 0, 1)
    return np.clip(under * 0.75 + np.clip(slow * 1.6 - 0.75, 0, 1) * 0.28 * (0.6 + fine), 0, 1)[..., None]


def write(folder, name, color, normal, orm):
    for kind, a in (("BaseColor", color), ("Normal", normal), ("ORM", orm)):
        Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(folder, f"T_FT_X_{name}_{kind}.png"), compress_level=3)


def wall(folder, scans, name, size):
    scan, repeats, tint, saturation, rougher, metal, amount = WALLS[name]
    got = fetch(scan, scans)
    rng = np.random.default_rng(sum(name.encode()))
    color, normal, rough = (tiled(got[k], size, repeats) for k in ("color", "normal", "rough"))
    grey = color.mean(axis=2, keepdims=True)
    color = (grey + (color - grey) * saturation) * np.array(tint, np.float32)
    if name == "Brick":     # dust in the hollows: the scan's black gaps look burnt from ten metres
        color += (color.mean(axis=(0, 1), keepdims=True) - color) * 0.32
    slow = noise(rng, size, (4, 5)) * 0.6 + noise(rng, size, (11, 13)) * 0.4    # no two metres alike, so the repeats don't show
    color *= (0.84 + 0.32 * slow)[..., None]
    grime = weather(rng, size)
    color *= 1.0 - 0.46 * amount * grime * np.array([0.92, 1.0, 1.06], np.float32)
    shine = np.clip(rough[..., :1] + rougher * 255 + 50 * grime, 40, 250)
    dull = metal * 255 * np.clip(1.0 - grime, 0, 1)
    write(folder, name, color, normal, np.concatenate([np.full_like(shine, 250.0), shine, dull], axis=2))


def paint(folder, name):
    slot, to = PAINTS[name]
    def kit(kind):
        im = Image.open(os.path.join(folder, f"T_{slot}_{kind}.png"))
        return np.asarray(im.convert("RGB")).astype(np.float32)
    color = kit("BaseColor")
    grey = color.mean(axis=2, keepdims=True)
    if to and slot != "FT_Teak":  # the paint only: rust, scratches and bare metal stay as they are
        green = np.clip((color[..., 1:2] - color[..., 0:1]) / 14.0, 0, 1)
        color += (np.array(to, np.float32) * (grey / max(1.0, float(np.median(grey[green > 0.5])))) - color) * green
        color = grey + (color - grey) * 0.7
    if name in ("Wood", "WoodDoor", "WoodJoinery", "Doors"):        # wood: greyed and browned by the sun
        green = np.clip((color[..., 1:2] - color[..., 0:1]) / 14.0, 0, 1)       # the steel frame on a door's picture
        color += (np.array(PAINTS["Iron"][1], np.float32) * (grey / 105.0) - color) * green
        warm = np.clip((color[..., 0:1] - color[..., 2:3]) / 40.0, 0, 1)
        color += ((grey + (color - grey) * 0.52) * np.array([0.90, 0.92, 0.95], np.float32) - color) * warm
    write(folder, name, color, kit("Normal"), kit("ORM"))


def main(kit_folder, scans, size=4096):
    made = 0
    book = os.path.join(kit_folder, "finishes_made.json")
    known = json.load(open(book)) if os.path.exists(book) else {}
    for name in [*WALLS, *PAINTS]:
        source = ""
        if name in PAINTS:
            s = os.stat(os.path.join(kit_folder, f"T_{PAINTS[name][0]}_BaseColor.png"))
            source = f"{s.st_size}:{int(s.st_mtime)}"
        key = [RULES, size, str(WALLS.get(name) or PAINTS[name]), source]
        if known.get(name) == key and os.path.exists(os.path.join(kit_folder, f"T_FT_X_{name}_ORM.png")):
            continue
        if name in WALLS:
            wall(kit_folder, scans, name, size)
        else:
            paint(kit_folder, name)
        known[name] = key
        with open(book, "w") as f:
            json.dump(known, f, indent=1)
        made += 1
    return made


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("kit"), ap.add_argument("scans"), ap.add_argument("--size", type=int, default=4096)
    a = ap.parse_args()
    print(f"PRESETFINISHES {main(a.kit, a.scans, a.size)} finish(es) made")
