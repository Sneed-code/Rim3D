"""Recipes and research that mislead the player, or that nobody finished. check_defs.py calls problems() on the real data.

check_sources.py finds what can't be had at all; this finds what can be had and is still wrong:
  - research that says yes while the bench, or a part only a recipe makes, needs another project (`hidden`)
  - items that can be had and do nothing, worn bonuses and facility blocks the sim never reads (`idle`)
  - shelved things (`"shelved": "<why>"`: hidden until what they do is built) that can be had after all (`shelved`)
  - projects that unlock nothing a player can get (`empty`)
  - things that take components or power and no research (`modern`)
  - products worth much less than their materials (`poor`)
  - RimWorld's work taken over without our x 1.44 (`unscaled`, tools/rimworld_work.json)
docs/design/sources.md "Honest recipes".
"""
import json
import re
from collections import defaultdict
from pathlib import Path

import check_sources
from check_sources import as_list

WORK_FILE = Path(__file__).resolve().parent / "rimworld_work.json"
CLOCK = 1.44  # game seconds for each of RimWorld's ticks (docs/design/day-length.md)
WORTH = 0.7   # a product is worth at least this share of what goes in
MODERN = ("ComponentIndustrial", "ComponentSpacer", "Plasteel", "Plastic")
NOTE_WORK = re.compile(r"\b(\d[\d,]{2,})\s*(?:ticks|work)\b")
# What the sim reads off worn things (Traits.cpp has the traits' own): Gas.cpp, Combat.cpp, Resonance.cpp.
# moveSpeed is only shown: armour slows by its weight instead (docs/design/armour.md).
WORN_READ = {"toxicEnvironmentResistance", "shootingAccuracyPawn", "aimingDelayFactor", "rangedCooldownFactor", "psychicSensitivity", "moveSpeed"}
# Items that are there to be sold, looked at or handed over.
TRADE_GOODS = {}
# Modern things that may be made from day one, with the reason.
FREE_MODERN = {"RepairVehicle": "the workshop needs none, and a car can be won before one can be built"}


def hidden(kinds, found_free, makers):
    """(kind, name, [projects]) of what is unlocked while something else it needs isn't."""
    things, research = kinds["Things"], kinds["Research"]
    above = {}

    def ancestors(name):
        if name not in above:
            above[name] = set()
            for need in as_list(research.get(name, {}).get("prerequisites")) + as_list(research.get(name, {}).get("hiddenPrerequisites")):
                above[name] |= {need} | ancestors(need)
        return above[name]

    def known(gate):
        return set(gate).union(*(ancestors(p) for p in gate)) if gate else set()

    def least(gates, have):
        """What the easiest of several ways still lacks."""
        gaps = [set(g) - have for g in gates]
        return min(gaps, key=lambda g: (len(g), sorted(g))) if gaps else set()

    out = []
    for kind in ("Recipes", "Things"):
        for name, entry in kinds[kind].items():
            gate = as_list(entry.get("researchPrerequisite"))
            if not gate or entry.get("shelved") or (kind == "Things" and not entry.get("designationCategory")):
                continue
            have = known(gate)
            lacks = least([as_list(things.get(b, {}).get("researchPrerequisite")) for b in entry.get("recipeUsers", [])], have)
            parts = [line["items"] for line in entry.get("ingredients", []) if line.get("items")] if kind == "Recipes" else [[c] for c in entry.get("costs") or {}]
            for choice in parts:
                if len(choice) == 1 and choice[0] not in found_free and makers.get(choice[0]):
                    lacks = lacks | least(makers[choice[0]], have)
            if lacks:
                out.append((kind, name, sorted(lacks)))
    return out


def ways(kinds):
    """item -> the research lists of the recipes that make it."""
    makers = defaultdict(list)
    for recipe in kinds["Recipes"].values():
        if recipe.get("shelved"):
            continue
        benches = [as_list(kinds["Things"].get(b, {}).get("researchPrerequisite")) for b in recipe.get("recipeUsers", [])] or [[]]
        for item in as_list(recipe.get("products")):
            makers[item].append(as_list(recipe.get("researchPrerequisite")) + min(benches, key=len))
    return makers


