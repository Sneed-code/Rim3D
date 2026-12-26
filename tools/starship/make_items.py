#!/usr/bin/env python3
"""Writes the starship's content (docs/design/starship.md): its parts, dock, recipes, craft, rules and the dock blueprint.
Everything here is ours unless a line says otherwise: RimWorld's ship is built tile by tile and doesn't fly by hand.

    python3 tools/starship/make_items.py
"""
import json
import os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data")
SOURCE = "ours (sneed 2026-12-23: one pre-made ship to fly; docs/design/starship.md)"
GEN = "/Game/Rim3D/Generated/Starship/Meshes/{0}.{0}"                                    # the art step starship-art makes them
MODEL = {"StarHullPlate": "SS_ItemPlate", "StarHeatTile": "SS_ItemTile", "StarTurbopump": "SS_ItemPump", "StarFuelRod": "SS_ItemRod", "ThresholdCoil": "SS_ItemCoil",
         "StarChart": "SS_ItemChart", "CryoFluid": "SS_ItemCryo", "StarshipDockSlab": "SS_Slab", "StarshipCrane": "SS_Crane", "Starship_Colony": "SS_ShipFar"}

# name, label, stack, silver, kilograms, box size, colour, what it is
ITEMS = [
    ("StarHullPlate", "hull plate", 25, 180, 24, (.9, .6, .06), (.40, .42, .38), "Layered steel and plasteel, rolled and hardened. The starship's skin."),
    ("StarHeatTile", "heat shield tile", 50, 30, 3, (.3, .3, .08), (.16, .15, .15), "Fired stone foam that takes the heat of coming down from orbit."),
    ("StarTurbopump", "engine turbopump", 5, 1500, 60, (.6, .5, .5), (.45, .35, .28), "Feeds a ship's engine its fuel under a pressure that would tear a common pump apart."),
    ("StarFuelRod", "reactor fuel rod", 10, 420, 18, (.9, .1, .1), (.38, .42, .36), "Enriched uranium in a plasteel jacket, for a starship's reactor."),
    ("ThresholdCoil", "Threshold coil", 3, 2600, 80, (.8, .8, .25), (.12, .10, .16), "Voidstone wound with gold. Rings of them make a Threshold drive, which steps a ship from one star to the next."),
    ("StarChart", "old star chart", 1, 1800, .5, (.18, .14, .04), (.55, .47, .30), "Ways between the stars, measured by people long dead. Nobody on this world can draw one: they lie in old ruins and wrecks."),
    ("CryoFluid", "cryo fluid", 25, 45, 1, (.12, .12, .28), (.45, .68, .75), "Keeps sleepers whole through the years between stars."),
]


def item(name, label, stack, value, mass, size, colour, text):
    return {"defName": name, "parent": "ItemBase", "label": label, "description": text, "stackLimit": stack,
            "visual": {"mesh": GEN.format(MODEL[name]), "pieces": min(stack, 4), "layer": size[2], "parts": [{"shape": "box", "size": list(size), "color": list(colour)}]},
            "stats": {"maxHitPoints": 100, "marketValue": value, "mass": mass, "flammability": 0}, "source": SOURCE, "ours": ["everything"]}


def steel_box(size, colour=(.32, .33, .32)):
    return [{"shape": "box", "size": list(size), "color": list(colour)}]


DOCK_SOUND = {"build": "SP_Build_Concrete", "hit": "SP_Hit_Concrete", "break": "SP_Break_Concrete", "debris": "SP_Debris_Concrete", "step": "SP_Step_Pad"}
SPHERES = [(28, 0, 6, 4), (20, 0, 7, 5), (12, 0, 7, 5.5), (4, 0, 7, 6), (-4, 0, 7, 6), (-12, 0, 7, 6), (-20, 0, 7, 6), (-28, 0, 7, 5), (-8, 10, 7, 3.2), (-16, 10, 7, 3.4), (-24, 10, 7, 3.2),
           (-8, -10, 7, 3.2), (-16, -10, 7, 3.4), (-24, -10, 7, 3.2), (16, 8, 6, 2.5), (16, -8, 6, 2.5)]

