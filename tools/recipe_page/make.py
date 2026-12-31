#!/usr/bin/env python3
"""Makes the "all recipes and tech tree" page from the game's own data.

    python3 tools/recipe_page/make.py --pack origin/claude/project-thread-mks6fz-frontier --game origin/main --out OUT

--pack is the newest commit with all waiting content, --game the one sneed plays: whatever the first has and the second
lacks is marked "not in your game yet". Both are read by the game's own loader (dump_defs.cpp), so parents, tuning and
the plastic rule are applied as in the game. OUT gets index.html (page.html), three JSON files and icons.webp; publish
them together. Needs g++ and Pillow. docs: tools/recipe_page/README.md
"""
import argparse
import importlib.util
import json
import math
import re
import statistics
import subprocess
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SIM = "game/Plugins/ColonySim/Source/ColonySim"
JSON_LIB = "game/Plugins/ColonySim/ThirdParty/nlohmann"


# ---------------------------------------------------------------- reading

class Data:
    """All defs of one commit, as the game loads them."""

    def __init__(self, ref, folder):
        folder.mkdir(parents=True)
        self.root = folder
        self.commit = git("rev-parse", "--short", ref).strip()
        tar = subprocess.run(["git", "archive", ref, "data", "tools/check_sources.py", "assets/ui/icons", SIM, JSON_LIB],
                             cwd=REPO, stdout=subprocess.PIPE, check=True).stdout
        subprocess.run(["tar", "x", "-C", str(folder)], input=tar, check=True)
        subprocess.run(["g++", "-std=c++20", "-O1", f"-I{folder / SIM / 'Public'}", f"-I{(folder / JSON_LIB).parent}",
                        "-o", str(folder / "dump"), str(HERE / "dump_defs.cpp"), str(folder / SIM / "Private/Defs.cpp")], check=True)
        text = subprocess.run([str(folder / "dump"), str(folder / "data")], stdout=subprocess.PIPE, check=True, text=True).stdout
        self.kinds = defaultdict(dict)
        for line in text.splitlines():
            entry = json.loads(line)
            self.kinds[entry["kind"]][entry["def"]["defName"]] = entry["def"]
        # What waits for a part of the game that isn't built is hidden in the game, so it stands only in the list of those.
        self.aside = [(kind, d) for kind in ("Research", "Things", "Recipes") for d in self.kinds[kind].values() if d.get("shelved")]
        for kind, d in self.aside:
            del self.kinds[kind][d["defName"]]
        self.things = self.kinds["Things"]
        self.recipes = self.kinds["Recipes"]
        self.research = self.kinds["Research"]
        self.floors = self.kinds["Terrain"]
        self.tuning = {name: d["value"] for name, d in self.kinds["tuning"].items()}
        spec = importlib.util.spec_from_file_location("sources_" + folder.name, folder / "tools/check_sources.py")
        self.sources = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.sources)

    def rule(self, name):
        return self.kinds["Rules"][name]


def git(*args):
    return subprocess.run(["git", *args], cwd=REPO, stdout=subprocess.PIPE, check=True, text=True).stdout


def listed(value):
    return [] if value in (None, "") else [value] if isinstance(value, str) else list(value)


def num(value):
    value = round(float(value), 2)
    return int(value) if value == int(value) else value


def cap(text):
    return text[:1].upper() + text[1:] if text else text


# ---------------------------------------------------------------- items

ITEM_GROUPS = ["Metals and minerals", "Stone", "Wood, cloth and leather", "Fuel and chemicals", "Parts and components", "Raw food", "Fish",
               "Meals and feed", "Medicine", "Drugs and drinks", "Weapons", "Ammunition and explosives", "Armour and clothes",
               "Body parts", "Machine cores and bodies", "Other"]


def item_group(name, thing):
    cats = set(thing.get("thingCategories") or [])
    stuff = set((thing.get("stuffProps") or {}).get("categories") or [])
    if thing.get("fish"):
        return "Fish"
    if name.startswith(("Gun_", "Melee_", "Mineaxe_", "WeaponPart_")):
        return "Weapons"
    if name.startswith(("Ammo_", "Shell_", "Grenade_", "CruiseMissile")):
        return "Ammunition and explosives"
    if name.startswith(("Apparel_", "Glider_", "Parachute_")):
        return "Armour and clothes"
    if name.startswith(("MechCore", "MechBody", "Subcore")):
        return "Machine cores and bodies"
    if "BodyPartsArtificial" in cats or name.startswith("Organ"):
        return "Body parts"
    if "Medicine" in cats:
        return "Medicine"
    if "Drugs" in cats:
        return "Drugs and drinks"
    if cats & {"Foods", "PreparedFood", "AnimalFeed"} or name.startswith("Meal"):
        return "Meals and feed"
    if cats & {"FoodRaw", "MeatRaw", "PlantFoodRaw", "AnimalProductRaw", "EggsFertilized", "EggsUnfertilized"}:
        return "Raw food"
    if stuff & {"Fabric", "Leathery", "Woody"} or name in ("PlantFibre",):
        return "Wood, cloth and leather"
    if "Stony" in stuff or name.startswith("Chunk"):
        return "Stone"
    if name in ("Chemfuel", "CrudeOil", "Plastic", "Neutroamine", "CryoFluid", "BroodIchor", "InsectJelly", "StarFuelRod"):
        return "Fuel and chemicals"
    if name.startswith(("Component", "Star", "Lift", "Threshold")) or name.endswith("Chip"):
        return "Parts and components"
    if "Metallic" in stuff or thing.get("deep") or name in ("Glass", "Composite", "Obsidian", "Loftiron", "Copper"):
        return "Metals and minerals"
    if cats & {"PlantMatter"}:
        return "Drugs and drinks"
    return "Other"


LOOT = [("RaiderPack", "carried by raiders"), ("Site", "in old bunkers, labs and wrecks"), ("Temple", "in the great temple"),
        ("RuinStash", "stashes in ruins"), ("AncientDanger", "sealed rooms in ruins"), ("SupplyCache", "supply caches"), ("CargoPod", "crashed cargo pods")]