def free_of_making(kinds):
    """What the world gives without a bench or a builder."""
    bare = dict(kinds)
    bare["Recipes"] = {}
    bare["Things"] = {n: {k: v for k, v in t.items() if k != "designationCategory"} for n, t in kinds["Things"].items()}
    found = check_sources.world_sources(kinds)
    check_sources.grow(bare, found)
    return found


# Fields that name a thing without giving it a use.
NOT_A_USE = ("products", "note", "notes", "ours", "source", "unverified", "visual", "label", "description", "shelved", "researchPrerequisite", "defName", "parent")
# Kinds that only say where a thing comes from or how it looks.
NOT_USERS = ("TraderKinds", "LootTables", "Research", "Solids", "SoundCues", "SiteKinds", "FirstPerson", "Quests")
# Rules that only list things: where they are stored, what a town asks for or pays with.
NOT_USING_RULES = ("StorageRules", "ErrandRules")


def idle(kinds, found):
    """Items a player can have that nothing uses, and bonuses nothing reads."""
    things = kinds["Things"]
    used = set()
    for kind, defs in kinds.items():
        if kind in NOT_USERS:
            continue
        for name, entry in defs.items():
            if kind == "Rules" and name in NOT_USING_RULES:
                continue
            for key, value in entry.items():
                if key not in NOT_A_USE:
                    used.update(check_sources.names(value))
    by_itself = ("use", "ingestible", "drug", "apparel", "tools", "verbs", "projectile", "stuffProps", "ammo", "grenade", "plant", "weaponSlot", "fish", "explosion", "shuttle", "aircraft", "questItem", "glider", "workTool", "upgrade")
    out = []
    for name in sorted(filter(None, found)):
        t = things.get(name)
        if not t or t.get("category") not in ("Item", "Building"):
            continue
        for stat in t.get("equippedStatOffsets") or {}:
            if stat not in WORN_READ:
                out.append((name, f"its worn bonus '{stat}' is read by nothing"))
        if isinstance(t.get("facility"), dict) and not t["facility"].get("kind"):
            out.append((name, "its facility block has no kind, so the sim never looks at it"))
        if (t["category"] == "Item" and name not in used and name not in TRADE_GOODS and not any(t.get(k) for k in by_itself)
                and not (t.get("stats") or {}).get("nutrition") and not (t.get("stats") or {}).get("medicalPotency")):
            out.append((name, "it can be had, but nothing uses it"))
    return out


def shelved(kinds, found, cooked, researched):
    out = []
    for name, t in kinds["Things"].items():
        if t.get("shelved"):
            if t.get("designationCategory"):
                out.append(("Things", name, "it is shelved and still on the build menu"))
            elif name in found:
                out.append(("Things", name, "it is shelved, but something gives, sells or makes it"))
    for name, project in kinds["Research"].items():
        if project.get("shelved") and any((project.get("unlocks") or {}).values()):
            out.append(("Research", name, "it is shelved and still unlocks something"))
        if not project.get("shelved"):
            for need in as_list(project.get("prerequisites")) + as_list(project.get("hiddenPrerequisites")):
                if kinds["Research"].get(need, {}).get("shelved"):
                    out.append(("Research", name, f"it comes after the shelved project {need}"))
    for kind in ("Things", "Recipes", "Terrain"):
        for name, entry in kinds.get(kind, {}).items():
            for need in as_list(entry.get("researchPrerequisite")):
                if kinds["Research"].get(need, {}).get("shelved"):
                    out.append((kind, name, f"it needs the shelved project {need}"))
    return out


def empty(kinds, found, cooked):
    research = kinds["Research"]
    before = {need for p in research.values() if not p.get("shelved") for need in as_list(p.get("prerequisites"))}
    out = []
    for name, p in research.items():
        unlocks = p.get("unlocks") or {}
        usable = [n for n in unlocks.get("Things", []) if n in found] + [n for n in unlocks.get("Recipes", []) if n in cooked or "surgery" in kinds["Recipes"].get(n, {})] + unlocks.get("Terrain", [])
        if not p.get("shelved") and not usable and (name not in before or any(unlocks.values())):
            out.append((name, "nothing it unlocks can be had"))
    return out