THINGS = [item(*row) for row in ITEMS] + [
    {"defName": "StarshipDockSlab", "parent": "BuildingBase", "label": "starship dock slab", "description": "Reinforced concrete, thick enough for a starship's legs. A dock is 9 x 4 of them, joined.", "size": [8, 8],
     "visual": {"mesh": GEN.format(MODEL["StarshipDockSlab"]), "sound": DOCK_SOUND, "parts": steel_box((0, 0, .06), (.34, .33, .31))}, "passability": "Standable", "fillPercent": 0.0,
     "costs": {"Steel": 128}, "stats": {"maxHitPoints": 4000, "workToBuild": 9216.0, "flammability": 0.0}, "building": {"solid": False, "groundFit": "Level", "landingPad": True},
     "ours": ["stats.maxHitPoints", "building.landingPad"], "notes": "RimWorld's concrete floor, twice as thick: 2 steel and 144 work a cell.", "source": SOURCE, "designationCategory": "Ship", "researchPrerequisite": "StarflightBasics"},
    {"defName": "StarshipCrane", "parent": "BuildingBase", "label": "dock crane", "constructionSkillPrerequisite": 8, "description": "The crane and foreman's desk of a starship dock. Its bills raise the ship section by section, fill its tanks and mend its hull.", "size": [5, 3],
     "visual": {"mesh": GEN.format(MODEL["StarshipCrane"]), "sound": {"build": "SP_Build_Steel", "hit": "SP_Hit_SteelPanel", "break": "SP_Break_Prop", "debris": "SP_Debris_Steel", "work": "SP_Fab_Work"}, "parts": steel_box((0, 0, 2.4), (.45, .33, .14))},
     "passability": "Impassable", "fillPercent": 1.0, "costs": {"Steel": 600, "Plasteel": 80, "ComponentIndustrial": 20, "ComponentSpacer": 2}, "stats": {"maxHitPoints": 1200, "workToBuild": 43200.0, "flammability": 0.0},
     "interactionCell": True, "workGiver": "DoBillsSmithy", "power": {"consumption": 900}, "starPort": {"bench": True, "reach": 12}, "ours": ["everything"], "source": SOURCE, "designationCategory": "Ship", "researchPrerequisite": "StarflightBasics"},
    {"defName": "Starship_Colony", "label": "starship", "description": "Seventy metres of plate, patches and engine. It carries twenty, shoots back, flies anywhere on this world and up to orbit, and its Threshold drive can leave for another star.",
     "visual": {"mesh": GEN.format(MODEL["Starship_Colony"]), "sound": {"loop": "IS_Engine_Loop"}}, "stats": {"mass": 1400000},
     "aircraft": {"rideable": True, "tough": True, "passengers": 19, "maxHp": 40000, "armor": 0.7, "hoverSpeed": 16, "cruiseSpeed": 60, "maxSpeed": 70, "boostSpeed": 110, "accel": 3.5, "climbRate": 9,
                  "tiltRate": 0.12, "turnRate": 14, "maxBank": 18, "spoolSeconds": 9, "spoolDownSeconds": 8, "gearSeconds": 5, "liftHeight": 14, "gearUpHeight": 8, "cruiseHeight": 90, "attackHeight": 60, "minClearance": 6,
                  "maxHeight": 600, "clearRadius": 16, "orbitRadius": 120, "sensorRange": 0, "landSpeed": 2.6, "landLength": 70, "landWidth": 28, "hitSpheres": [float(x) for s in SPHERES for x in s],
                  "seat": [25.5, 0.9, 7.6], "mountAt": [-36, 0], "mountReach": 9, "boardReach": 45, "wreckSeconds": 0},
     "ours": ["everything: RimWorld's ship doesn't fly by hand"], "source": SOURCE, "note": "Model tools/starship/hull.py. Guns: data/defs/Ships/Starship.json. Built at a StarshipCrane, never bought."},
]