def item_sources(data):
    """What gives each item: name -> list of [kind, text, id of a recipe or thing or ""]."""
    out = defaultdict(list)

    def add(item, kind, text, ref=""):
        entry = [kind, text, ref]
        if item in data.things and entry not in out[item]:
            out[item].append(entry)

    pace = data.tuning["pace.life"]
    for name, thing in data.things.items():
        label = thing.get("label", name)
        ore = thing.get("mineable") or {}
        if ore.get("dropDef"):
            where = ""
            if name == "Ore_Loftiron":
                where = ", only in the floating rocks"
            elif name == "Ore_Obsidian":
                where = ", only on the volcano"
            elif ore.get("isOre") and not ore.get("commonality"):
                where = ", only lumps the long-range scanner finds"
            chance = ore.get("dropChance", 1)
            amount = f"{ore.get('dropCount', 1)} a block" if chance >= 1 else f"1 in {round(1 / chance)} blocks"
            add(ore["dropDef"], "Mine", f"{label}: {amount}{where}")
        if thing.get("deep"):
            add(name, "Drill", f"deep drill: {thing['deep'].get('portion')} each time")
        plant = thing.get("plant") or {}
        if plant.get("harvestedThingDef"):
            if plant.get("isCrop") or plant.get("sowable"):
                days = plant.get("growDays", 0) * 24 / 13 / pace
                skill = f", Plants {plant['sowMinSkill']}" if plant.get("sowMinSkill") else ""
                add(plant["harvestedThingDef"], "Grow", f"{label}: {num(plant.get('harvestYield', 0))} each, ripe in about {days:.1f} days{skill}")
            else:
                add(plant["harvestedThingDef"], "Gather", f"wild {label}: {num(plant.get('harvestYield', 0))} each")
        race = thing.get("race") or {}
        if race.get("core"):
            add(race["core"], "Salvage", f"dead {label}")
        if race.get("drops"):
            add(race["drops"], "Salvage", f"dead {label}")
        if race.get("meatDef"):
            add(race["meatDef"], "Butcher", f"{label}: {num(race.get('meatAmount', 0))}")
        if race.get("leatherDef") and race.get("leatherAmount"):
            add(race["leatherDef"], "Butcher", f"{label}: {num(race['leatherAmount'])}")
        for key in ("milk", "wool"):
            if (race.get(key) or {}).get("thing"):
                add(race[key]["thing"], "Animals", f"{label}: {race[key].get('amount')} every {race[key].get('intervalDays')} days")
        for key in ("unfertilizedThing", "fertilizedThing"):
            if (race.get("eggs") or {}).get(key):
                add(race["eggs"][key], "Animals", f"{label} lays {'fertilized ' if key[0] == 'f' else ''}eggs")
        if thing.get("fish"):
            add(name, "Fish", " and ".join(thing["fish"].get("water", [])) + " water")
        makes = (thing.get("oil") or {}).get("makes") or {}
        if thing.get("oil", {}).get("role") == "PumpJack":
            add("CrudeOil", "Machine", f"{label} on a tar patch: {thing['oil']['perDay']} a day")
        for item, key in (("Chemfuel", "chemfuel"), ("Plastic", "plastic")):
            if makes.get(key):
                add(item, "Machine", f"{label}: {makes[key]} for each crude oil")
        building = thing.get("building") or {}
        if building.get("mealDef") and thing.get("designationCategory") in menu_categories(data):
            add(building["mealDef"], "Machine", label)
        facility = thing.get("facility") or {}
        if facility.get("makes") and thing.get("designationCategory") in menu_categories(data):
            add(facility["makes"], "Machine", label, "B:" + name)
        for cycle in facility.get("cycles") or {}:
            if cycle in data.things and thing.get("designationCategory") in menu_categories(data):
                add(cycle, "Machine", label, "B:" + name)
    for name, gene in data.kinds["Genes"].items():
        if (gene.get("eggs") or {}).get("thing"):
            add(gene["eggs"]["thing"], "Animals", "laid by women of that people")
    add("InsectJelly", "Gather", "insect hives make it")
    for wreck in ("ShipChunk",):
        for item in (data.things.get(wreck) or {}).get("costs") or {}:
            add(item, "Salvage", "take apart ship chunks")
    for name, recipe in data.recipes.items():
        for item in recipe.get("products") or {}:
            add(item, "Make", recipe.get("label", name), "R:" + name)
    for item in ("OrganKidney", "OrganLung", "OrganStomach", "OrganEye", "OrganEar"):
        add(item, "Surgery", "harvest an organ")
    for trader in data.kinds["TraderKinds"].values():
        for line in trader.get("stock", []):
            low, high = (line.get("count") or [1, 1])[0], (line.get("count") or [1, 1])[-1]
            if high >= 1:
                rare = " (not always)" if low < 1 else ""
                add(line.get("thing"), "Buy", f"{trader.get('label')}{rare}")
    for name, table in data.kinds["LootTables"].items():
        text = next((words for prefix, words in LOOT if name.startswith(prefix)), None)
        if text:
            for line in table.get("items", []) + (table.get("stacks") or {}).get("from", []):
                add(line.get("thing"), "Find", text)
    for quest in data.kinds["Quests"].values():
        for line in quest.get("rewards", []) + quest.get("prizes", []):
            add(line.get("thing"), "Quest", quest.get("label"))
    for incident in data.kinds["Incidents"].values():
        for line in incident.get("contents", []):
            add(line.get("thing"), "Find", f"event: {incident.get('label')}")
        for item in listed(incident.get("leaves")):
            add(item, "Find", f"event: {incident.get('label')}")
    menu_starts = [s for s in data.kinds["Scenarios"].values() if s.get("menu")]
    for start in menu_starts:
        for key in ("startingThings", "nearbyThings", "scatteredThings", "colonistApparel"):
            for line in start.get(key) or []:
                add(line.get("thing"), "Start", f"you start with {line.get('count', 1)}" if key != "colonistApparel" else "you start in it")
    for item in data.rule("FishingRules").get("rare", []) if "FishingRules" in data.kinds["Rules"] else []:
        add(item["item"], "Fish", "now and then on the hook")
    carriers = defaultdict(set)
    for kind in data.kinds["PawnKinds"].values():
        for item in listed(kind.get("weapons")) + [a.get("thing") for a in kind.get("apparel", [])]:
            carriers[item].add(kind.get("label", ""))
    for item, who in carriers.items():
        who = sorted(w for w in who if w)
        if who:
            add(item, "Loot", "worn or carried by " + ", ".join(who[:3]) + (f" and {len(who) - 3} more" if len(who) > 3 else ""))
    order = ["Start", "Mine", "Drill", "Gather", "Grow", "Animals", "Butcher", "Fish", "Make", "Machine", "Salvage", "Surgery", "Buy", "Loot", "Find", "Quest"]
    for item in out:
        out[item].sort(key=lambda e: order.index(e[0]))
    return out


