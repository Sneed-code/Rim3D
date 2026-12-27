"""What each piece of the pre-made buildings IS to the game (docs/design/preset-buildings.md "What each piece does").

make_preset.py makes the def of a piece from the kit (its look, its base, its cost); `apply` below then turns it into a working
wall, door, ceiling, roof fitting, tank or lamp. Rules by kind, with the few pieces that need more in EXTRA. RimWorld's
numbers are written out where a piece can't be a child of the game's own def (a child would inherit its drawing).
"""
from texts import TEXT

PART = "/Game/Rim3D/Generated/Buildings/{p}/{part}_Game.{part}_Game"

# Hit points of a wall: 300 (RimWorld's wall) times what its material gives as stuff (steel 1, granite 1.7, here rendered block 1.4).
WALL_HP = {"FT_W_Heavy": 510, "FT_W_Slit": 510, "FT_W_SecWall": 510, "FT_W_Bunker": 510, "FT_W_BunkerPier": 510}
BLOCK = {"block", "timber", "concrete"}         # the louvre wall is a block wall with timber blades
# How much daylight a wall lets in (building.daylight, 0..1).
DAYLIGHT = {"FT_W_Glass": 0.8, "FT_W_GlassInner": 0.7, "FT_W_Louvre": 0.35, "FT_W_Vent": 0.2, "FT_W_Slit": 0.15,
            "FT_W_Mesh": 0.9, "FT_W_Rail": 0.9, "FT_W_Cage": 0.9, "FT_W_Lattice": 0.9, "FT_W_CabinWall": 0.8,
            "FT_H_Window": 0.8, "FT_H_WindowFin": 0.8, "FT_H_InnerGlass": 0.7, "FT_A_TopLight": 0.8, "FT_A_PartitionGlass": 0.7}
# Seen through anyway, so the low-wall view leaves them whole.
STAYS_WHOLE = {"FT_W_Rail", "FT_W_Lattice", "FT_W_PenRail", "FT_Fence_Mesh", "FT_Fence_Paddock"}
# The scan drawn on what the roof adds above such a wall (gable ends).
SURFACE = {"block": "wall_concrete_painted", "timber": "wall_concrete_painted", "glass": "wall_concrete_painted",
           "concrete": "wall_concrete_old", "panel": "roof_metal", "steel": "roof_metal", "mesh": "roof_metal"}
# Turning parts: name -> (part, turns a minute). They turn with the wind (no power) or while the machine runs.
ROTORS = {"FT_P_CeilingFan": ("Blades", 110), "FT_RF_Turbine": ("Cowl", 50), "FT_P_WindTurbine": ("Rotor", 24),
          "FT_P_Generator": ("Fan", 420), "FT_W_Cooler": ("Fan", 360)}
# Parts drawn on their own: a door's leaf, glass (see-through) and what turns. All others stand still and stay in the model.
MOVES = {"moving": {"anims": "", "parts": [], "play": []}}

DOOR = {"thingClass": "Building_Door", "passability": "PassThroughOnly", "fillPercent": 1.0, "costs": {"Steel": 25}}
OPEN = {"FT_D_Bars", "FT_D_RailGate"}           # you see through them: no door that hides a room's light
GATES = {"FT_D_FenceGate", "FT_D_PenGate", "FT_D_PaddockGate"}


def plain(d, *drop):
    """A def of its own: a building with only what is said here."""
    for k in ("parent", "stuffCategories", "costStuffCount", "costs", "stats", "passability", "fillPercent", "building", "power", *drop):
        d.pop(k, None)
    d["parent"] = "BuildingBase"


def wall(d, name, e):
    plain(d)
    hp = WALL_HP.get(name, 420 if e["mat"] in BLOCK else 300)
    d.update({"passability": "Impassable", "fillPercent": 1.0, "costs": {"Steel": 5},
              "stats": {"maxHitPoints": hp, "workToBuild": 194.4, "flammability": 0.0},
              "building": {"holdsRoof": True, "dragShape": "Outline", "isPlaceOverableWall": True},
              "power": {"wiring": True}})
    if name in DAYLIGHT:
        d["building"]["daylight"] = DAYLIGHT[name]
    d["visual"].update({"link": {"thickness": 0.25}, "ownMesh": True, "surface": SURFACE[e["mat"]]})
    d["notes"] = "RimWorld's wall (5 stuff, 135 ticks, 300 hit points times its material); wires run inside it (power.wiring)."
    d["ours"] = ["visual", "designationCategory", "costs: steel for the whole kit", "power.wiring", "building.daylight"]


def door(d, name, e):
    plain(d)
    d.update({k: v for k, v in DOOR.items()})
    d["stats"] = {"maxHitPoints": 160, "workToBuild": 1224, "flammability": 0.4 if e["mat"] == "timber" else 0.0}
    d["building"] = {"holdsRoof": True, "keepFacing": True, "canPlaceOverWall": True}
    if name in OPEN:
        d["building"]["daylight"] = 0.9
    d["power"] = {"wiring": True}
    if e.get("motion") == "lift":                   # as the star port's roller door
        d["door"] = {"motor": True, "openSpeedFactor": 0.75, "closeDelayTicks": 180}
    d["notes"] = "RimWorld's door (25 stuff, 850 ticks, 160 hit points)."
    d["ours"] = ["visual", "designationCategory", "costs: steel for the whole kit", "building.keepFacing", "power.wiring"]