def part(name, label, bench, research, work, skill, needs, makes, text):
    return {"defName": name, "parent": "SmithRecipeBase", "label": label, "description": text, "recipeUsers": bench, "researchPrerequisite": research, "workAmount": float(work), "workSkillXp": round(work * .07),
            "minSkill": skill, "ingredients": [{"items": [i] if isinstance(i, str) else i, "count": n} for i, n in needs], "products": makes, "ours": ["the whole recipe (starship.md)"]}


BLOCKS = ["BlocksGranite", "BlocksLimestone", "BlocksSandstone", "BlocksSlate", "BlocksMarble"]
PARTS = [
    part("MakeStarHullPlate", "roll hull plates", ["ElectricSmelter"], "StarflightBasics", 7200, 6, [("Steel", 100), ("Plasteel", 20)], {"StarHullPlate": 2}, "Rolls steel and plasteel into two starship hull plates."),
    part("MakeStarHeatTile", "fire heat shield tiles", ["ElectricSmelter"], "StarflightBasics", 4320, 4, [(BLOCKS, 30), ("Chemfuel", 10)], {"StarHeatTile": 6}, "Foams stone and fires it into six heat shield tiles."),
    part("MakeStarTurbopump", "build engine turbopump", ["FabricationBench"], "ShipDrive", 28800, 10, [("Plasteel", 60), ("Gold", 25), ("ComponentSpacer", 3), ("ComponentIndustrial", 6)], {"StarTurbopump": 1}, "Turns and balances an engine's turbopump."),
    part("MakeStarFuelRod", "make reactor fuel rods", ["FabricationBench"], "StarshipReactor", 17280, 12, [("Uranium", 60), ("Plasteel", 15), ("ComponentIndustrial", 1)], {"StarFuelRod": 2}, "Enriches uranium and seals it into two fuel rods. Work for a master."),
    part("MakeThresholdCoil", "wind Threshold coil", ["FabricationBench"], "ThresholdDrive", 43200, 14, [("BlocksVoidstone", 40), ("Gold", 60), ("Uranium", 20), ("ComponentSpacer", 4)], {"ThresholdCoil": 1}, "Cuts voidstone and winds it with gold into one coil of a Threshold drive."),
    part("MakeCryoFluid", "make cryo fluid", ["DrugLab"], "ShipCryptosleep", 5760, 6, [("Neutroamine", 10), ("Chemfuel", 15)], {"CryoFluid": 5}, "Refines neutroamine and chemfuel into five bottles of cryo fluid."),
]
PARTS[-1]["parent"] = "DrugRecipeBase"

# section, label, times its recipe is done, sections first, raid it draws, research, work and skill of one time, what one time takes
SECTIONS = [
    ("frame", "keel and frame", 20, [], .6, "StarflightBasics", 14400, 6, [("Steel", 225), ("Plasteel", 20), ("ComponentIndustrial", 2)]),
    ("reactor", "reactor", 4, ["frame"], .8, "StarshipReactor", 36000, 12, [("StarFuelRod", 4), ("Steel", 150), ("Plasteel", 75), ("ComponentSpacer", 3)]),
    ("engines", "engines", 6, ["frame"], .8, "ShipDrive", 28800, 10, [("StarTurbopump", 1), ("Steel", 150), ("Plasteel", 50), ("StarHeatTile", 10)]),
    ("plating", "hull plating and guns", 30, ["frame", "reactor", "engines"], 1.0, "StarflightBasics", 14400, 8, [("StarHullPlate", 6), ("StarHeatTile", 8), ("ComponentIndustrial", 2)]),
    ("inside", "decks and cryo bay", 10, ["plating"], .8, "ShipCryptosleep", 21600, 8, [("CryoFluid", 10), ("Steel", 150), ("Synthread", 10), ("ComponentIndustrial", 4), ("ComponentSpacer", 1)]),
    ("computer", "bridge and ship's mind", 1, ["plating"], 1.2, "SleeperPersuasion", 57600, 12, [("SleeperShard", 1), ("StarChart", 3), ("Gold", 70), ("ComponentSpacer", 6)]),
    ("drive", "Threshold drive", 3, ["plating"], 1.4, "ThresholdDrive", 57600, 14, [("ThresholdCoil", 3), ("Plasteel", 75), ("ComponentSpacer", 3)]),
]
RECIPES = PARTS + [
    {**part("Starship_" + s.capitalize(), "starship: " + label, ["StarshipCrane"], research, work, skill, needs, {}, f"One part in {units} of the starship's {label}."), "starshipSection": s, "doneSound": "SP_Fab_Done"}
    for s, label, units, _, _, research, work, skill, needs in SECTIONS] + [
    {**part("Starship_Fuel", "fuel the starship", ["StarshipCrane"], "StarflightBasics", 1440, 0, [("Chemfuel", 300)], {}, "Pumps 300 chemfuel into the starship on the dock."), "starshipFuel": 300, "doneSound": "SP_Fab_Done"},
    {**part("Starship_Mend", "mend the starship's hull", ["StarshipCrane"], "StarflightBasics", 7200, 6, [("StarHullPlate", 2), ("ComponentIndustrial", 1)], {}, "Mends a tenth of the starship's hull on the dock."), "starshipMend": 0.1, "doneSound": "SP_Repair"},
]