def menu_categories(data):
    return data.rule("ConstructionRules")["architectCategories"]


# ---------------------------------------------------------------- everything that can be made

CATEGORY_WORDS = {"FoodRaw": "raw food", "MeatRaw": "meat", "AnimalProductRaw": "eggs or milk", "PlantFoodRaw": "vegetables, fruit or grain",
                  "Corpses": "body", "Weapons": "weapon", "Apparel": "piece of clothing", "Metallic": "metal", "Woody": "wood", "Stony": "stone blocks",
                  "Fabric": "cloth", "Leathery": "leather", "Composite": "composite", "Stone": "stone chunk", "StoneChunks": "stone chunk"}


def any_of(names):
    words = [CATEGORY_WORDS.get(n, n) for n in names]
    return "any " + (" or ".join([", ".join(words[:-1]), words[-1]]) if len(words) > 1 else words[0])


def ingredient(line):
    """[count, [item ids], words, by nutrition]"""
    amount = line.get("nutrition", line.get("count", 1))
    return [num(amount), line.get("items") or [], "" if line.get("items") else any_of(line.get("categories") or line.get("stuffCategories") or []),
            1 if "nutrition" in line else 0]


def costs_of(entry):
    out = [[num(n), [item], "", 0] for item, n in (entry.get("costs") or {}).items()]
    if entry.get("costStuffCount"):
        only = (entry.get("building") or {}).get("stuffOnly") or []
        out.insert(0, [num(entry["costStuffCount"]), only, "" if only else any_of(entry.get("stuffCategories") or ["material"]), 0])
    return out


MAKE_GROUPS = ["Weapons", "Armour and clothes", "Ammunition and explosives", "Parts and materials", "Food", "Medicine and drugs", "Body parts",
               "Vehicles, boats and aircraft", "Robots and mechs", "Starship", "Operations", "Break down or burn", "Other"]


def recipe_group(name, recipe, items):
    benches = recipe.get("recipeUsers") or []
    if recipe.get("surgery"):
        return "Operations"
    if recipe.get("starshipSection") or recipe.get("starshipFuel") or recipe.get("starshipMend"):
        return "Starship"
    if recipe.get("mech") or "RoboticsFacility" in benches:
        return "Robots and mechs"
    if recipe.get("aircraft") or recipe.get("repairAircraft"):
        return "Vehicles, boats and aircraft"
    if not recipe.get("products") or name.startswith(("Smash", "Shred", "Smelt")):
        return "Break down or burn"
    group = items.get(next(iter(recipe["products"])), "Other")
    return {"Meals and feed": "Food", "Raw food": "Food", "Medicine": "Medicine and drugs", "Drugs and drinks": "Medicine and drugs",
            "Machine cores and bodies": "Robots and mechs", "Metals and minerals": "Parts and materials", "Stone": "Parts and materials",
            "Fuel and chemicals": "Parts and materials", "Parts and components": "Parts and materials",
            "Wood, cloth and leather": "Parts and materials"}.get(group, group)