def fence(d, name, e, gate):
    plain(d)
    d.update({"passability": "PassThroughOnly", "fillPercent": 0.25, "costs": {"Steel": 25 if gate else 1},
              "stats": {"maxHitPoints": 20 if gate else 40, "workToBuild": 720 if gate else 100.8,
                        "flammability": 1.0 if e["mat"] == "timber" else 0.0},
              "building": {"fence": True, "groundFit": "Conform"}})
    if gate:
        d["building"]["gate"] = True
    else:
        d["pathCost"] = 80
        d["building"]["dragShape"] = "Outline"
        d["visual"].update({"link": {"thickness": 0.12}, "ownMesh": True})
    d["notes"] = "The game's fence gate." if gate else "The game's fence."
    d["ours"] = ["visual", "designationCategory", "costs: steel for the whole kit"]


def upper(d, name, e):
    plain(d)
    d.update({"passability": "Standable", "fillPercent": 0, "costs": {"Steel": 4},
              "stats": {"workToBuild": 216.0, "flammability": 0.4 if e["mat"] == "timber" else 0.0},
              "building": {"upperFloor": True, "floorStyle": True, "dragShape": "Filled", "solid": False, "spansOpen": True},
              "power": {"wiring": True}})
    d["notes"] = "The game's upper floor (4 stuff, 216 s); lamps on it and under it get their power through it."
    d["ours"] = ["visual", "designationCategory", "costs: steel for the whole kit", "power.wiring"]


def cooler(d, name, e, things):
    plain(d)
    base = things["Cooler"]
    d.update({"passability": "Impassable", "fillPercent": 1.0, "costs": base["costs"],
              "stats": {"flammability": 0.5, "maxHitPoints": 300, "workToBuild": 1728.0},
              "constructionSkillPrerequisite": 5, "researchPrerequisite": "AirConditioning",
              "building": {"holdsRoof": True}, "power": {"consumption": 200, "wiring": True},
              # Its front is the outside: it cools the room behind it.
              "heatPusher": dict(base["heatPusher"], exhaustFront=True)})
    d["visual"].update({"link": {"thickness": 0.25}, "ownMesh": True, "surface": "roof_metal"})
    d["notes"] = "RimWorld's cooler in a wall of the kit, indoor and outdoor unit in one."
    d["ours"] = ["visual", "designationCategory", "heatPusher.exhaustFront", "stats.maxHitPoints: it is the wall too"]


def fitting(d, name, e):
    d.setdefault("building", {}).update({"pitchedRoofOf": "FT_Roof", "replaces": "FT_Roof", "solid": False})
    d.update({"passability": "Standable", "fillPercent": 0.0})
    if name == "FT_RF_Solar":
        # An eighth of a solar generator: 212 of its 1700 W, and an eighth of its price rounded up.
        d["costs"] = {"Steel": 15, "ComponentIndustrial": 1}
        d["stats"] = {"maxHitPoints": 60, "workToBuild": 1170.0, "flammability": 0.2}
        d["power"] = {"output": 212, "scalesWithSun": True}
        d["researchPrerequisite"] = "SolarPanel"
        d["constructionSkillPrerequisite"] = 6
    else:
        d["visual"]["roofUpright"] = True
    d["notes"] = "Stands on a pitched roof and is a tile of it (building.pitchedRoofOf)."
    d["ours"] = ["visual", "designationCategory", "costs", "stats", "building.pitchedRoofOf"]


def hydro(d, name, e, things):
    base = things["HydroponicsBasin"]
    d["parent"] = "HydroponicsBasin"
    for k in ("costs", "stats", "passability", "fillPercent", "building"):
        d.pop(k, None)
    d["power"] = {"consumption": 4 * base["power"]["consumption"]}
    d["notes"] = "RimWorld's hydroponics basin at its own size, 1 by 4: the same price, four plants, 280 W."
    d["ours"] = ["visual", "designationCategory", "size", "power"]


def tank(d, name, e, things):
    base = things["FuelTank"]
    for k in ("costs", "stats", "passability", "fillPercent", "building"):
        d.pop(k, None)
    d["parent"] = "FuelTank"
    d["costs"] = {"Steel": 120, "ComponentIndustrial": 1}
    d["stats"] = {"maxHitPoints": 290, "workToBuild": 3120, "flammability": 0.5}
    d["fuel"] = dict(base["fuel"], capacity=1200)
    d["oil"] = dict(base["oil"], ports=[{"fluid": "Fuel", "at": [1, 0], "side": "S"}, {"fluid": "Fuel", "at": [1, 2], "side": "N"}],
                    blast=dict(base["oil"]["blast"], radius=6.6))
    d["notes"] = "The game's fuel tank at 12 of its 25 cells: price, hit points and fuel in that share."
    d["ours"] = ["visual", "designationCategory", "size", "costs", "stats", "fuel", "oil"]


