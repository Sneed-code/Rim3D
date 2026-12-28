"""Dead ends in the content: things, recipes and research nothing in the game can lead to.

check_defs.py calls dead_ends() on the real data. It starts from what the world gives by itself (the map, wild plants
and animals, traders, raiders' gear, quests, events, scenarios) and adds, over and over, what can be made from what is
already there: crops, harvests, butchering, buildings, recipes and research. Whatever is left has no source.

A thing that is meant to have none goes in EXCEPTIONS with the reason. An exception that has got a source, or names
nothing, is an error too, so the list stays true. docs/design/sources.md.
"""

NOT_SIMULATED = "its use is not simulated yet, so nothing gives it"
LIFT_SHIP = "part of the lift ship, whose flight is not simulated yet (docs/design/star-port.md)"
SURGERY = "comes out of a body in surgery (SurgeryJobs)"
FREE_LIMB = "the free artificial limb: a doctor fits it without an item (docs/design/artificial-limbs.md)"
QUEST_ONLY = "a quest reward in RimWorld; ours don't give it yet"
NO_BIOME = "its animal lives in none of RimWorld's biomes that we have"
CONCORD_SHUTTLE = "the Concord's own shuttle, which lands and leaves"
CONCORD_SIDEARM = "a Concord side arm that none of its troops carry yet (docs/status/v4wpke.md)"
NO_SUCH_EGG = "that bird lays only fertilized eggs"
OLD_SHIP = "RimWorld's ship of loose parts, replaced by the starship (docs/design/starship.md); kept for old saves"
SHIPS_OWN = "part of the imperial ship's deck; it comes with the ship (docs/design/imperial-ship.md)"