def makes_of(data, items):
    """Every recipe, building, floor, machine cycle and pre-made building."""
    out = {}
    labels = dict(data.rule("ConstructionRules").get("architectLabels") or {})
    labels.update({"Misc": "Miscellaneous", "Joy": "Recreation"})
    menu = menu_categories(data)
    for name, r in data.recipes.items():
        if not r.get("label"):
            continue
        made = r.get("products") or {k: 1 for k in listed(r.get("aircraft")) + listed(r.get("mech"))}
        surgery = r.get("surgery") or {}
        needs = [ingredient(line) for line in r.get("ingredients") or []]
        if surgery.get("ingredient"):
            needs.append([1, [surgery["ingredient"]], "", 0])
        entry = {"id": "R:" + name, "n": cap(r["label"]), "g": recipe_group(name, r, items), "t": "recipe", "out": [[num(n), i] for i, n in made.items()],
                 "in": needs, "at": r.get("recipeUsers") or (["a bed"] if surgery else []), "w": num(r.get("workAmount", 0)),
                 "sk": [r.get("workSkill", ""), r.get("minSkill") or 0], "r": listed(r.get("researchPrerequisite"))}
        if r.get("mech"):
            entry["wait"] = 24 * r.get("growDays", 1)
        out[entry["id"]] = entry
    for name, t in data.things.items():
        category = t.get("designationCategory")
        if t.get("category") == "Building" and category and "workToBuild" in (t.get("stats") or {}) and t.get("label"):
            on_menu = category in menu
            power = t.get("power") or {}
            entry = {"id": "B:" + name, "n": cap(t["label"]), "g": labels.get(category, category) if on_menu else "Pieces of pre-made buildings",
                     "t": "build" if on_menu else "piece", "out": [], "in": costs_of(t), "at": [], "w": num(t["stats"]["workToBuild"]),
                     "sk": ["Construction", t.get("constructionSkillPrerequisite") or 0], "r": listed(t.get("researchPrerequisite")), "size": t.get("size") or [1, 1]}
            if power.get("consumption"):
                entry["p"] = -power["consumption"]
            elif power.get("output"):
                entry["p"] = power["output"]
            if t.get("description"):
                entry["d"] = t["description"]
            out[entry["id"]] = entry
        if t.get("category") != "Building" or category not in menu:
            continue
        for cycle, c in ((t.get("facility") or {}).get("cycles") or {}).items():
            made = cycle if cycle in data.things else (t["facility"].get("makes") if cycle == "scan" else None)
            entry = {"id": f"C:{name}:{cycle}", "n": cap(data.things[made]["label"] if made else c.get("label", cycle)), "g": "Robots and mechs" if made else "Other",
                     "t": "machine", "out": [[1, made]] if made else [], "in": costs_of(c), "at": [name], "w": 0, "wait": c.get("hours", 0),
                     "sk": ["", 0], "r": listed(t.get("researchPrerequisite"))}
            out[entry["id"]] = entry
        oil = t.get("oil") or {}
        if oil.get("role") == "Refinery":
            m = oil["makes"]
            out["C:" + name] = {"id": "C:" + name, "n": "Refine crude oil", "g": "Parts and materials", "t": "machine",
                                "out": [[m["chemfuel"], "Chemfuel"], [m["plastic"], "Plastic"]], "in": [[1, ["CrudeOil"], "", 0]], "at": [name], "w": 0,
                                "wait": 24 / oil["perDay"], "sk": ["", 0], "r": listed(t.get("researchPrerequisite")),
                                "d": f"Up to {oil['perDay']} crude oil a day. Also takes {oil.get('water')} water and gives {m['gas']} gas for each."}
        paste = t.get("building") or {}
        if paste.get("nutritionPerMeal"):
            out["C:" + name] = {"id": "C:" + name, "n": "Dispense nutrient paste", "g": "Food", "t": "machine", "out": [[1, paste["mealDef"]]],
                                "in": [[paste["nutritionPerMeal"], [], any_of(["FoodRaw"]), 1]], "at": [name], "w": 0, "sk": ["", 0], "r": listed(t.get("researchPrerequisite"))}
    for name, f in data.floors.items():
        if f.get("label") and f.get("workToBuild") and (f.get("costs") or f.get("costStuffCount")):
            on_menu = f.get("designationCategory", "Floors") in menu
            entry = {"id": "F:" + name, "n": cap(f["label"]), "g": "Floors" if on_menu else "Pieces of pre-made buildings", "t": "build" if on_menu else "piece",
                     "out": [], "in": costs_of(f), "at": [], "w": num(f["workToBuild"]), "sk": ["Construction", f.get("constructionSkillPrerequisite") or 0],
                     "r": listed(f.get("researchPrerequisite"))}
            out[entry["id"]] = entry
    for path in sorted((data.root / "data/blueprints").glob("*.json")):
        plan = json.loads(path.read_text(encoding="utf-8"))
        total, work, needs, skill, any_stuff = Counter(), 0.0, set(listed(plan.get("research"))), 0, Counter()
        for part in plan.get("parts", []):
            source = data.floors.get(part["def"]) if part.get("floor") else data.things.get(part["def"])
            source = source or data.things.get(part["def"]) or data.floors.get(part["def"]) or {}
            stuff = part.get("stuff") or (source.get("building") or {}).get("defaultStuff")
            for item, n in (source.get("costs") or {}).items():
                total[item] += n
            if source.get("costStuffCount"):
                if stuff:
                    total[stuff] += source["costStuffCount"]
                else:
                    any_stuff[any_of(source.get("stuffCategories") or ["material"])] += source["costStuffCount"]
            factor = ((data.things.get(stuff) or {}).get("stuffProps") or {}).get("statFactors", {}).get("workToBuild", 1) if stuff else 1
            work += ((source.get("stats") or {}).get("workToBuild") or source.get("workToBuild") or 0) * factor
            needs.update(listed(source.get("researchPrerequisite")))
            skill = max(skill, source.get("constructionSkillPrerequisite") or 0)
        out["P:" + path.stem] = {"id": "P:" + path.stem, "n": plan["name"], "g": "Pre-made buildings", "t": "plan", "out": [],
                                 "in": [[num(n), [i], "", 0] for i, n in total.most_common()] + [[num(n), [], words, 0] for words, n in any_stuff.items()],
                                 "at": [], "w": num(work), "sk": ["Construction", skill], "r": sorted(needs), "size": [plan["sizeX"], plan["sizeY"]],
                                 "parts": len(plan["parts"])}
    return out


# ---------------------------------------------------------------- the tree

def ancestors_of(research):
    done = {}

    def walk(name):
        if name not in done:
            done[name] = set()
            for need in needs_of(research[name]):
                done[name] |= {need} | walk(need)
        return done[name]

    for name in research:
        walk(name)
    return done


def needs_of(project):
    return listed(project.get("prerequisites")) + listed(project.get("hiddenPrerequisites"))