def searchlight(d, name, e, things):
    for k in ("costs", "stats", "passability", "fillPercent", "building", "power"):
        d.pop(k, None)
    d["parent"] = "FloodLight"
    d["glower"] = {"radius": 17.45, "lift": 1.3, "color": [0.95, 0.95, 0.9]}
    d["notes"] = "The game's flood light; our look and sounds."
    d["ours"] = ["visual", "designationCategory", "glower.lift"]


EXTRA = {"FT_P_HydroRack": hydro, "FT_P_FuelTank": tank, "FT_P_Searchlight": searchlight}
LAMP_LIFT = {"FT_P_CeilingLight": 2.2, "FT_P_WallLight": 2.05, "FT_P_StandingLamp": 1.4}


def parts_of(name, e, entry):
    """The parts that stay apart from the model, by the names in the file."""
    if not entry:
        return e.get("parts", [])
    names = [p["name"][len(name) + 1:] for p in entry.get("parts") or [] if isinstance(p, dict) and p.get("name", "").startswith(name + "_")]
    turning = ROTORS.get(name, ("",))[0]
    return [p for p in names if p in ("Leaf", "Glass") or p == turning]


def pivot_of(name, part, entry):
    for p in (entry or {}).get("parts") or []:
        if isinstance(p, dict) and p.get("name") == f"{name}_{part}":
            x, y, z = p.get("pivot") or (0, 0, 0)
            ax, ay, az = p.get("axis") or (0, 0, 1)
            return [round(x, 3) + 0.0, round(-y, 3) + 0.0, round(z, 3) + 0.0], [ax, -ay + 0.0, az]
    return [0, 0, 0], [0, 0, 1]


def apply(d, name, e, entry, things):
    kind, base, v = e["kind"], e["base"], d["visual"]
    d["description"] = TEXT.get(name) or d["description"]
    if kind == "wall" and base == "Wall":
        wall(d, name, e)
    elif name == "FT_W_Cooler":
        cooler(d, name, e, things)
    elif kind == "door" and (name in GATES or base == "FenceGate"):
        fence(d, name, e, True)
    elif kind == "door":
        door(d, name, e)
    elif kind == "fence":
        fence(d, name, e, False)
    elif kind == "upper":
        upper(d, name, e)
    elif kind == "roofFitting":
        fitting(d, name, e)
    elif name in EXTRA:
        EXTRA[name](d, name, e, things)
    if name in STAYS_WHOLE:
        v["staysWhole"] = True
    b = d.setdefault("building", {})
    if "production" in d.get("power", {}):
        d["power"]["output"] = d["power"].pop("production")
    if base in ("FT_Steps", "FT_Ramp"):
        b["groundFit"] = "Conform"          # they stand on the slope up to the plinth
        v["upright"] = True
        b["solid"] = False
    b.setdefault("groundFit", "Level")
    v["turnEastWest"] = True                # every front faces where the game says, east and west too
    if "slots" not in b.get("storeShows", {"slots": 1}):
        del b["storeShows"]
    if e.get("ceiling") or e.get("wall"):
        b["solid"] = False
        if d["parent"] == "BuildingBase":
            d.update({"passability": "Standable", "fillPercent": 0.0})
    if name in LAMP_LIFT:
        d["glower"] = {"lift": LAMP_LIFT[name]}
    # A game def's own moving parts and rotor are not this model's.
    if base in things and any("moving" in (t.get("visual") or {}) for t in chain(things, d["parent"])):
        v.update(MOVES)
    if entry and kind == "door" and "doorLeaf" in v:
        at, _ = pivot_of(name, "Leaf", entry)
        if v["doorLeaf"].get("motion") == "hinge":
            v["doorLeaf"].update({"hingeX": at[0], "hingeY": at[1]})
    if entry and name in ROTORS:
        part, rpm = ROTORS[name]
        at, axis = pivot_of(name, part, entry)
        v["rotor"] = {"mesh": PART.format(p=name, part=f"{name}_{part}"), "at": at, "axis": axis, "rpm": rpm}


def chain(things, name):
    while name in things:
        yield things[name]
        name = things[name].get("parent")


ON_FLAT = {"FT_RF_Solar", "FT_RF_Antenna"}
FLAT = "_Flat"      # a roof fitting on a flat roof: the same model standing on the ceiling


def flat_fittings(defs):
    out = []
    for d in defs:
        b = d.get("building", {})
        if d["defName"] in ON_FLAT:
            f = dict(d, defName=d["defName"] + FLAT, building={k: v for k, v in b.items() if k not in ("pitchedRoofOf", "replaces")})
            f["visual"] = {k: v for k, v in d["visual"].items() if k != "roofUpright"}
            f["notes"] = f"{d['defName']} for a flat roof."
            f["ours"] = [o for o in d["ours"] if o != "building.pitchedRoofOf"]
            out.append(f)
    return out