EXCEPTIONS = {
    "Gun_DroppedStone": "a stone a flyer lets go, thrown by the sim and never held (Rules/FlightRules stone)",
    "Chitinid_Queen": "she lives in the great insect lair, made with the map (LairRules, docs/design/insect-lair.md)",
    "PartyGuess": "it follows the Party Line's biggest raids (Factions `brings`, docs/design/party-line.md)",
    "PartyCradle": "it follows the Party Line's raids (Factions `brings`, docs/design/party-line.md)",
    "PorchLight": "it comes by itself at night (Incidents PorchLight, docs/design/haunts.md)",
    "Clatter": "it comes by itself at night (Incidents Clatter, docs/design/haunts.md)",
    "WidowFig": "it stands in the jungle and waits (Incidents WidowFig, docs/design/haunts.md)",
    "OnlookerYoung": "it comes by itself at night (Incidents OnlookerYoung, docs/design/onlooker.md)",
    "Onlooker": "it comes by itself at night (Incidents Onlooker, docs/design/onlooker.md)",
    "OnlookerOld": "it comes by itself at night (Incidents OnlookerOld, docs/design/onlooker.md)",
    "Tor": "it comes by itself (Incidents Tor, docs/design/haunts.md)",
    "Firebox": "it comes by itself (Incidents Firebox, docs/design/haunts.md)",
    "Hogshead": "it comes by itself (Incidents Hogshead, docs/design/haunts.md)",
    "Slip": "it comes by itself (Incidents Slip, docs/design/haunts.md)",
    "Gutterfiend": "it stands and waits (Incidents Gutterfiend, docs/design/haunts.md)",
    "OldGrowth": "it stands and waits (Incidents OldGrowth, docs/design/haunts.md)",
    "Slagheart": "it comes by itself (Incidents Slagheart, docs/design/haunts.md)",
    "Calving": "it comes by itself (Incidents Calving, docs/design/haunts.md)",
    "Fulgurite": "it comes by itself (Incidents Fulgurite, docs/design/haunts.md)",
    "SpiderHuntsmanYoung": "it comes by itself (Incidents SpiderHuntsmanYoung, docs/design/dungeon-monsters.md)",
    "SpiderHuntsman": "it comes by itself (Incidents SpiderHuntsman, docs/design/dungeon-monsters.md)",
    "SpiderWidow": "it comes by itself (Incidents SpiderWidow, docs/design/dungeon-monsters.md)",
    "SpiderPale": "it comes by itself (Incidents SpiderPale, docs/design/dungeon-monsters.md)",
    "MimicChest": "it comes by itself (Incidents MimicChest, docs/design/dungeon-monsters.md)",
    "MimicCrate": "it comes by itself (Incidents MimicCrate, docs/design/dungeon-monsters.md)",
    "SlimeCubeSmall": "it comes by itself (Incidents SlimeCubeSmall, docs/design/dungeon-monsters.md)",
    "SlimeCube": "it comes by itself (Incidents SlimeCube, docs/design/dungeon-monsters.md)",
    "SlimeOozeSmall": "it comes by itself (Incidents SlimeOozeSmall, docs/design/dungeon-monsters.md)",
    "SlimeOoze": "it comes by itself (Incidents SlimeOoze, docs/design/dungeon-monsters.md)",
    "SlimeTar": "it comes by itself (Incidents SlimeTar, docs/design/dungeon-monsters.md)",
    "TrollYoung": "it comes by itself (Incidents TrollYoung, docs/design/troll.md)",
    "Troll": "it comes by itself (Incidents Troll, docs/design/troll.md)",
    "TrollWar": "it comes by itself (Incidents TrollWar, docs/design/troll.md)",
    "TrollRiver": "it comes by itself (Incidents TrollRiver, docs/design/troll.md)",
    "Wraith": "it comes by itself (Incidents Wraith, docs/design/undead.md)",
    "Skeleton": "it comes by itself (Incidents Skeleton, docs/design/undead.md)",
    "DeadGuard": "it comes by itself (Incidents DeadGuard, docs/design/undead.md)",
    "DeadKnight": "it comes by itself (Incidents DeadKnight, docs/design/undead.md)",
    "Lich": "it comes by itself (Incidents Lich, docs/design/undead.md)",
    "Mindleech": "it comes by itself (Incidents Mindleech, docs/design/dungeon-monsters.md)",
    "MindElder": "it comes by itself (Incidents MindElder, docs/design/dungeon-monsters.md)",
    "MindHusk": "it comes by itself (Incidents MindHusk, docs/design/dungeon-monsters.md)",
    "Undertow": "it comes up out of the water at night (Incidents Undertow, docs/design/haunts.md)",
    "CrudeOil": "pump jacks and tanks fill its drums (docs/design/oil.md)",
    "IS_DeckDoor": SHIPS_OWN, "SS_DeckDoor": SHIPS_OWN, "SS_Berth": SHIPS_OWN, "SS_MedBed": SHIPS_OWN, "SS_Monitor": SHIPS_OWN,
    "SS_Stool": SHIPS_OWN, "SS_CrewSeat": SHIPS_OWN, "SS_MessTable": SHIPS_OWN, "SS_Stove": SHIPS_OWN, "SS_PasteMachine": SHIPS_OWN,
    "SS_Larder": SHIPS_OWN, "SS_CryoCasket": SHIPS_OWN, "SS_ResearchDesk": SHIPS_OWN,
    "ShipStructuralBeam": OLD_SHIP, "ShipCryptosleepCasket": OLD_SHIP, "ShipReactor": OLD_SHIP, "ShipEngine": OLD_SHIP,
    "ShipComputerCore": OLD_SHIP, "ShipSensorCluster": OLD_SHIP,
    "OrganKidney": SURGERY, "OrganLung": SURGERY, "OrganStomach": SURGERY, "OrganEye": SURGERY, "OrganEar": SURGERY,
    "WoodenFoot": FREE_LIMB, "WoodenHand": FREE_LIMB, "WoodenArm": FREE_LIMB,
    "LiftCore": LIFT_SHIP, "ChunkVoidstone": LIFT_SHIP,
    "LiftFieldExtender": LIFT_SHIP, "SignalJammer": LIFT_SHIP,
    "LiftEngine": LIFT_SHIP, "MakeBlocksVoidstone": LIFT_SHIP,
    "Muskox": NO_BIOME, "Meat_Muskox": NO_BIOME, "WoolMuskox": NO_BIOME, "Lion": NO_BIOME, "Meat_Lion": NO_BIOME,
    "EggOstrichUnfertilized": NO_SUCH_EGG, "EggTurkeyUnfertilized": NO_SUCH_EGG,
    "MegascreenTelevision": QUEST_ONLY, "InfiniteChemreactor": QUEST_ONLY, "PsychicEmanator": QUEST_ONLY,
    "Ladder": "the wall ladder took its place; kept for old saves",
    "FloorPlan": "a floor being laid, not a building",
    "DeathrestCasket": "scenery for ruins and labs (sneed 2026-12-22)",
    "DamagedPod": "the crash start puts one down for each colonist",
    "Shuttle_VTOL": "the visitors' shuttle, which lands and leaves; ours is Shuttle_Flyer",
    "Wreck_ConcordShuttle": "left where a Concord shuttle is shot down",
    "Shuttle_ConcordLander": CONCORD_SHUTTLE, "Shuttle_ConcordEnvoy": CONCORD_SHUTTLE, "Shuttle_ConcordCargo": CONCORD_SHUTTLE,
    "AIPersonaCore": "RimWorld's name for our Sleeper shard; kept only for its model",
    "PlantFibre": "worn by clan people; nothing gathers it yet (BACKLOG.md)",
    "Gun_ConcordPistol": CONCORD_SIDEARM, "Melee_ConcordSaber": CONCORD_SIDEARM,
    "Apparel_PsychicFoilHelmet": NOT_SIMULATED,
    "Apparel_PackBroadshield": NOT_SIMULATED, "Apparel_Gunlink": NOT_SIMULATED,
    "Apparel_Crown": NOT_SIMULATED,
    "HemogenPack": NOT_SIMULATED, "OrbitalTargeterPowerBeam": NOT_SIMULATED, "PsychicShockLance": NOT_SIMULATED,
    "PsychicInsanityLance": NOT_SIMULATED, "PsychicAnimalPulser": NOT_SIMULATED, "Book": NOT_SIMULATED,
    "TechprofSubpersonaCore": NOT_SIMULATED, "Neurotrainer": NOT_SIMULATED, "MechSerumHealer": NOT_SIMULATED,
    "MechSerumResurrector": NOT_SIMULATED, "Wastepack": NOT_SIMULATED,
}