def layout(research, above):
    """Column and row of every project. Those joined to nothing go to a block of their own (column -1)."""
    draw = {}
    for name in research:
        needs = needs_of(research[name])
        draw[name] = [n for n in needs if not any(n in above[other] for other in needs if other != n)]
    children = defaultdict(list)
    for name, needs in draw.items():
        for need in needs:
            children[need].append(name)
    alone = [n for n in research if not draw[n] and not children[n]]
    column = {}

    def depth(name):
        if name not in column:
            column[name] = 1 + max((depth(n) for n in draw[name]), default=-1)
        return column[name]

    names = [n for n in research if n not in alone]
    for name in names:
        depth(name)
    for name in names:  # a root with nothing before it stands right before its first child
        if not draw[name]:
            column[name] = max(0, min(column[c] for c in children[name]) - 1)
    columns = defaultdict(list)
    for name in names:
        columns[column[name]].append(name)
    row = {n: i for c in columns.values() for i, n in enumerate(c)}
    joined = {n: draw[n] + children[n] for n in names}

    def settle(members, wish):
        """Rows at least 1 apart, as near to their wishes as that allows."""
        members.sort(key=lambda n: (wish[n], n))
        blocks = []
        for n in members:
            blocks.append([wish[n], 1, [n]])
            while len(blocks) > 1 and blocks[-2][0] + blocks[-2][1] > blocks[-1][0]:
                last, prev = blocks.pop(), blocks.pop()
                size = prev[1] + last[1]
                start = (prev[0] * prev[1] + (last[0] - prev[1]) * last[1]) / size
                blocks.append([start, size, prev[2] + last[2]])
        for start, _, group in blocks:
            for i, n in enumerate(group):
                row[n] = start + i

    order = sorted(columns)
    for turn in range(80):
        for c in order if turn % 2 == 0 else reversed(order):
            side = draw if turn % 2 == 0 else children
            wish = {n: statistics.fmean([row[m] for m in (side[n] if turn < 60 else joined[n]) or joined[n]]) for n in columns[c]}
            settle(columns[c], wish)
    low = min(row.values())
    return {n: (column[n], round(row[n] - low, 3)) for n in names}, draw, alone


# ---------------------------------------------------------------- what looks wrong

NOTE_WORK = re.compile(r"\b(\d[\d,]{2,})\s*(?:ticks|work)\b")


