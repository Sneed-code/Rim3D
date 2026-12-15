"""City roads kit (docs/design/roads.md): writes the game's entries for the Astra road runs.

  python tools/roads/make_entries.py <_roads folder> [--copy]

<_roads folder> is Rim3D_Codex/_roads (RD_Kit, RD_Street, RD_Furniture, RD_Sounds from tools/roads/run_astra.ps1).
Writes, from each run's pieces.json:
  assets/codex_art.json      a "prep" and a "buildings" entry per model, RD_K_/RD_S_/RD_F_<Piece> (own origin kept)
  data/defs/Things/StreetProps.json   the street props as buildable, breakable buildings (Street tab)
  data/defs/SoundCues/Cues.json       a cue per Astra sound (tone placeholder until the WAVs load)
With --copy it also copies <run>/pieces/<Piece>.glb to Rim3D_Codex/<Prefix><Piece>/<Prefix><Piece>.glb (on the PC)
and the WAVs to game/Content/Rim3D/Sounds/cues/<Cue>/.
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUNS = {"RD_Kit": "RD_K_", "RD_Street": "RD_S_", "RD_Furniture": "RD_F_"}
CREDIT = "Codex Astra 6.3 (our own model, city roads kit 2026-12-15)"

# The props built from the Street tab. Numbers are ours (RimWorld has no street furniture): costs by the metal in them,
# work and hit points by their size, like the lamps and the sandbags.
#   piece: (label, size, costs, hp, work, beauty, passability, fill, breakAs, material, hit, wrecked, extra)
LAMP_WARM = [1.0, 0.86, 0.66]
LAMP_SODIUM = [1.0, 0.62, 0.3]
PROPS = {
    # Street lights and signals: powered, glowing.
    "RD_S_StreetLight_Single": ("street light", [1, 1], {"Steel": 60, "ComponentIndustrial": 1}, 150, 2400, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Lamp_Break",
                                {"glower": {"radius": 12.0, "lift": 8.4, "color": LAMP_WARM}, "power": {"consumption": 60}, "researchPrerequisite": "Electricity",
                                 "description": "A tall galvanised street light, one LED head on a swept arm over the road. Lights the street at night."}),
    "RD_S_StreetLight_Double": ("double street light", [1, 1], {"Steel": 90, "ComponentIndustrial": 2}, 180, 3200, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Lamp_Break",
                                {"glower": {"radius": 14.0, "lift": 9.4, "color": LAMP_WARM}, "power": {"consumption": 120}, "researchPrerequisite": "Electricity",
                                 "description": "A median street light with two arms, lighting both carriageways of an avenue."}),
    "RD_S_StreetLight_Old": ("sodium street light", [1, 1], {"Steel": 60, "ComponentIndustrial": 1}, 140, 2400, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Lamp_Break",
                             {"glower": {"radius": 11.0, "lift": 7.0, "color": LAMP_SODIUM}, "power": {"consumption": 70}, "researchPrerequisite": "Electricity",
                              "description": "An old street light with a cast iron base and a buzzing orange sodium lamp."}),
    "RD_S_PedestrianLamp": ("pavement lamp", [1, 1], {"Steel": 30, "ComponentIndustrial": 1}, 90, 1200, 1, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Lamp_Break",
                            {"glower": {"radius": 8.0, "lift": 4.0, "color": LAMP_WARM}, "power": {"consumption": 30}, "researchPrerequisite": "Electricity",
                             "description": "A low lantern on a post for pavements, squares and footpaths."}),
    "RD_S_TrafficSignal_Mast": ("traffic signal mast", [1, 1], {"Steel": 120, "ComponentIndustrial": 3}, 220, 4800, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Signal_Break",
                                {"power": {"consumption": 40}, "researchPrerequisite": "Electricity",
                                 "description": "Traffic lights hung on a mast arm over a junction, with a camera on top."}),
    "RD_S_TrafficSignal_Post": ("traffic signal post", [1, 1], {"Steel": 40, "ComponentIndustrial": 2}, 120, 1800, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Signal_Break",
                                {"power": {"consumption": 20}, "researchPrerequisite": "Electricity",
                                 "description": "Traffic lights and a walk signal on a kerbside post, with a push button for walkers."}),
    "RD_S_CCTV_Pole": ("camera pole", [1, 1], {"Steel": 30, "ComponentIndustrial": 2}, 100, 1600, -1, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Electric_Sparks",
                       {"power": {"consumption": 10}, "researchPrerequisite": "Electricity", "description": "A street camera on a pole, watching the crossing."}),
    "RD_S_Bollard_Light": ("lit bollard", [1, 1], {"Steel": 15, "ComponentIndustrial": 1}, 80, 600, 0, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_CastIron", "Lamp_Break",
                           {"glower": {"radius": 4.0, "lift": 0.9, "color": LAMP_WARM}, "power": {"consumption": 10}, "researchPrerequisite": "Electricity",
                            "description": "A steel bollard with a warm light in its top, along paths and plazas."}),
    # Signs.
    "RD_S_Sign_Stop": ("stop sign", [1, 1], {"Steel": 15}, 60, 600, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "A battered stop sign on a post."}),
    "RD_S_Sign_GiveWay": ("give way sign", [1, 1], {"Steel": 15}, 60, 600, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "A give way triangle on a post."}),
    "RD_S_Sign_Speed": ("speed limit sign", [1, 1], {"Steel": 15}, 60, 600, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "A 40 speed limit sign on a post."}),
    "RD_S_Sign_NoEntry": ("no entry sign", [1, 1], {"Steel": 15}, 60, 600, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "A no entry sign on a post."}),
    "RD_S_Sign_Crossing": ("crossing sign", [1, 1], {"Steel": 20}, 60, 700, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "A lit pedestrian crossing sign on a post."}),
    "RD_S_Sign_StreetName": ("street name sign", [1, 1], {"Steel": 15}, 60, 600, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SignPlate", "Pole_Bend", {"description": "Street name plates on a corner post."}),
    "RD_S_Sign_Overhead": ("overhead gantry sign", [8, 1], {"Steel": 300, "ComponentIndustrial": 2}, 400, 7200, 0, "PassThroughOnly", 0.1, "metal", "Steel", "Impact_SheetSteel", "SheetSteel_Break",
                           {"description": "A steel lattice gantry spanning the road with big direction boards."}),
    "RD_S_Pole_Utility": ("utility pole", [1, 1], {"WoodLog": 30, "Steel": 20}, 180, 2400, -1, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Pole_Fall",
                          {"description": "A tall pole hung with cables, junction boxes and old posters."}),
    # Bollards and barriers.
    "RD_S_Bollard_Steel": ("steel bollard", [1, 1], {"Steel": 10}, 120, 500, 0, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_CastIron", "", {"description": "A short steel post keeping cars off the pavement."}),
    "RD_S_Bollard_Concrete": ("concrete bollard", [1, 1], {"BlocksGranite": 15}, 160, 600, 0, "PassThroughOnly", 0.35, "concrete", "Stone", "Impact_Concrete", "Concrete_Break",
                              {"description": "A squat concrete bollard."}),
    "RD_S_Barrier_Jersey": ("concrete road barrier", [2, 1], {"BlocksGranite": 40}, 300, 1600, -1, "PassThroughOnly", 0.75, "concrete", "Stone", "Impact_Concrete", "Concrete_Break",
                            {"description": "A heavy concrete jersey barrier. Good cover, like sandbags."}),
    "RD_S_Barrier_Water": ("water barrier", [2, 1], {"Steel": 10}, 90, 500, -1, "PassThroughOnly", 0.6, "plastic", "Wood", "Impact_Plastic", "Plastic_Break",
                           {"description": "A plastic barrier block filled with water, for roadworks."}),
    "RD_S_Barrier_Works": ("roadworks barrier", [2, 1], {"Steel": 20}, 70, 500, -1, "PassThroughOnly", 0.3, "plastic", "Wood", "Impact_Plastic", "Plastic_Break",
                           {"description": "A striped roadworks barrier on feet, with a flashing amber lamp."}),
    "RD_S_Barrier_Arm": ("boom barrier", [1, 1], {"Steel": 40, "ComponentIndustrial": 1}, 120, 1600, 0, "PassThroughOnly", 0.2, "metal", "Steel", "Barrier_Arm", "Pole_Bend",
                         {"description": "A striped barrier arm on its motor box, for a gate or a checkpoint."}),
    "RD_S_Cone": ("traffic cone", [1, 1], {"Steel": 2}, 30, 100, -1, "PassThroughOnly", 0.1, "rubber", "Wood", "Cone_Knock", "Cone_Knock", {"description": "A scuffed orange traffic cone."}),
    "RD_S_Fence_Temp": ("site fence", [3, 1], {"Steel": 25}, 100, 800, -1, "Impassable", 0.4, "metal", "Steel", "Impact_SheetSteel", "SheetSteel_Break",
                        {"description": "A temporary mesh fence panel on concrete feet, hung with a contractor's banner."}),
    # Street furniture.
    "RD_F_Bench_Steel": ("street bench", [2, 1], {"Steel": 30, "WoodLog": 20}, 120, 1500, 2, "Standable", 0.3, "metal", "Steel", "Impact_SheetSteel", "Bench_Break",
                         {"stats": {"comfort": 0.5}, "building": {"isSittable": True}, "description": "A park bench of hardwood slats on cast steel legs."}),
    "RD_F_Bench_Concrete": ("concrete bench", [2, 1], {"BlocksGranite": 30, "WoodLog": 10}, 200, 1500, 1, "Standable", 0.3, "concrete", "Stone", "Impact_Concrete", "Concrete_Break",
                            {"stats": {"comfort": 0.4}, "building": {"isSittable": True}, "description": "A concrete block bench with a timber top."}),
    "RD_F_BikeRack": ("bike rack", [2, 1], {"Steel": 25}, 100, 800, 0, "PassThroughOnly", 0.2, "metal", "Steel", "Impact_Pole", "", {"description": "Steel hoops for locking bikes, one old frame still chained up."}),
    "RD_F_Bin_Street": ("street bin", [1, 1], {"Steel": 20}, 80, 600, -1, "PassThroughOnly", 0.4, "metal", "Steel", "Impact_SheetSteel", "SheetSteel_Break", {"description": "A domed litter bin with an ashtray top."}),
    "RD_F_Bin_Recycle": ("recycling bins", [2, 1], {"Steel": 30}, 100, 800, -1, "PassThroughOnly", 0.5, "metal", "Steel", "Impact_SheetSteel", "SheetSteel_Break", {"description": "Three bins for glass, cans and paper."}),
    "RD_F_Dumpster": ("dumpster", [2, 1], {"Steel": 80}, 250, 2000, -3, "Impassable", 0.8, "metal", "Steel", "Impact_SheetSteel", "SheetSteel_Break", {"description": "A wheeled steel dumpster with plastic lids, tagged and dented. Good cover."}),
    "RD_F_Hydrant": ("fire hydrant", [1, 1], {"Steel": 25}, 150, 800, 0, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_CastIron", "Hydrant_Break", {"description": "A cast iron fire hydrant on the kerb."}),
    "RD_F_BusShelter": ("bus shelter", [4, 2], {"Steel": 120, "ComponentIndustrial": 2}, 260, 4800, 2, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_SheetSteel", "Glass_Shelter_Break",
                        {"glower": {"radius": 5.0, "lift": 2.4, "color": [0.8, 0.9, 1.0]}, "power": {"consumption": 40}, "researchPrerequisite": "Electricity",
                         "description": "A glass bus shelter with a lit advert, an arrivals board and a bench."}),
    "RD_F_Cabinet_Utility": ("utility cabinet", [1, 1], {"Steel": 40, "ComponentIndustrial": 1}, 150, 1200, -1, "Impassable", 0.6, "metal", "Steel", "Impact_SheetSteel", "Electric_Sparks", {"description": "A green street cabinet of switchgear, covered in stickers."}),
    "RD_F_Transformer_Box": ("transformer box", [2, 2], {"Steel": 100, "ComponentIndustrial": 3}, 300, 3600, -2, "Impassable", 0.8, "metal", "Steel", "Impact_SheetSteel", "Electric_Sparks", {"description": "A fenced transformer on a concrete plinth, humming."}),
    "RD_F_Kiosk_Info": ("info kiosk", [1, 1], {"Steel": 30, "ComponentIndustrial": 1}, 100, 1200, 1, "PassThroughOnly", 0.4, "metal", "Steel", "Impact_SheetSteel", "Electric_Sparks",
                        {"power": {"consumption": 30}, "researchPrerequisite": "Electricity", "description": "A street map kiosk with a glowing screen."}),
    "RD_F_ParkingMeter": ("parking meter", [1, 1], {"Steel": 15, "ComponentIndustrial": 1}, 60, 600, 0, "PassThroughOnly", 0.15, "metal", "Steel", "Impact_Pole", "Electric_Sparks", {"description": "A pay-and-display parking meter."}),
    "RD_F_Mailbox": ("post box", [1, 1], {"Steel": 30}, 120, 800, 0, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_CastIron", "", {"description": "A red street post box."}),
    "RD_F_Vending_Box": ("newspaper box", [1, 1], {"Steel": 25}, 80, 600, 0, "PassThroughOnly", 0.3, "metal", "Steel", "Impact_SheetSteel", "Glass_Shelter_Break", {"description": "A coin-op newspaper box on the kerb."}),
    "RD_F_Planter_Concrete": ("concrete planter", [2, 2], {"BlocksGranite": 40}, 250, 1600, 3, "Impassable", 0.5, "concrete", "Stone", "Impact_Concrete", "Concrete_Break", {"description": "A big concrete planter with a scruffy shrub."}),
    "RD_F_Tree_Guard": ("tree guard", [1, 1], {"Steel": 15}, 80, 500, 0, "PassThroughOnly", 0.2, "metal", "Steel", "Impact_Pole", "", {"description": "A steel cage round a young street tree."}),
    "RD_F_Pipe_Steam": ("steam vent", [1, 1], {"Steel": 20}, 120, 800, -1, "PassThroughOnly", 0.2, "metal", "Steel", "Impact_CastIron", "", {"description": "A striped steam pipe rising out of the pavement."}),
    "RD_F_Pallet_Stack": ("pallet stack", [1, 1], {"WoodLog": 20}, 80, 400, -1, "PassThroughOnly", 0.5, "wood", "Wood", "", "", {"description": "Wrapped goods stacked on a wooden pallet."}),
    "RD_F_Crates_Market": ("market crates", [1, 1], {"Steel": 10}, 60, 300, 0, "PassThroughOnly", 0.5, "plastic", "Wood", "Impact_Plastic", "Plastic_Break", {"description": "Stacked plastic market crates."}),
    "RD_F_Trash_Bags": ("trash bags", [1, 1], {"Cloth": 4}, 20, 100, -4, "Standable", 0.2, "soft", "Wood", "", "", {"description": "Black bin bags piled on the kerb."}),
    "RD_F_Litter_Scatter": ("street litter", [2, 2], {"Cloth": 2}, 10, 60, -5, "Standable", 0.0, "soft", "Wood", "", "", {"description": "Cans, wrappers and cigarette ends scattered on the ground."}),
    "RD_F_AC_Unit_Wall": ("wall air conditioner", [1, 1], {"Steel": 30, "ComponentIndustrial": 1}, 80, 1000, -1, "Standable", 0.0, "metal", "Steel", "Impact_SheetSteel", "Electric_Sparks",
                          {"building": {"wallMounted": True, "solid": False}, "description": "An outdoor air conditioner unit hung high on a wall. Needs a wall behind it."}),
    "RD_F_Payphone_Wall": ("payphone", [1, 1], {"Steel": 25, "ComponentIndustrial": 1}, 80, 1000, 0, "Standable", 0.0, "metal", "Steel", "Impact_SheetSteel", "Electric_Sparks",
                           {"building": {"wallMounted": True, "solid": False}, "description": "A battered payphone on a wall. Needs a wall behind it."}),
}
# The wall-mounted ones sit against the wall behind their cell (codex_prep "mount", as batch 22's wall decor).
MOUNTS = {"RD_F_AC_Unit_Wall": {"backY": 0.75, "bottomZ": 2.2}, "RD_F_Payphone_Wall": {"backY": 0.75, "bottomZ": 1.0}}

# Sounds: tones for the placeholder until the WAVs are read, by kind.
SOUND_VOLUME = {"Loop": 0.35, "Step": 0.25, "Ambience": 0.3}


def def_name(model):
    return "Street" + model.split("_", 2)[2].replace("_", "")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    runs = Path(sys.argv[1])
    copy = "--copy" in sys.argv
    art_path = ROOT / "assets/codex_art.json"
    art = json.loads(art_path.read_text(encoding="utf-8"))
    art["buildings"] = [b for b in art["buildings"] if not b["art"]["name"].startswith(("RD_K_", "RD_S_", "RD_F_"))]
    for key in [k for k in art["prep"] if k.startswith(("RD_K_", "RD_S_", "RD_F_"))]:
        del art["prep"][key]
    models = []
    for run, prefix in RUNS.items():
        for piece in json.loads((runs / run / "pieces.json").read_text(encoding="utf-8")):
            name = prefix + piece["name"]
            models.append(name)
            # One shared set of maps per material (the runs share theirs across pieces: RD_S_Coat, RD_K_Kerbstone ...),
            # written once to assets/raw/codex/RoadKit_Textures and made once in Unreal (GunArt sharedMaterialDir).
            entry = {"kind": "building", "turn": "none", "keepOrigin": True, "sharedSlots": "RoadKit_Textures"}
            if name in PROPS:
                entry["def"] = def_name(name)
            if name in MOUNTS:
                entry = {"kind": "building", "def": def_name(name), "turn": "none", "mount": MOUNTS[name], "sharedSlots": "RoadKit_Textures"}
            art["prep"][name] = entry
            build = {"credit": CREDIT, "art": {"name": name, "fbx": f"assets/raw/codex/{name}/{name}_Game.fbx", "combine": True,
                                               "slotTextureDir": "assets/raw/codex/RoadKit_Textures",
                                               "sharedMaterialDir": "/Game/Rim3D/Generated/RoadKit/Materials", "normalOpenGL": True}}
            if name in PROPS:
                build = {"def": def_name(name), **build}
            else:
                build = {"kit": "roads", **build}
            art["buildings"].append(build)
            if copy:
                dest = runs.parent / name
                dest.mkdir(exist_ok=True)
                shutil.copy2(runs / run / piece["file"], dest / f"{name}.glb")
    art_path.write_text(json.dumps(art, indent=1, ensure_ascii=False), encoding="utf-8")

    defs = []
    for name, (label, size, costs, hp, work, beauty, passability, fill, break_as, material, hit, wrecked, extra) in PROPS.items():
        if name not in models:
            continue
        d = {"defName": def_name(name), "parent": "BuildingBase", "label": label, "description": extra.get("description", ""),
             "source": "ours (city roads, sneed 2026-12-15: street props like a gritty future city, breakable); model: Codex Astra 6.3",
             "visual": {"mesh": f"/Game/Rim3D/Generated/Buildings/{name}/SM_{name}.SM_{name}", "breakAs": break_as,
                        "sound": {"material": material}},
             "size": size, "costs": costs, "passability": passability, "fillPercent": fill, "designationCategory": "Street",
             "stats": {"maxHitPoints": hp, "workToBuild": float(work), "flammability": 0.4 if break_as in ("wood", "soft", "plastic", "rubber") else 0.0,
                       "beauty": beauty},
             "building": {"solid": False},
             "ours": ["costs", "stats", "glower", "power", "building.solid false until the model is measured on the PC (SolidShapes)"]}
        if hit:
            d["visual"]["sound"]["hit"] = hit
        if wrecked:
            d["visual"]["sound"]["wrecked"] = wrecked
        for key in ("glower", "power", "researchPrerequisite"):
            if key in extra:
                d[key] = extra[key]
        if "stats" in extra:
            d["stats"].update(extra["stats"])
        if "building" in extra:
            d["building"].update(extra["building"])
        defs.append(d)
    research_path = ROOT / "data/defs/Research/Research.json"
    research = research_path.read_text(encoding="utf-8")
    powered = [d["defName"] for d in defs if d.get("researchPrerequisite") == "Electricity"]
    marker = '"defName": "Electricity"'
    at = research.find(marker)
    things = research.find('"Things": [', at)
    if at >= 0 and things >= 0:
        close = research.find("]", things)
        listed = research[things:close]
        extra = [n for n in powered if f'"{n}"' not in listed]
        if extra:
            research = research[:close] + "".join(f', "{n}"' for n in extra) + research[close:]
            research_path.write_text(research, encoding="utf-8")
    (ROOT / "data/defs/Things/StreetProps.json").write_text(json.dumps(defs, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")

    # Sound cues.
    sounds = json.loads((runs / "RD_Sounds/sounds.json").read_text(encoding="utf-8"))
    cues_path = ROOT / "data/defs/SoundCues/Cues.json"
    cues = json.loads(cues_path.read_text(encoding="utf-8"))
    have = {c["defName"] for c in cues}
    lines = cues_path.read_text(encoding="utf-8").rstrip().rstrip("]").rstrip().rstrip(",")
    added = []
    used = {d["visual"]["sound"][slot] for d in defs for slot in ("hit", "wrecked") if slot in d["visual"]["sound"]}
    for cue, info in sounds.items():
        if copy:
            folder = ROOT / "game/Content/Rim3D/Sounds/cues" / cue
            folder.mkdir(parents=True, exist_ok=True)
            for i, f in enumerate(info["files"], 1):
                shutil.copy2(runs / "RD_Sounds" / f, folder / f"astra_{i}.wav")
        if cue in have or cue not in used:
            continue  # cues nothing plays yet keep their WAVs for later (vehicles, the city ambience)
        loop = bool(info.get("loop"))
        label = cue.replace("_Loop", "").replace("_", " ").lower()
        vol = 0.3 if loop else (0.25 if cue.startswith("Step_") else 0.6)
        rng = 25 if cue.startswith("Step_") else (40 if loop else 60)
        added.append(json.dumps({"defName": cue, "label": label, "loop": loop, "volume": vol, "range": rng, "priority": 3 if cue.startswith("Step_") else 2,
                                 "tone": {"wave": "noise", "hz": 300, "seconds": 0.08 if not loop else 1.0}}))
    if added:
        cues_path.write_text(lines + ",\n  " + ",\n  ".join(added) + "\n]\n", encoding="utf-8")
    print(f"{len(models)} models, {len(defs)} props, {len(added)} new cues")
    return 0


if __name__ == "__main__":
    sys.exit(main())