# Buildings nobody makes: the map's, a hive's or a war cluster's.
FOUND_FIELDS = ("hiveProp", "warCluster", "companionOf", "mapFeature", "hive")


def as_list(value):
    if value is None or value == "":
        return []
    return [value] if isinstance(value, str) else list(value)


def resolve(kind_defs):
    """The defs of one kind with their parents merged in, without the abstract ones."""
    done = {}

    def merged(name):
        if name in done:
            return done[name]
        entry = kind_defs[name]
        parent = entry.get("parent")
        out = dict(merged(parent)) if parent in kind_defs else {}
        out.pop("abstract", None)
        for key, value in entry.items():
            both = isinstance(value, dict) and isinstance(out.get(key), dict)
            out[key] = {**out[key], **value} if both else value
        done[name] = out
        return out

    return {name: merged(name) for name, entry in kind_defs.items() if entry.get("abstract") is not True}


def world_sources(kinds):
    """What there is without anyone making it."""
    things = kinds.get("Things", {})
    found = set()

    def add(value):
        for name in as_list(value):
            if isinstance(name, str):
                found.add(name)

    for biome in kinds.get("Biomes", {}).values():
        add([name for name, common in (biome.get("wildPlants") or {}).items() if common != 0])
        add([name for name, common in (biome.get("animals") or {}).items() if common > 0])
    for rules in kinds.get("Rules", {}).values():  # what the forests grow (ForestRules; docs/design/procgen.md)
        add(list(rules.get("plantSpecs") or {}))
    insects = set()
    for name, thing in things.items():
        race = thing.get("race") or {}
        if race.get("wildBiomes") or thing.get("mineable") or thing.get("deep") or name.startswith("Mech_"):
            found.add(name)
        insects.update((thing.get("hive") or {}).get("insects") or [])
    found |= insects
    if insects:
        found.add("InsectJelly")  # the hives make it (Hives.cpp)
    for trader in kinds.get("TraderKinds", {}).values():
        for line in trader.get("stock", []):
            if (line.get("count") or [1, 1])[-1] >= 1:
                add(line.get("thing"))
    tables = {kind.get("lootTable") for kind in kinds.get("PawnKinds", {}).values()}
    for name, table in kinds.get("LootTables", {}).items():
        if name in tables:
            for line in table.get("items", []) + (table.get("stacks") or {}).get("from", []):
                add(line.get("thing"))
    for quest in kinds.get("Quests", {}).values():
        for line in quest.get("rewards", []):
            add(line.get("thing"))
    for incident in kinds.get("Incidents", {}).values():
        for line in incident.get("contents", []):
            add(line.get("thing"))
        add(incident.get("leaves"))
        add(incident.get("animals"))
        add(incident.get("pets"))
    for scenario in kinds.get("Scenarios", {}).values():
        for key in ("startingThings", "nearbyThings", "scatteredThings", "colonistApparel", "wreckage"):
            for line in scenario.get(key) or []:
                if isinstance(line, dict):
                    add(line.get("thing"))
    for kind in kinds.get("PawnKinds", {}).values():
        add(kind.get("race"))
        add(kind.get("weapons"))
        for line in kind.get("apparel", []):
            add(line.get("thing"))
    return found