def findings(data, makes, items, sources, above, blocked):
    """Lists of [ref, text]. ref is a make's id, an item's "I:<name>" or a project's "T:<name>"."""
    out = []
    things, research = data.things, data.research

    def section(title, words, rows, level="look"):
        if rows:
            out.append({"title": title, "words": words, "rows": rows, "level": level})

    exceptions = data.sources.EXCEPTIONS
    planned = {data.sources.NO_SUCH_EGG, data.sources.OLD_SHIP, data.sources.SHIPS_OWN, data.sources.CONCORD_SHUTTLE, data.sources.SURGERY, data.sources.FREE_LIMB}
    dead, idle = [], []
    not_real = {"AIPersonaCore", "Gun_DroppedStone"}  # only a model, and a stone a flyer lets fall
    for name in sorted(blocked["Things"] - not_real):
        why = exceptions.get(name, "nothing gives, sells, grows or makes it")
        t = things[name]
        if t.get("category") not in ("Item", "Building") or why in planned or "kept for old saves" in why or "scenery" in why or not t.get("label"):
            continue
        if t.get("category") == "Building" and "B:" + name not in makes:
            continue
        ref = "B:" + name if "B:" + name in makes else "I:" + name if name in items else ""
        plain = re.sub(r"\s*\(docs/[^)]*\)|\s*\(BACKLOG[^)]*\)", "", why)
        cost = [things[c]["label"] for c in t.get("costs") or {} if c in blocked["Things"]]
        if cost:
            plain = "needs " + ", ".join(cost) + ", which nobody can get"
        found_at = [s[1] for s in sources.get(name, []) if s[0] in ("Find", "Buy", "Loot", "Quest")]
        if found_at and not cost:
            idle.append([ref, cap(t["label"]), "You can get it: " + ", ".join(sorted(set(found_at))[:3])])
            continue
        plain = plain.replace("Its use is not simulated yet, so nothing gives it", "what it does isn't built yet, so nothing gives it").replace("not simulated yet", "not built yet")
        dead.append([ref, cap(t["label"]), cap(plain)])
    dead += [["R:" + n, cap(data.recipes[n].get("label", n)), "Its materials, bench or research can't be had"] for n in sorted(blocked["Recipes"])]
    section("Things nobody can get or make", "Most are known: what they do isn't built yet, so nothing gives them.", dead, "bad")

    section("Things you can have that do nothing yet", "You can find, buy or build them, but what they do in RimWorld isn't built.", idle, "bad")
    lift = [n for n in research if n.startswith("LiftTech")]
    if lift:
        section("Research for a ship that can't fly yet", f"{sum(research[n]['baseCost'] for n in lift):,} research points in all. You can build most parts, "
                "but the lift ship's flight isn't built, and its engine needs a lift core that nobody can get.",
                [["T:" + n, cap(research[n]["label"]), f"{research[n]['baseCost']:,} points; unlocks " + ", ".join(m["n"].lower() for m in makes.values() if n in m["r"])] for n in lift], "bad")

    # Research that leads nowhere.
    empty = []
    unlocked_by = defaultdict(list)
    for m in makes.values():
        for r in m["r"]:
            unlocked_by[r].append(m)
    children = defaultdict(list)
    for name, p in research.items():
        for need in needs_of(p):
            children[need].append(name)
    dead_names = {n for n in blocked["Things"]} | {n for n in blocked["Recipes"]}
    for name, p in research.items():
        direct = [m for m in unlocked_by[name] if m["t"] != "plan"]
        usable = [m for m in direct if m["id"].split(":")[1] not in dead_names]
        crops = [t for t in listed((p.get("unlocks") or {}).get("Things")) if (things.get(t) or {}).get("plant")]
        if not direct and not crops:
            empty.append(["T:" + name, cap(p["label"]), "Unlocks nothing that can be made" + (f"; only leads to {', '.join(research[c]['label'] for c in children[name])}" if children[name] else "")])
        elif not usable and not crops:
            empty.append(["T:" + name, cap(p["label"]), "Everything it unlocks is out of reach: " + ", ".join(m["n"].lower() for m in direct)])
    section("Research that gives you nothing", "", empty, "bad")

    # Known research, but the bench or a part needs more.
    makers = defaultdict(list)
    for m in makes.values():
        if m["t"] != "piece":
            for _, item in m["out"]:
                makers[item].append(m)
    free = {"Start", "Mine", "Gather", "Grow", "Animals", "Butcher", "Fish", "Drill", "Salvage", "Buy", "Loot", "Find", "Quest"}

    def known_with(projects):
        have = set(projects)
        for p in projects:
            have |= above[p]
        return have

    later, plastic = defaultdict(list), defaultdict(list)
    for m in makes.values():
        if m["t"] not in ("recipe", "build", "machine") or not m["r"]:
            continue
        have = known_with(m["r"])
        lacks = []
        benches = [b for b in m["at"] if b in things]
        if benches:
            gaps = [set(listed(things[b].get("researchPrerequisite"))) - have for b in benches]
            if min(map(len, gaps)):
                lacks.append(("for the bench", min(gaps, key=len)))
        for _, choice, _, _ in m["in"]:
            if len(choice) != 1:
                continue
            item = choice[0]
            if any(s[0] in free for s in sources.get(item, [])):
                if item == "Plastic" and "OilRefining" not in have:
                    for r in m["r"]:
                        plastic[r].append(m["n"])
                continue
            gaps = [set(x["r"]) - have for x in makers.get(item, [])]
            if gaps and min(map(len, gaps)):
                lacks.append((f"for the {things[item]['label']}", min(gaps, key=len)))
        for what, projects in lacks:
            later[tuple(sorted(projects))].append((m["n"], what))
    rows = []
    for projects, names in sorted(later.items(), key=lambda x: -len(x[1])):
        whats = sorted({w for _, w in names})
        rows.append(["T:" + projects[0], " and ".join(cap(research[p]["label"]) for p in projects),
                     f"Missing for {len(names)}: " + ", ".join(sorted({re.sub("^(Make|Build) ", "", n).lower() for n, _ in names})) + " (" + "; ".join(whats) + ")"])
    section("Unlocked, but you still can't make it", "The research says yes, but the bench or a part needs another project that the tree doesn't show. Each line is the project that is missing.", rows)
    if plastic:
        section("Research whose things need plastic", "Plastic comes from an oil refinery (oil refining) or from traders. It is on purpose: you asked for oil to be needed. "
                "The research screen in the game now says so.",
                [["T:" + r, cap(research[r]["label"]), f"{len(names)} of its things need plastic: " + ", ".join(sorted(names)[:4]).lower() + (" and more" if len(names) > 4 else "")]
                 for r, names in sorted(plastic.items(), key=lambda x: -len(x[1]))], "know")

    # Modern things without research.
    modern = []
    for m in makes.values():
        if m["r"] or m["id"] == "R:RepairVehicle" or m["t"] not in ("recipe", "build") or m["g"] in ("Operations", "Break down or burn"):  # a car can be won first
            continue
        parts = [i for _, choice, _, _ in m["in"] for i in choice if i in ("ComponentIndustrial", "ComponentSpacer", "Plasteel", "Plastic")]
        why = [f"uses {things[i]['label']}" for i in parts] + ([f"runs on {-m['p']} W" if m.get("p", 0) < 0 else "gives power"] if m.get("p") else [])
        if why:
            modern.append([m["id"], m["n"], cap(" and ".join(why)) + ", but needs no research"])
    section("Modern things without research", "They use components or electricity, but you can build them on day one.", modern)

    # Values.
    def value(item):
        return (things[item].get("stats") or {}).get("marketValue")

    poor = []
    for m in makes.values():
        if m["t"] != "recipe" or not m["out"] or m["g"] in ("Break down or burn", "Robots and mechs", "Vehicles, boats and aircraft"):
            continue
        spent, known = 0.0, True
        for count, choice, words, by_food in m["in"]:
            prices = [value(i) for i in choice if value(i) is not None]
            if not prices or by_food:
                known = False
                break
            spent += min(prices) * count
        got = sum((value(i) or 0) * n for n, i in m["out"])
        if known and got and spent >= 15 and got < 0.7 * spent:
            poor.append((got / spent, [m["id"], m["n"], f"Worth {got:.0f} silver, but its materials are worth {spent:.0f}"]))
    section("Worth much less than what goes in", "", [row for _, row in sorted(poor, key=lambda x: x[0])])

    # Work far from the rest of its group for what it costs.
    odd = []
    by_group = defaultdict(list)
    for m in makes.values():
        if m["t"] not in ("recipe", "build") or m["g"] in ("Operations", "Break down or burn", "Floors", "Starship", "Robots and mechs", "Miscellaneous") or m["w"] <= 0:
            continue
        spent = 0.0
        for count, choice, words, by_food in m["in"]:
            prices = [value(i) for i in choice if value(i)]
            spent += count * (min(prices) if prices else 1.5)
        per = sum(n for n, _ in m["out"]) or 1
        if spent / per >= 40:
            by_group[m["g"]].append((m, m["w"] / spent))
    for group, rows in by_group.items():
        if len(rows) < 6:
            continue
        middle = statistics.median(r for _, r in rows)
        for m, rate in rows:
            factor = rate / middle
            if factor < 1 / 6:  # the slow ones are all art and instruments, as in RimWorld
                times = 1 / factor
                odd.append((-times, [m["id"], m["n"], f"About {times:.0f} times quicker than similar things for what it costs ({group.lower()}): {m['w']:g} work"]))
    section("Very quick for what they cost", "Compared with the middle of its own group, by work for each silver of materials. Some of these are RimWorld's own numbers. Art and instruments are slow, but RimWorld has that too.", [row for _, row in sorted(odd, key=lambda x: x[0])], "know")

    # RimWorld's ticks taken over as seconds.
    ticks = []
    for m in makes.values():
        if m["t"] not in ("recipe", "build") or m["w"] < 100:
            continue
        source = data.recipes.get(m["id"][2:]) if m["id"][0] == "R" else things.get(m["id"][2:]) if m["id"][0] == "B" else None
        note = " ".join(str((source or {}).get(k, "")) for k in ("note", "notes"))
        for found in NOTE_WORK.findall(note):
            if abs(float(found.replace(",", "")) - m["w"]) < 0.5:
                ticks.append([m["id"], m["n"], f"{m['w']:g} was taken over as it stands; converted it would be {m['w'] * 1.44:.0f}"])
                break
    section("RimWorld times that were never converted", "Our clock needs RimWorld's work number times 1.44. The notes on these say the same number as RimWorld, so these go about a third too quick. Only the ones whose notes prove it are listed.", ticks)
    section("Set aside until the game can do it", "Hidden in the game: not in menus, benches, shops or the tech tree. Nothing was deleted, so old saves still load.",
            [["", cap(d.get("label", d["defName"])), cap(re.sub(r"\s*\(docs/[^)]*\)", "", d["shelved"]))] for _, d in data.aside], "aside")
    for part in json.loads((HERE / "fixed.json").read_text(encoding="utf-8")):
        section(part["title"], part["words"], [[ref if ref in makes or ref[2:] in items or ref[2:] in research else "", name, text] for ref, name, text in part["rows"]], "done")
    first = ["bad", "look", "done", "aside", "know"]
    return sorted(out, key=lambda part: first.index(part["level"]))