def on_menu(kinds):
    """The build menu's categories. The kit pieces of pre-made buildings are in none of them."""
    return set(as_list(kinds.get("Rules", {}).get("ConstructionRules", {}).get("architectCategories")))


def modern(kinds):
    out = []
    menu = on_menu(kinds)
    for kind in ("Recipes", "Things"):
        for name, e in kinds[kind].items():
            if as_list(e.get("researchPrerequisite")) or e.get("shelved") or name in FREE_MODERN or "surgery" in e:
                continue
            if kind == "Things" and not (e.get("designationCategory") in menu and e.get("category") == "Building"):
                continue
            parts = set(e.get("costs") or {}) if kind == "Things" else {i for line in e.get("ingredients", []) for i in line.get("items", [])}
            why = [p for p in MODERN if p in parts] + (["power"] if kind == "Things" and any((e.get("power") or {}).get(k) for k in ("consumption", "output")) else [])
            if why:
                out.append((kind, name, f"it takes {', '.join(why)}, but needs no research"))
    return out


def poor(kinds):
    things = kinds["Things"]

    def value(item):
        return (things.get(item, {}).get("stats") or {}).get("marketValue")

    out = []
    for name, r in kinds["Recipes"].items():
        if r.get("shelved") or not isinstance(r.get("products"), dict):
            continue
        spent = 0.0
        for line in r.get("ingredients", []):
            prices = [value(i) for i in line.get("items", []) if value(i) is not None]
            if not prices or "nutrition" in line:
                spent = None
                break
            spent += min(prices) * line.get("count", 1)
        got = sum((value(i) or 0) * n for i, n in r["products"].items())
        if spent and spent >= 15 and got and got < WORTH * spent:
            out.append((name, f"what it makes is worth {got:g} silver, its materials {spent:g}"))
    return out


def unscaled(kinds, table):
    """RimWorld's number itself, or half of it as an older wiki had for many, isn't our game seconds."""
    out = []
    for kind, defs, field in (("Things", kinds["Things"], "workToBuild"), ("Recipes", kinds["Recipes"], "workAmount")):
        for name, e in defs.items():
            work = (e.get("stats") or {}).get(field) if kind == "Things" else e.get(field)
            if not work or work < 100 or e.get("shelved"):
                continue
            theirs = table.get((e.get("label") or "").lower()) if kind == "Things" else None
            noted = [float(n.replace(",", "")) for n in NOTE_WORK.findall(f"{e.get('note', '')} {e.get('notes', '')}")]
            if theirs and (abs(work - theirs) < 0.5 or abs(work - theirs / 2) < 0.5):
                out.append((kind, name, f"{work:g} work is RimWorld's {theirs:g} never made game seconds (x {CLOCK}: {theirs * CLOCK:g})"))
            elif any(abs(work - n) < 0.5 for n in noted):
                out.append((kind, name, f"{work:g} work is the number in its own note, never made game seconds (x {CLOCK}: {work * CLOCK:g})"))
    return out


def problems(defs_by_kind):
    kinds = {kind: check_sources.resolve({n: e for n, (_, e) in defs.items()}) for kind, defs in defs_by_kind.items()}
    found = check_sources.world_sources(kinds)
    researched, cooked = check_sources.grow(kinds, found)
    found |= check_sources.treasure(kinds)
    table = json.loads(WORK_FILE.read_text(encoding="utf-8"))["work"]
    rows = [(k, n, f"its research doesn't name {', '.join(lacks)}, which its bench or a part needs (add it to researchPrerequisite and to that project's unlocks)")
            for k, n, lacks in hidden(kinds, free_of_making(kinds), ways(kinds))]
    rows += [("Things", n, why + " (give it a use, or shelve it)") for n, why in idle(kinds, found)]
    rows += shelved(kinds, found, cooked, researched)
    rows += [("Research", n, why) for n, why in empty(kinds, found, cooked)]
    rows += modern(kinds) + [("Recipes", n, why) for n, why in poor(kinds)] + unscaled(kinds, table)
    return [f"{defs_by_kind[k][n][0]}: {k} '{n}': {why} (tools/check_recipes.py)" for k, n, why in rows]