def grow(kinds, found):
    """Adds to `found` all that can be made from it. Returns the research and the recipes that can be done."""
    things = kinds.get("Things", {})
    researched, cooked = set(), set()

    def known(entry):
        return all(p in researched for p in as_list(entry.get("researchPrerequisite")))

    def give(value):
        for name in as_list(value):
            found.add(name)

    while True:
        before = len(found), len(researched), len(cooked)
        tiers = [things[t]["researchBench"].get("tier", 1) for t in found if t in things and things[t].get("researchBench")]
        for name, project in kinds.get("Research", {}).items():
            needs = as_list(project.get("prerequisites")) + as_list(project.get("hiddenPrerequisites"))
            facility = project.get("requiredFacility")
            if (all(p in researched for p in needs) and max(tiers, default=0) >= project.get("benchTier", 1)
                    and (not facility or facility in found)):
                researched.add(name)
        for name in list(found):
            thing = things.get(name, {})
            give((thing.get("plant") or {}).get("harvestedThingDef"))
            give((thing.get("mineable") or {}).get("dropDef"))
            give((thing.get("building") or {}).get("mealDef"))
            give((thing.get("facility") or {}).get("makes"))
            give([made for made in (thing.get("facility") or {}).get("cycles") or {} if made in things])  # the growth vat
            race = thing.get("race") or {}
            give([race.get(k) for k in ("meatDef", "leatherDef", "core", "drops") if race.get(k)])
            for product in ("milk", "wool"):
                give((race.get(product) or {}).get("thing"))
            for egg in ("unfertilizedThing", "fertilizedThing"):
                give((race.get("eggs") or {}).get(egg))
        for name, thing in things.items():
            plant = thing.get("plant") or {}
            if (plant.get("isCrop") or plant.get("sowable")) and known(thing):
                found.add(name)
            if thing.get("designationCategory") and known(thing) and all(c in found for c in thing.get("costs") or {}):
                found.add(name)
        give([(gene.get("eggs") or {}).get("thing") for gene in kinds.get("Genes", {}).values()])  # laid by people (docs/design/egg-laying.md)
        if kinds.get("Rules", {}).get("FishingRules"):  # caught from a bank with nothing in hand (docs/design/fishing.md)
            give([name for name, thing in things.items() if thing.get("fish")])
        for name, recipe in kinds.get("Recipes", {}).items():
            made = as_list(recipe.get("aircraft")) + as_list(recipe.get("products")) + as_list(recipe.get("mech"))
            if name in cooked or not (made or recipe.get("starshipSection")) or not known(recipe):
                continue
            if not any(bench in found for bench in recipe.get("recipeUsers", [])):
                continue
            if all(not line.get("items") or any(i in found for i in line["items"]) for line in recipe.get("ingredients", [])):
                cooked.add(name)
                give(made)
        if before == (len(found), len(researched), len(cooked)):
            return researched, cooked


def needs_source(name, thing, mounted):
    """Whether a player should be able to come by this thing. The rest are the game's own parts."""
    if thing.get("category") not in ("Item", "Building", "Pawn", "Plant"):
        return False
    if name in mounted or thing.get("mechOnly") or name in ("Human", "Meat_Human", "Leather_Human"):
        return False
    building = thing.get("building") or {}
    return not any(thing.get(f) or building.get(f) for f in FOUND_FIELDS)


def mounted_guns(things):
    """Guns that are part of a turret, a vehicle or a creature."""
    out = set()
    for thing in things.values():
        for part, keys in (("turret", ("gun",)), ("artillery", ("gun",)), ("aircraft", ("gun", "rocket")), ("race", ("weapon",))):
            for key in keys:
                value = (thing.get(part) or {}).get(key) if isinstance(thing.get(part), dict) else None
                if isinstance(value, str):
                    out.add(value)
    return out


def dead_ends(defs_by_kind, exceptions=None):
    """One line per def nothing leads to. `defs_by_kind` is check_defs.py's: kind -> name -> (file, entry)."""
    exceptions = EXCEPTIONS if exceptions is None else exceptions
    kinds = {kind: resolve({name: entry for name, (_, entry) in defs.items()}) for kind, defs in defs_by_kind.items()}
    things = kinds.get("Things", {})
    found = world_sources(kinds)
    researched, cooked = grow(kinds, found)
    missing = []
    mounted = mounted_guns(things)
    for name, thing in things.items():
        if name not in found and needs_source(name, thing, mounted):
            cost = [c for c in thing.get("costs") or {} if c not in found]
            why = f"it needs {', '.join(cost)}, which has none" if cost else "nothing gives, sells, grows or makes it"
            missing.append(("Things", name, why))
    for name in kinds.get("Research", {}):
        if name not in researched:
            missing.append(("Research", name, "its bench, facility or an earlier project can't be had"))
    for name, recipe in kinds.get("Recipes", {}).items():
        if name not in cooked and (recipe.get("products") or recipe.get("aircraft") or recipe.get("starshipSection")):
            missing.append(("Recipes", name, "its ingredients, bench or research can't be had"))
    problems = [f"{defs_by_kind[kind][name][0]}: {kind} '{name}' has no source: {why} "
                f"(give it one, or a reason in tools/check_sources.py EXCEPTIONS)"
                for kind, name, why in missing if name not in exceptions]
    unreachable = {name for _, name, _ in missing}
    problems += [f"tools/check_sources.py: EXCEPTIONS '{name}' is not needed: it has a source, or there is no such def"
                 for name in sorted(exceptions) if name not in unreachable]
    return problems