# ---------------------------------------------------------------- pictures

def icon_name(item):
    if item.startswith("Meat_"):
        return "item_meat"
    if item.startswith("Leather_"):
        return "item_leather_human" if item == "Leather_Human" else "item_leather"
    if item.startswith("Wool"):
        return "item_wool"
    if item.startswith("Egg"):
        return "item_egg_large" if re.search("Ostrich|Cassowary|Goose", item) else "item_egg_small"
    return "item_" + item.lower()


def icon_sheet(folder, wanted, out, size=72, across=24):
    from PIL import Image
    have = [n for n in sorted(wanted) if (folder / f"{n}.png").is_file()]
    sheet = Image.new("RGBA", (across * size, math.ceil(len(have) / across) * size))
    for i, name in enumerate(have):
        picture = Image.open(folder / f"{name}.png").convert("RGBA").resize((size, size), Image.LANCZOS)
        sheet.paste(picture, (i % across * size, i // across * size))
    sheet.save(out, "WEBP", quality=82, method=6)
    return {name: i for i, name in enumerate(have)}


# ---------------------------------------------------------------- putting it together

def compare(new, old, labels):
    """What changed between two versions of a make, in words."""
    out = []
    if old["w"] != new["w"]:
        out.append(f"work was {old['w']:g}")
    if old["in"] != new["in"]:
        was = {(tuple(i), w): n for n, i, w, _ in old["in"]}
        now = {(tuple(i), w): n for n, i, w, _ in new["in"]}
        bits = [f"{was.get(k, 0):g} {w or labels(k[0][0])}" for k in was | now if was.get(k) != now.get(k) for w in [k[1]] if k[0] or k[1]]
        out.append("materials were different (" + ", ".join(bits[:4]) + ")")
    if old["sk"] != new["sk"]:
        out.append(f"skill was {old['sk'][1]}")
    if sorted(old["r"]) != sorted(new["r"]):
        out.append("research was " + (", ".join(old["r"]) or "none"))
    if sorted(old["at"]) != sorted(new["at"]):
        out.append("made elsewhere")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pack", required=True)
    ap.add_argument("--game", required=True)
    ap.add_argument("--out", required=True, type=Path)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        pack, game = Data(args.pack, Path(tmp) / "pack"), Data(args.game, Path(tmp) / "game")
        build(pack, game, args.out)


def build(data, game, out):
    things = data.things
    mounted = data.sources.mounted_guns(things)

    def real_items(d):
        return {n: item_group(n, t) for n, t in d.things.items()
                if t.get("category") == "Item" and t.get("label") and n not in mounted and not t.get("mechOnly")}

    items, old_items = real_items(data), real_items(game)
    makes, old_makes = makes_of(data, items), makes_of(game, old_items)
    sources = item_sources(data)
    above = ancestors_of(data.research)
    place, draw, alone = layout(data.research, above)

    kinds = {k: v for k, v in data.kinds.items()}
    found = data.sources.world_sources(kinds)
    researched, cooked = data.sources.grow(kinds, found)
    found |= data.sources.treasure(kinds)
    blocked = {"Things": {n for n, t in things.items() if n not in found and data.sources.needs_source(n, t, mounted)},
               "Recipes": {n for n, r in data.recipes.items() if n not in cooked and (r.get("products") or r.get("aircraft") or r.get("starshipSection"))}}
    blocked["Things"].discard("Wastepack")  # dropped by machines in Facilities.cpp, which the defs don't say
    sources["Wastepack"] = [["Machine", "toxifier generators and mech chargers drop it", ""]]
    # An organ, a free limb or a barrel of crude is had in a way that check only lists as an exception.
    blocked["Things"] -= {n for n in blocked["Things"] if any(s[0] in ("Surgery", "Machine") for s in sources.get(n, []))}

    def label(name):
        return things.get(name, {}).get("label", name)

    used = {i for m in makes.values() for _, choice, _, _ in m["in"] for i in choice}
    for m in makes.values():  # "any metal": every stuff of those kinds counts as used
        source = data.recipes.get(m["id"][2:]) if m["id"][0] == "R" else things.get(m["id"][2:]) if m["id"][0] == "B" else data.floors.get(m["id"][2:]) if m["id"][0] == "F" else None
        lines = (source or {}).get("ingredients") or [source or {}]
        kinds_wanted = {c for line in lines for c in line.get("stuffCategories") or []}
        cats_wanted = {c for line in lines for c in line.get("categories") or []}
        if kinds_wanted or cats_wanted:
            m["_any"] = [i for i in items if kinds_wanted & set((things[i].get("stuffProps") or {}).get("categories") or [])
                         or cats_wanted & set(things[i].get("thingCategories") or [])]
            if "Weapons" not in cats_wanted and "Apparel" not in cats_wanted:
                used.update(m["_any"])
    report = findings(data, makes, items, sources, above, blocked)

    wanted = {icon_name(i) for i in items} | {"build_" + n.lower() for n in things} | {"build_" + n.lower() for n in data.floors}
    icons = icon_sheet(data.root / "assets/ui/icons", wanted, out / "icons.webp")

    def icon_of(m):
        kind, name = m["id"].split(":")[:2]
        tries = [icon_name(i) for _, i in m["out"]] + ["build_" + name.lower()] + ["build_" + a.lower() for a in m["at"]]
        if kind == "R" and data.recipes[name].get("surgery", {}).get("ingredient"):
            tries.insert(0, icon_name(data.recipes[name]["surgery"]["ingredient"]))
        return next((icons[t] for t in tries if t in icons), -1)

    make_rows = []
    for key, m in makes.items():
        m["ic"] = icon_of(m)
        m.pop("_any", None)
        if key not in old_makes:
            m["new"] = 1
        else:
            change = compare(m, old_makes[key], label)
            if change:
                m["ch"] = change
        make_rows.append(m)
    order = {g: i for i, g in enumerate(["Structure", "Production", "Furniture", "Power", "Security", "Miscellaneous", "Floors", "Recreation", "Ship",
                                         "Temperature", "Pre-made buildings"] + MAKE_GROUPS + ["Pieces of pre-made buildings"])}
    make_rows.sort(key=lambda m: (order.get(m["g"], 99), m["n"].lower()))

    item_rows = []
    for name, group in items.items():
        t = things[name]
        stats = t.get("stats") or {}
        row = {"id": name, "n": cap(t["label"]), "g": group, "ic": icons.get(icon_name(name), -1), "src": sources.get(name, []), "use": 1 if name in used else 0}
        if stats.get("marketValue") is not None:
            row["v"] = num(stats["marketValue"])
        if stats.get("mass") is not None:
            row["m"] = num(stats["mass"])
        stuff = (t.get("stuffProps") or {}).get("statFactors")
        if stuff:
            row["stuff"] = {"build": stuff.get("workToBuild", 1), "make": stuff.get("workToMake", 1), "hp": stuff.get("maxHitPoints", 1)}
        if name in blocked["Things"] and not row["src"]:
            row["no"] = 1
        if name not in old_items:
            row["new"] = 1
        item_rows.append(row)
    item_rows.sort(key=lambda i: (ITEM_GROUPS.index(i["g"]), i["n"].lower()))

    tech_rows = []
    crops = {n: t for n, t in things.items() if t.get("plant") and (t["plant"].get("isCrop") or t["plant"].get("sowable"))}
    for name, p in data.research.items():
        column, row = place.get(name, (-1, alone.index(name) if name in alone else 0))
        old = game.research.get(name)
        entry = {"id": name, "n": cap(p["label"]), "lv": p["techLevel"], "c": p["baseCost"], "bench": p.get("benchTier", 1), "fac": p.get("requiredFacility", ""),
                 "pre": listed(p.get("prerequisites")), "hid": listed(p.get("hiddenPrerequisites")), "draw": draw[name], "x": column, "y": row,
                 "crops": [cap(t["label"]) for t in crops.values() if name in listed(t.get("researchPrerequisite"))]}
        if p.get("description"):
            entry["d"] = p["description"]
        if old is None:
            entry["new"] = 1
        elif old["baseCost"] != p["baseCost"] or sorted(needs_of(old)) != sorted(needs_of(p)):
            entry["ch"] = [f"cost was {old['baseCost']}"] if old["baseCost"] != p["baseCost"] else ["needed other research first"]
        tech_rows.append(entry)

    rules, bills, building = data.rule("ResearchRules"), data.kinds["Rules"], data.rule("ConstructionRules")
    bill = next(r for r in bills.values() if "maxBillsPerBuilding" in r)
    benches = {t["researchBench"].get("tier", 1): t["researchBench"] for t in things.values() if t.get("researchBench") and t.get("designationCategory") == "Production"}
    meta = {"pack": data.commit, "game": game.commit, "made": git("log", "-1", "--format=%cs", data.commit).strip(),
            "research": {"perHour": rules["pointsPerTick"] / rules["secondsPerTick"] * 3600, "base": rules["skillSpeedBase"], "per": rules["skillSpeedPerLevel"],
                         "bench": {str(k): v.get("speedFactor", 1) for k, v in benches.items()}, "bonus": max(b.get("multiAnalyzerBonus", 0) for b in benches.values())},
            "craft": {"base": bill["skillSpeedBase"], "per": bill["skillSpeedPerLevel"], "speed": data.tuning["work.craftingSpeed"]},
            "build": {"base": building["skillSpeedBase"], "per": building["skillSpeedPerLevel"],
                      "speed": data.tuning["work.constructionSpeed"] * building["buildWorkPerSecond"]},
            "names": {n: cap(things[n]["label"]) for m in makes.values() for n in m["at"] + [i for _, i in m["out"]] + [i for _, c, _, _ in m["in"] for i in c]
                      if n in things and n not in items},
            "report": report}
    for name, rows in (("makes", make_rows), ("items", item_rows), ("research", tech_rows)):
        (out / f"{name}.json").write_text("[\n" + ",\n".join(json.dumps(r, ensure_ascii=False, separators=(",", ":")) for r in rows) + "\n]\n", encoding="utf-8")
    page = (HERE / "page.html").read_text(encoding="utf-8") if (HERE / "page.html").is_file() else ""
    (out / "index.html").write_text(page.replace("/*META*/null", json.dumps(meta, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")), encoding="utf-8")
    print(f"{len(make_rows)} things to make, {len(item_rows)} items, {len(tech_rows)} projects, {len(icons)} pictures; "
          f"new: {sum('new' in m for m in make_rows)} / {sum('new' in i for i in item_rows)} / {sum('new' in t for t in tech_rows)}, "
          f"changed: {sum('ch' in m for m in make_rows)} / {sum('ch' in t for t in tech_rows)}")
    for part in report:
        print(f"\n{part['title']}: {len(part['rows'])}")
        for ref, name, why in part["rows"]:
            print(f"  {name} [{ref}]: {why}")


if __name__ == "__main__":
    main()