RULES = {"defName": "StarshipRules", "craft": "Starship_Colony", "battery": "Starship", "dockLong": 72, "dockShort": 30,
         "sections": [{"name": s, "label": label, "units": units, "needs": first, "attack": attack} for s, label, units, first, attack, *_ in SECTIONS],
         "lastSiegeHours": 12, "lastSiegeFactor": 2.0, "fuelMax": 3000, "fuelPerSecond": 1.0, "fuelPerTile": 5, "fuelOrbit": 900, "fuelLanding": 200, "fuelTakeOff": 50, "grounded": 0.25, "limp": 0.1,
         "patchPerHour": 0.02, "gunRange": 220, "blindRange": 0.5, "refitHours": 12, "refitHealth": 0.25, "ours": ["everything here; the 15 days of warm-up and its raids are RimWorld's, in ShipRules"], "source": SOURCE,
         "note": "Written by tools/starship/make_items.py. Fuel is chemfuel: fuelPerSecond in the air (a real second at 1x), fuelPerTile across the world, fuelOrbit up and fuelLanding down again."}

RESEARCH = {"defName": "ThresholdDrive", "label": "Threshold drive", "description": "How voidstone, wound with gold and driven hard enough, lets a ship step from one star to the next.", "techLevel": "Spacer", "baseCost": 6000,
            "prerequisites": ["ShipDrive", "StarshipReactor"], "benchTier": 2, "unlocks": {"Recipes": ["MakeThresholdCoil", "Starship_Drive"]}, "source": SOURCE, "ours": ["everything: RimWorld names its interstellar drive but never lets you build one"]}


def lines(rows):
    return "[\n" + ",\n".join("  " + json.dumps(r) for r in rows) + "\n]\n"


def write(path, text):
    with open(os.path.join(ROOT, path), "w", newline="\n", encoding="utf8") as f:
        f.write(text)


def main():
    write("defs/Things/Starship.json", lines(THINGS))
    write("defs/Recipes/Starship.json", lines(RECIPES))
    write("defs/Rules/StarshipRules.json", lines([RULES]))
    write("defs/Research/Starship.json", lines([RESEARCH]))
    slabs = [{"def": "StarshipDockSlab", "x": x * 8, "y": 4 + y * 8} for x in range(9) for y in range(4)]
    write("blueprints/StarshipDock.json", json.dumps({"format": "rim3d-blueprint", "version": 2, "name": "Starship dock", "sizeX": 72, "sizeY": 36, "research": "StarflightBasics",
                                                      "parts": [{"def": "StarshipCrane", "x": 33, "y": 0}] + slabs}) + "\n")
    total = {}
    for s, _, units, _, _, _, _, _, needs in SECTIONS:
        for i, n in needs:
            total[i] = total.get(i, 0) + n * units
    print(total)


if __name__ == "__main__":
    main()
