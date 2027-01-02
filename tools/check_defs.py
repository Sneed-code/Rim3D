#!/usr/bin/env python3
"""Checks every JSON def file under data/defs.

Each file is a JSON array of defs. The folder a file sits in is its def kind
(Terrain, Things, ...). Checks: valid JSON, every def has a unique defName
within its kind, every parent exists in the same kind with no cycles, and the
fields listed in REFERENCES name a concrete def of the right kind (a typo in a
hand-written file is caught here, not in the game). A reference into a kind with
no folder is not checked. Exits 1 and lists every problem if anything is wrong.
An optional argument checks another folder instead of data/defs (the importer's tests use this,
with --no-references because their small samples leave references dangling).
"""
import json
import re
import sys
from pathlib import Path

import check_recipes
import check_sources

ARGS = [a for a in sys.argv[1:] if a != "--no-references"]
CHECK_REFERENCES = "--no-references" not in sys.argv[1:]
ROOT = Path(ARGS[0]) if ARGS else Path(__file__).resolve().parent.parent / "data" / "defs"

# (kind, field path, kind the values name). Path steps are separated by dots; "x[]" walks the items
# of list x, "x{}" takes the keys of object x, and "**" is the node plus every node nested in its
# "parts" lists (the body tree).
REFERENCES = [
    ("Rules", "raids.by[].faction", "Factions"),
    ("Customs", "defName", "Factions"),
    ("Customs", "brings[].thing", "Things"),
    ("Customs", "minds[].things[]", "Things"),
    ("Customs", "dress[].thing", "Things"),
    ("Customs", "dress[].stuff", "Things"),
    ("Customs", "holidays[].dress[].thing", "Things"),
    ("Customs", "holidays[].dress[].stuff", "Things"),
    ("Customs", "dead.things[]", "Things"),
    ("Things", "plant.harvestedThingDef", "Things"),
    ("Things", "hold.style", "HoldStyles"),
    ("Things", "mineable.dropDef", "Things"),
    ("Things", "race.body", "Bodies"),
    ("Things", "costs{}", "Things"),
    ("Things", "race.hitboxes", "Hitboxes"),
    ("Things", "race.meatDef", "Things"),
    ("Things", "race.leatherDef", "Things"),
    ("Things", "race.milk.thing", "Things"),
    ("Things", "race.wool.thing", "Things"),
    ("Things", "race.eggs.unfertilizedThing", "Things"),
    ("Genes", "eggs.thing", "Things"),
    ("Things", "race.eggs.fertilizedThing", "Things"),
    ("Things", "hatches.into", "Things"),
    ("Things", "verbs[].defaultProjectile", "Projectiles"),
    ("Things", "apparel.bodyPartGroups[]", "BodyPartGroups"),
    ("Projectiles", "projectile.damageDef", "DamageTypes"),
    ("Projectiles", "explosion.damageDef", "DamageTypes"),
    ("Things", "thrown.projectile", "Projectiles"),
    ("Things", "facility.makes", "Things"),
    ("Things", "facility.cycles.medic.costs{}", "Things"),
    ("Things", "facility.cycles.regenerate.costs{}", "Things"),
    ("Things", "facility.cycles.age.costs{}", "Things"),
    ("Things", "facility.cycles.pleasure.costs{}", "Things"),
    ("Things", "facility.cycles.scan.costs{}", "Things"),
    ("Things", "facility.cycles.implant.costs{}", "Things"),
    ("Things", "facility.drug", "Things"),
    ("Things", "facility.relicItems[]", "Things"),
    ("Hitboxes", "body", "Bodies"),
    ("Recipes", "recipeUsers[]", "Things"),
    ("Recipes", "products{}", "Things"),
    ("Recipes", "mech", "Things"),
    ("Recipes", "workSkill", "Skills"),
    ("Recipes", "ingredients[].items[]", "Things"),
    ("Recipes", "surgery.addsHediff", "Hediffs"),
    ("Recipes", "surgery.ingredient", "Things"),
    ("Recipes", "surgery.part", "BodyParts"),
    ("Hediffs", "addedPart.part", "BodyParts"),
    ("Hediffs", "addedPart.item", "Things"),
    ("Biomes", "wildPlants{}", "Things"),
    ("Biomes", "animals{}", "Things"),
    ("Things", "race.wildBiomes{}", "Biomes"),
    ("Biomes", "weather{}", "Weathers"),
    ("WorldGen", "biomeRules[].biome", "Biomes"),
    ("WorldGen", "waterRules[].biome", "Biomes"),
    ("Bodies", "corePart.**.def", "BodyParts"),
    ("Bodies", "corePart.**.groups[]", "BodyPartGroups"),
    ("WorkTypes", "relevantSkills[]", "Skills"),
    ("Traits", "conflictingTraits[]", "Traits"),
    ("Traits", "disallowedPassions[]", "Skills"),
    ("Traits", "degreeDatas[].skillGains{}", "Skills"),
    ("Backstories", "skillGains{}", "Skills"),
    ("Backstories", "forcedTraits[].trait", "Traits"),
    ("Backstories", "disallowedTraits[]", "Traits"),
    ("DamageTypes", "hediff", "Hediffs"),
    ("DamageTypes", "hediffSolid", "Hediffs"),
    ("Capacities", "parts[].part", "BodyParts"),
    ("Capacities", "limbs.core", "BodyParts"),
    ("Capacities", "limbs.segments[]", "BodyParts"),
    ("Capacities", "limbs.digit", "BodyParts"),
    ("Capacities", "capacityFactors[].capacity", "Capacities"),
    ("Hediffs", "stages[].capacityOffsets{}", "Capacities"),
    ("Hediffs", "stages[].capacityMax{}", "Capacities"),
    ("Scenarios", "startingThings[].thing", "Things"),
    ("Scenarios", "startingThings[].stuff", "Things"),
    ("Scenarios", "nearbyThings[].thing", "Things"),
    ("Scenarios", "scatteredThings[].thing", "Things"),
    ("Scenarios", "colonistKind", "Things"),
    ("Scenarios", "landingPod", "Things"),
    ("Scenarios", "landing", "Landings"),
    ("Landings", "vehicle", "Things"),
    ("Landings", "debris", "Things"),
    ("Factions", "pawnKinds[].kind", "PawnKinds"),
    ("Factions", "visitorKinds[].kind", "PawnKinds"),
    ("Factions", "guardKinds[]", "PawnKinds"),
    ("Factions", "traderGuardKinds[]", "PawnKinds"),
    ("Factions", "traderKinds[]", "PawnKinds"),
    ("Factions", "traders.base[]", "TraderKinds"),
    ("Factions", "traders.caravan[]", "TraderKinds"),
    ("Factions", "traders.orbital[]", "TraderKinds"),
    ("TraderKinds", "stock[].thing", "Things"),
    ("Quests", "faction", "Factions"),
    ("Quests", "foe", "Factions"),
    ("Quests", "trader", "TraderKinds"),
    ("Quests", "incident", "Incidents"),
    ("Quests", "lineage", "Lineages"),
    ("NewcomerTales", "lineage", "Lineages"),
    ("NewcomerTales", "voice", "SoundCues"),
    ("Rules", "hosts[]", "Factions"),
    ("Rules", "races[].lineage", "Lineages"),
    ("Rules", "races.weights{}", "Lineages"),
    ("Rules", "races[].kinds[]", "PawnKinds"),
    ("Rules", "races[].strong[]", "PawnKinds"),
    ("Quests", "rewards[].thing", "Things"),
    ("Quests", "notWhileOwned[]", "Things"),
    ("Quests", "needsResearch", "Research"),
    ("Letters", "notDefs[]", "Hediffs"),
    ("Incidents", "leaves", "Things"),
    ("Incidents", "animals[]", "Things"),
    ("Quests", "after", "Quests"),
    ("Quests", "persona", "Personas"),
    ("Quests", "teaches[]", "Research"),
    ("Personas", "topics[].starts", "Quests"),
    ("Personas", "guide[].quest", "Quests"),
    ("Things", "use.becomes", "Things"),
    ("Quests", "foes[]", "Factions"),
    ("Quests", "places[]", "SiteKinds"),
    ("Quests", "cargo[].thing", "Things"),
    ("Quests", "prizes[].thing", "Things"),
    ("ErrandTwists", "jobs[]", "Quests"),
    ("ErrandTwists", "foes[]", "Factions"),
    ("Rules", "goods[].thing", "Things"),
    ("Quests", "then[]", "Quests"),
    ("Quests", "logs[]", "StoryLogs"),
    ("Quests", "doneLogs[]", "StoryLogs"),
    ("Quests", "steps[].logs[]", "StoryLogs"),
    ("Quests", "steps[].gives", "QuestItems"),
    ("Quests", "steps[].scene", "Scenes"),
    ("Quests", "itemsTurn[].from", "QuestItems"),
    ("Quests", "itemsTurn[].to", "QuestItems"),
    ("Quests", "village.faction", "Factions"),
    ("QuestItems", "quest", "Quests"),
    ("Factions", "chief.kind", "PawnKinds"),
    ("Quests", "steps[].things[]", "Things"),
    ("Quests", "steps[].clues[]", "StoryLogs"),
    ("Quests", "sites[].clues[]", "StoryLogs"),
    ("Quests", "sites[].items[].thing", "Things"),
    ("Quests", "sites[].uses[].thing", "Things"),
    ("Things", "use.scene", "Scenes"),
    ("Scenes", "shots[].lines[].voice", "SoundCues"),
    ("Scenes", "talk.lines[].voice", "SoundCues"),
    ("Scenes", "sounds[].cue", "SoundCues"),
    ("Scenes", "shots[].cues[].sound", "SoundCues"),
    ("Rules", "unlockedBy", "Quests"),
    ("Scenarios", "story", "Quests"),
    ("Incidents", "hediff", "Hediffs"),
    ("Incidents", "faction", "Factions"),
    ("Incidents", "rift.def", "Rifts"),
    ("Rifts", "monsters{}", "Things"),
    ("Rules", "defaultNarrator", "Narrators"),
    ("Rules", "defaultDifficulty", "Difficulties"),
    ("Rules", "minIncidentChanceFactorByNarrator{}", "Narrators"),
    ("Rules", "fighters[].kind", "PawnKinds"),
    ("Rules", "fighters[].from", "Factions"),
    ("PawnKinds", "race", "Things"),
    ("PawnKinds", "weapons[]", "Things"),
    ("PawnKinds", "apparel[].thing", "Things"),
    ("PawnKinds", "apparel[].stuff", "Things"),
    ("PawnKinds", "faction", "Factions"),
    ("PawnKinds", "lootTable", "LootTables"),
    ("LootTables", "items[].thing", "Things"),
    ("LootTables", "stacks.from[].thing", "Things"),
    ("Scenarios", "biome", "Biomes"),
    ("Scenarios", "siteBiomes[]", "Biomes"),
    ("Scenarios", "lineage", "Lineages"),
    ("RecreationActivities", "kind", "RecreationKinds"),
    ("RecreationActivities", "building", "Things"),
    ("Things", "building.joyKind", "RecreationKinds"),
    ("Interactions", "initiatorThought", "Thoughts"),
    ("Interactions", "recipientThought", "Thoughts"),
    ("Interactions", "rejectedThought", "Thoughts"),
    ("Interactions", "acceptedThought", "Thoughts"),
    ("Interactions", "bond", "Bonds"),
    ("Bonds", "deathThought", "Thoughts"),
    ("Rules", "catharsisThought", "Thoughts"),
    ("Research", "techLevel", "TechLevels"),
    ("Talents", "requires{}", "Talents"),
    ("Research", "prerequisites[]", "Research"),
    ("Research", "hiddenPrerequisites[]", "Research"),
    ("Research", "unlocks.Things[]", "Things"),
    ("Research", "unlocks.Recipes[]", "Recipes"),
    ("Research", "unlocks.Terrain[]", "Terrain"),
    ("Scenarios", "colonistPawnKind", "PawnKinds"),
    ("Scenarios", "colonistApparel[].thing", "Things"),
    ("Scenarios", "colonistApparel[].stuff", "Things"),
    ("Outfits", "allowed[]", "Things"),
    ("Outfits", "disallowed[]", "Things"),
    ("Outfits", "looks.women", "LookSets"),
    ("Outfits", "looks.men", "LookSets"),
    ("LookSets", "upper.look", "ClothingLooks"),
    ("LookSets", "lower.look", "ClothingLooks"),
    ("LookSets", "outer.look", "ClothingLooks"),
    ("Lineages", "genes[]", "Genes"),
    ("Genes", "aptitudes{}", "Skills"),
    ("Scenarios", "lineageWeights{}", "Lineages"),
    ("Rules", "rooms[].things[]", "Things"),
    ("Rules", "yard[]", "Things"),
    ("Rules", "weapons[]", "Things"),
    ("Rules", "gearSets[].apparel[].thing", "Things"),
    ("Rules", "gearSets[].apparel[].stuff", "Things"),
    ("Rules", "sides[].faction", "Factions"),
    ("Rules", "sandbagStuff", "Things"),
    ("Rules", "barricadeStuff", "Things"),
    ("Rules", "ruinStuff", "Things"),
    ("Motions", "clip", "MotionTakes"),
    ("Motions", "enter", "MotionTakes"),
    ("Motions", "exit", "MotionTakes"),
    ("Motions", "partner", "MotionTakes"),
    ("Motions", "at[]", "Things"),
    ("Motions", "activities[]", "RecreationActivities"),
    ("Motions", "talks[]", "Interactions"),
    ("Motions", "breaks[]", "MentalBreaks"),
    ("Motions", "variants[]", "Motions"),
]

# Kinds whose defs may carry "researchPrerequisite" (a project name or a list of them). Every project
# it names must list the def under unlocks.<kind>, and every unlocks entry must be named back.
RESEARCH_GATED_KINDS = ("Things", "Recipes", "Terrain")


# Cues the sim plays for an event with no def to name them (Sound.cpp, docs/design/sound.md).
def check_gun_reloads(defs_by_kind):
    """assets/gun_reloads.json (tools/astra_guns/gun_reloads.py, docs/design/reloading.md): its guns, body motions and
    sound cues are the defs' own. Returns the problems and the cues it plays."""
    path = Path(__file__).resolve().parents[1] / "assets" / "gun_reloads.json"
    if not path.exists():
        return [], set()
    book = json.loads(path.read_text(encoding="utf-8"))
    things, cues = defs_by_kind.get("Things", {}), set(defs_by_kind["SoundCues"])
    problems, used = [], {"AG_Mag_Pouch"}
    for name, gun in book["guns"].items():
        if name not in things:
            problems.append(f"gun_reloads.json: '{name}' is no gun")
        used.update(cue for clip in gun["clips"].values() for _, cue in clip.get("sounds", []))
        if "drop" in gun:
            used.update(cue for cue in cues if cue.startswith(f"AG_MagDrop_{gun['drop']}_"))
    problems.extend(f"gun_reloads.json: no sound cue '{cue}'" for cue in sorted(used - cues))
    for name, entry in things.items():
        family = entry[1].get("reloadFamily")
        if family is not None and family not in book["bodies"]:
            problems.append(f"{entry[0]}: '{name}' reloads like '{family}', which gun_reloads.json has no body motion for")
    return problems, used


def mech_sound_cues():
    """Cues assets/mech_sounds.json names (tools/astra_mechs/wire_mechs.py): played by the war machines' actors."""
    path = Path(__file__).resolve().parents[1] / "assets" / "mech_sounds.json"
    names = set()
    art = path.with_name("animal_art.json")  # and the living animals' roars and calls, timed to their clips (`sounds`)
    if art.exists():
        for entry in json.loads(art.read_text(encoding="utf-8"))["imports"]:
            names.update(e["cue"] for e in entry.get("sounds", []))
    if not path.exists():
        return names
    for model in json.loads(path.read_text(encoding="utf-8"))["models"].values():
        names.update(model["states"].values())
        names.update(e["cue"] for e in model["events"])
    return names


EVENT_CUES = {
    # the flurry of blows and the guard (MartialSubsystem.cpp)
    "Flurry_ArmSwish", "Flurry_LegSwish", "Flurry_Punch", "Flurry_Kick", "Flurry_HighKick", "Guard_Raise", "Guard_Hum", "Guard_Hit", "Guard_Break", "Guard_Fade",
    # machines, falls, food, clothes, news (Sound.cpp soundForEvent, docs/design/sound.md "The whole world sounds")
    "Mach_StartUp", "Mach_WindDown", "Mach_OutOfFuel", "Rock_Break", "Foam_Pop", "Body_Fall_Soft", "Body_Fall_Hard", "Body_Fall_Giant",
    "Drug_Pill", "Milk_Pail", "Hide_Shear", "Gear_On", "Gear_Off", "Cloth_On", "Work_Done", "Quest_New", "Quest_Done", "Quest_Failed", "Level_Up",
    "Letter_Threat", "Letter_Bad", "Letter_Good", "Letter_Plain", "Letter_Death",
    # vehicles, trains, wagons, craft, what a body does (UWorldSoundsSubsystem)
    "Tyres_Dirt", "Tyres_Skid", "Vehicle_Bump", "Vehicle_CrashLight", "Vehicle_CrashHeavy", "Vehicle_Mount",
    "Train_Engine_Idle", "Train_Engine_Run", "Train_Wheels", "Train_Horn", "Train_HornFar", "Train_Brake", "Train_AirRelease",
    "Train_Couplers", "Train_Pass", "Train_Doors", "Wagon_Roll", "Wagon_Creak", "Harness_Jingle", "Mount_Shake",
    "Craft_GearDown", "Craft_GearUp", "Craft_Touchdown", "Craft_Ramp", "Craft_FlyBy", "Ship_HullGroan",
    "Land_Soft", "Land_Hard", "Climb_Grip", "Ladder_Step", "Vault", "Water_In", "Water_Out", "Water_Wade", "Swim_Stroke",
    # the interface (UiSounds.cpp watches ImGui, UWorldSoundsSubsystem the player's commands)
    "Ui_Click", "Ui_Back", "Ui_Tab", "Ui_Open", "Ui_Close", "Ui_Toggle", "Ui_Slider", "Ui_Deny", "Ui_Place", "Ui_Mark", "Ui_Cancel",
    "Ui_Order", "Ui_Draft", "Ui_Undraft", "Ui_ItemLift", "Ui_ItemDrop", "Ui_Equip", "Ui_Coin", "Ui_Save", "Talent_Learned",
    # telekinesis (UAbilitySubsystem plays these, docs/design/abilities.md)
    "Focus_Beat", "Focus_Out",  # UFocusTimeSubsystem
    "Mind_Break", "Mind_Hold", "Mind_Loose", "Mind_Strain", "Mind_Throw", "Mind_Thud",
    # Fireball, Thunderbolt and Cone of cold (USpellSubsystem and UFrostSubsystem play these, docs/design/abilities.md); lightning by the sim (Sound.cpp)
    "Spell_FireCharge", "Spell_FireFull", "Spell_FireHold", "Spell_FireThrow", "Spell_FireFly", "Spell_BoltCall", "Spell_BoltHold",
    "Spell_BoltAir", "Spell_Fizzle", "Spell_ColdBreath", "Spell_ColdBlast", "Spell_IceForm", "Spell_IceBreak", "Spell_IceCrack", "Lightning_Strike",
    # knell, frostbolt, starless maw and blink (USpellSubsystem and UArcaneFxSubsystem)
    "Spell_KnellDraw", "Spell_KnellPulse", "Spell_KnellFly", "Spell_KnellHit", "Spell_FrostGrow", "Spell_FrostFull", "Spell_FrostHold", "Spell_FrostThrow", "Spell_FrostFly",
    "Spell_FrostHit", "Spell_MawCall", "Spell_MawOpen", "Spell_MawHold", "Spell_MawBite", "Spell_MawClose", "Spell_BlinkOut", "Spell_BlinkIn",
    # chain lightning and flight (USpellSubsystem, ULevitateSubsystem)
    "Spell_ChainCall", "Spell_ChainStrike", "Spell_ChainShock", "Spell_FlightCall", "Spell_FlightRise", "Spell_FlightHold", "Spell_FlightWarn", "Spell_FlightSink", "Spell_FlightLand",
    # a singularity (USpellSubsystem, UGravitySubsystem)
    "Spell_WellCall", "Spell_WellGather", "Spell_WellOpen", "Spell_WellHold", "Spell_WellCreak", "Spell_WellBuckle", "Spell_WellGrind", "Spell_WellShut",
    # a dimensional door (USpellSubsystem, UPortalSubsystem)
    "Spell_DoorCall", "Spell_DoorGather", "Spell_DoorOpen", "Spell_DoorHold", "Spell_DoorPass", "Spell_DoorShut",
    "Spell_StopCall", "Spell_StopHit", "Spell_StopHold", "Spell_StopLast", "Spell_StopRuns",
    # shockwave, blast wave and dragon's breath (USpellSubsystem, USurgeSubsystem)
    "Spell_ShockRaise", "Spell_ShockBlast", "Spell_RingGather", "Spell_RingBurst", "Spell_BreathIn", "Spell_BreathFire",
    # entangling roots (USpellSubsystem, URootsSubsystem)
    "Spell_RootsCall", "Spell_RootsBurst", "Spell_RootsTighten", "Spell_RootsStrain", "Spell_RootsSnap", "Spell_RootsWither",
    # a meteor (USpellSubsystem, UMeteorSubsystem); its impact is the explosion's own cue
    "Spell_MeteorCall", "Spell_MeteorHeave", "Spell_MeteorFall", "Spell_MeteorClose", "Spell_MeteorPunch", "Spell_MeteorSplash", "Spell_MeteorRain", "Spell_MeteorLump",
    "Spell_MeteorCrackle",
    "Spell_ScreamDraw", "Spell_Scream", "Spell_ScreamGrip",
    # a blizzard (USpellSubsystem, UBlizzardSubsystem)
    "Spell_BlizzardCall", "Spell_BlizzardBreak", "Spell_BlizzardHowl", "Spell_BlizzardHail", "Spell_BlizzardFreeze", "Spell_BlizzardThaw",
    # shadowbolt and frost nova (USpellSubsystem, UArcaneFxSubsystem, UFrostSubsystem); the nova's ice forms, cracks and breaks as any ice does
    "Spell_ShadowCall", "Spell_ShadowHold", "Spell_ShadowThrow", "Spell_ShadowFly", "Spell_ShadowBurst", "Spell_NovaCall", "Spell_NovaBurst",
    # a crushing wave (USpellSubsystem, UWaveSubsystem)
    "Spell_WaveCall", "Spell_WaveRise", "Spell_WaveRoar", "Spell_WaveSlam", "Spell_WaveStrike", "Spell_WaveRun",
    # void rifts (URiftFxSubsystem, docs/design/void-rift.md)
    "Rift_Open", "Rift_Hold", "Rift_Close", "Rift_Climb", "Rift_Grip", "Rift_Rise",
    # the twister spell (USpellSubsystem) and storms (UCycloneSubsystem, docs/design/cyclone.md)
    "Spell_TwisterCall", "Spell_TwisterHold", "Cyclone_TouchDown", "Cyclone_Roar", "Cyclone_Howl",
    # the volcano and lava (ULavaSubsystem, docs/design/volcano.md)
    "Volcano_Rumble", "Volcano_Roar", "Volcano_Blast", "Volcano_Bomb", "Volcano_Crack", "Lava_Flow", "Lava_Steam",
    # looks that hurt (Sound.cpp, docs/design/onlooker.md)
    "Gaze_Aim", "Gaze_Burn", "Gaze_Cold", "Gaze_Shove", "Gaze_Rot", "Gaze_Hit",
    # calling your own horse (UMountCallSubsystem, docs/design/mount-calls.md)
    "Player_Whistle",
    # boats and fishing (UBoatSubsystem plays these, docs/design/boats.md)
    "Boat_Aground", "Boat_Sink", "Fish_Bite", "Fish_Cast", "Fish_Land",
    # the sound smoke test (SmokeTestSound.cpp) plays a rifle shot; Sound.cpp falls back to the pistol shot
    "Shot_Rifle", "Shot_Pistol",
    # glass houses (UGlassHouseSubsystem plays these, docs/design/glass-houses.md)
    "Drip_Loop", "Frame_Bolt", "GlassFrame_Collapse", "Glass_Blade", "Glass_BlastShatter", "Glass_BulletBreak", "Glass_BulletCrack",
    "Glass_Crack", "Glass_Repair", "Glass_SmashLarge", "Glazing_Fit", "Irrigator_Break", "Rain_OnGlass_Loop", "RoofVent_Close",
    "RoofVent_Open", "Shards_Dirt", "Shards_Metal", "Shards_Small", "Shards_Step", "Shards_Stone", "Shards_Wood", "Sprinkler_Loop",
    "MagnetHit_Metal", "MagnetHit_Stone", "MagnetHit_Wood", "MagnetHit_Soft", "MagnetHit_Crate", "Pod_Hatch", "Pod_Fall", "Pod_Thrusters",
    "Pod_Impact", "Meteor_Roar", "Meteor_Impact", "Pod_Reentry", "Pod_SonicBoom",
    "Impact_Armor", "Impact_Building", "Impact_Ground", "Impact_Rock", "Melee_Clang", "Melee_Block", "Parry_Clash", "Parry_Wood", "Parry_Body", "Block_Shield", "Punch", "Dodge", "Alert_Suspicious", "Alert_Spotted",
    "Grenade_Throw", "Grenade_Landed", "Trap_Spring", "Trap_Rearm", "Window_Shatter", "Item_PickUp", "Item_PutDown", "Power_On",
    "Power_Off", "Short_Circuit", "Roof_Collapse", "Fire_Ignite", "Fire_Burning", "Fire_Out", "Alarm", "Raid_Horn",
    "Research_Done", "Work_Mine", "Work_Chop", "Work_Harvest", "Work_Build", "Work_Cook", "Work_Smith", "Work_Craft",
    "Work_Tailor", "Work_Research", "Work_Clean", "Work_Tend", "Work_Stonecut", "Work_Butcher", "Work_Eat",
    "Work_Refuel", "Work_Handle", "Work_Chat", "Work_Extinguish",
    "Voice_LovinCouple", "Voice_LovinFem",  # Unreal, from the Lovin event (soundLovinCue)
    "Voice_TestSpeech",  # Unreal, Developer options "Say a test line" and the newgame smoke (lip sync)
    "Amb_ShipInterior", "Mus_TitleSpace",  # Unreal, the title screen's ship (SoundSubsystem UpdateBeds)
    "Queen_Call",  # MoundNews "queencall" (soundForEvent)
    "Amb_Nest",  # Unreal, the ears inside the insect lair (SoundSubsystem UpdateBeds)
    "Amb_Waterfall",  # Unreal, UWaterfallSubsystem (docs/design/mountains.md)
    "Glide_Open", "Glide_Air", "Glide_Cloth",  # Unreal, UGliderSubsystem (docs/design/gliders.md)
    # MeleeHit by material (soundMeleeCue): weapon wood or steel on flesh, wood, steel or stone
    "Hit_Wood_Flesh", "Hit_Wood_Wood", "Hit_Wood_Steel", "Hit_Wood_Stone",
    "Hit_Sharp_Steel", "Hit_Sharp_Stone", "Hit_Sharp_Wood", "Hit_Sharp_Dirt", "Hit_Blunt_Steel", "Hit_Blunt_Stone", "Hit_Blunt_Wood", "Hit_Blunt_Dirt", "Hit_Blunt_Flesh",
    "Hit_Steel_Flesh", "Hit_Steel_Wood", "Hit_Steel_Steel", "Hit_Steel_Stone",
    "Ui_KillConfirm",  # Unreal, the kill feed on the player's own kill (KillFeedSubsystem.cpp)
    "Player_Died",  # Unreal, the YOU DIED screen (ProtagonistSubsystem.cpp)
    # Impacts by surface (soundImpactCue): bullets and arrows on what they struck; ricochets off stone and steel
    "Impact_Wood", "Impact_Steel", "Impact_Stone", "Impact_Dirt", "Impact_Sand", "Impact_Water", "Impact_Glass",
    "Arrow_Flesh", "Arrow_Wood", "Arrow_Stone", "Arrow_Dirt", "Ricochet", "Pila_Steel", "Pila_Flesh",
    # Blasts by size and their debris, gore when a part comes off, a felled tree (soundForEvent)
    "Explosion_Large", "Explosion_Debris", "Gore_Sever", "Gore_Decap", "Gore_Splat", "Tree_Fall",
    # Work by the job (soundWorkCue): plants cut, soil dug to sow, buildings taken apart, repairs, drills, a bed
    "Work_PlantCut", "Work_Sow", "Work_Deconstruct", "Work_Repair", "Work_Drill", "Bed_Creak", "Work_Blowtorch",
    "Work_Build_Wood", "Work_Build_Steel", "Work_Build_Stone", "Work_Build_Electric", "Work_Build_Furniture",
    "Work_Earthworks", "Work_PlantCut_Small", "Work_PlantCut_Medium", "Work_PlantCut_Large",
    # Steel walls (soundSteelWallCue, Codex Astra 6.3): hits, wrecks; debris landing and groans (Unreal WallHoleSubsystem)
    "SteelWall_Bullet", "SteelWall_Ricochet", "SteelWall_Pierce", "SteelWall_Blunt", "SteelWall_Blade", "SteelWall_Tear",
    "SteelWall_Collapse", "SteelWall_Creak", "SteelDebris_Dirt", "SteelDebris_Stone", "SteelDebris_Metal", "SteelDebris_Wood",
    "SteelDebris_Small",
}


def walk(node, steps):
    """Yields the values at a REFERENCES path."""
    if not steps:
        yield node
        return
    step, rest = steps[0], steps[1:]
    if step == "**":
        stack = [node]
        while stack:
            current = stack.pop()
            yield from walk(current, rest)
            if isinstance(current, dict) and isinstance(current.get("parts"), list):
                stack.extend(current["parts"])
        return
    if not isinstance(node, dict):
        return
    if step.endswith("[]"):
        items = node.get(step[:-2])
        for item in items if isinstance(items, list) else []:
            yield from walk(item, rest)
    elif step.endswith("{}"):
        keys = node.get(step[:-2])
        for key in keys if isinstance(keys, dict) else {}:
            yield from walk(key, rest)
    elif step in node:
        yield from walk(node[step], rest)


def gate_of(kind_defs, name):
    """The def's researchPrerequisite as a list, taken from the nearest ancestor that has one."""
    while name in kind_defs:
        entry = kind_defs[name][1]
        if "researchPrerequisite" in entry:
            value = entry["researchPrerequisite"]
            return [value] if isinstance(value, str) else list(value)
        name = entry.get("parent")
    return []


def check_research_unlocks(defs_by_kind):
    """researchPrerequisite on a def and unlocks on a project must say the same thing."""
    problems = []
    projects = defs_by_kind["Research"]
    listed = set()
    for project, (file, entry) in projects.items():
        for kind, names in (entry.get("unlocks") or {}).items():
            for name in names:
                listed.add((kind, name, project))
    for kind in RESEARCH_GATED_KINDS:
        for name, (file, entry) in defs_by_kind.get(kind, {}).items():
            gate = gate_of(defs_by_kind[kind], name)
            if entry.get("abstract") is True:
                continue
            for project in gate:
                if project not in projects:
                    problems.append(f"{file}: {kind} '{name}' researchPrerequisite names unknown Research def '{project}'")
                elif (kind, name, project) not in listed:
                    problems.append(f"{file}: {kind} '{name}' needs '{project}' but it is not in that project's unlocks")
    for kind, name, project in sorted(listed):
        if project in projects and project not in gate_of(defs_by_kind.get(kind, {}), name):
            problems.append(f"{projects[project][0]}: Research '{project}' unlocks {kind} '{name}' but its researchPrerequisite does not name it")
    return problems


def check_city_races(defs_by_kind):
    """The city's people (CityRules `races`, docs/design/city-districts.md "Who lives here"): districts and races there are."""
    problems = []
    lineages = defs_by_kind.get("Lineages", {})
    for name, (file, entry) in defs_by_kind.get("Rules", {}).items():
        races = entry.get("races")
        if not isinstance(races, dict):
            continue
        scenes = {entry.get("scene"), *entry.get("districts", {})}
        for field in ("humanByDistrict", "moreByDistrict"):
            for scene in sorted(set(races.get(field, {})) - scenes):
                problems.append(f"{file}: Rules '{name}' races.{field} names unknown district '{scene}'")
        for scene, more in races.get("moreByDistrict", {}).items():
            for race in sorted(set(more) - set(lineages)):
                problems.append(f"{file}: Rules '{name}' races.moreByDistrict.{scene} names unknown Lineages def '{race}'")
    city = Path(__file__).resolve().parents[1] / "data" / "city"  # whose stalls stand there, and that they are pieces of the city
    if lineages and (city / "districts.json").exists():
        pieces = json.loads((city / "district_pieces.json").read_text(encoding="utf-8"))["pieces"]
        for piece, row in json.loads((city / "districts.json").read_text(encoding="utf-8")).get("keepers", {}).items():
            if row.get("race") not in lineages:
                problems.append(f"data/city/districts.json: keepers.{piece} is of unknown Lineages def '{row.get('race')}'")
            if piece not in pieces:
                problems.append(f"data/city/districts.json: keepers.{piece} is no piece of district_pieces.json")
    return problems


def check_first_person(defs_by_kind):
    """First person holds (docs/design/first-person.md), made by tools/first_person/make.py: a gun's own def names a gun, its
    two hands and every point have a finger shape, and its reload rows are sevens that start and end at rest. A bow must
    have its own, a gun its own or its reload family's; the rest are held as a rifle or a pistol."""
    problems = []
    holds = defs_by_kind.get("FirstPerson", {})
    things = defs_by_kind.get("Things", {})
    point = lambda v: isinstance(v, list) and len(v) == 3 and all(isinstance(x, (int, float)) for x in v)
    for name, (file, entry) in holds.items():
        where = f"{file}: FirstPerson '{name}'"
        if not name.startswith("FP_") and name not in things:
            problems.append(f"{where} is no weapon and no family (FP_...)")
        shapes = entry.get("shapes", {})
        spots = {"main": entry.get("main"), "off": entry.get("off"), "pouch": entry.get("pouch"), **{f"points.{k}": v for k, v in entry.get("points", {}).items()}}
        for key, spot in spots.items():
            if key == "off" and entry.get("oneHand") and isinstance(spot, dict) and not spot.get("shape"):
                continue  # one hand only: the other hangs down
            if not isinstance(spot, dict) or not all(point(spot.get(k)) for k in ("at", "fingers", "palm")):
                problems.append(f"{where} {key} needs at, fingers and palm: [x, y, z]")
            elif spot.get("shape") and spot["shape"] not in shapes:
                problems.append(f"{where} {key} has no shape '{spot['shape']}'")
        for key, shape in shapes.items():
            if [len(shape.get(k, [])) for k in ("bend", "aside", "thumb")] != [12, 4, 6]:
                problems.append(f"{where} shapes.{key} needs 12 bend, 4 aside and 6 thumb numbers")
            if len(shape.get("sizes", [])) % 26:
                problems.append(f"{where} shapes.{key}.sizes needs rows of 26 numbers (size, move, bend, aside, thumb)")
        for plan, rows in entry.get("reload", {}).items():
            if plan not in ("tactical", "empty", "cycle") or len(rows) % 7:
                problems.append(f"{where} reload.{plan}: rows of 7 numbers for tactical, empty or cycle")
            elif rows and (any(rows[1:7]) or any(rows[-6:]) or rows[::7] != sorted(rows[::7])):
                problems.append(f"{where} reload.{plan} must start and end at rest and go forward")
        steps = entry.get("steps")
        if steps and len(steps.get("hands", [])) != len(steps.get("seconds", [])):
            problems.append(f"{where} steps need as many seconds as hands")
    if holds:
        for name, (file, _) in things.items():
            family = inherited(things, name, "reloadFamily")
            style = (inherited(things, name, "hold") or {}).get("style")
            if name not in holds and (style == "Hold_Bow" or (family and f"FP_{family}" not in holds)):
                problems.append(f"{file}: Things '{name}' has no first person hold: neither its own nor FP_{family}")
    return problems


def check_garment_cuts(defs_by_kind):
    """Every garment a def's visual.cuts names ('+' joins several) must be in assets/makehuman_garments.json."""
    path = Path(__file__).resolve().parent.parent / "assets" / "makehuman_garments.json"
    if not path.exists():
        return []
    garments = {g["name"] for g in json.loads(path.read_text(encoding="utf-8"))["garments"]}
    problems = []
    for kind, kind_defs in defs_by_kind.items():
        for name, (file, entry) in kind_defs.items():
            visual = entry.get("visual")
            cuts = visual.get("cuts") if isinstance(visual, dict) else None
            tear = visual.get("tear") if isinstance(visual, dict) else None
            if tear is not None and tear not in ("Woven", "Knit", "Leather", "Plate"):  # how it tears (PawnTearOf)
                problems.append(f"{file}: {kind} '{name}' visual.tear must be Woven, Knit, Leather or Plate")
            if cuts is None:
                continue
            if not isinstance(cuts, list) or not all(isinstance(c, str) and c for c in cuts):
                problems.append(f"{file}: {kind} '{name}' visual.cuts must be a list of garment names")
                continue
            for cut in cuts:
                for garment in cut.split("+"):
                    if garment not in garments:
                        problems.append(f"{file}: {kind} '{name}' visual.cuts names unknown garment '{garment}'")
    return problems


def check_sound_cues(defs_by_kind):
    """Every cue a def names under visual.sound must be a SoundCues def; returns the problems and the cues used."""
    problems = []
    cues = defs_by_kind.get("SoundCues", {})
    used = set()
    for kind, kind_defs in defs_by_kind.items():
        for name, (file, entry) in kind_defs.items():
            visual = entry.get("visual")
            sound = visual.get("sound") if isinstance(visual, dict) else None
            if sound is None:
                continue
            if not isinstance(sound, dict):
                problems.append(f"{file}: {kind} '{name}' visual.sound must be an object of slot: cue")
                continue
            for slot, cue in sound.items():
                if slot == "material":  # what it sounds like when struck or striking (melee by material)
                    if cue not in ("Wood", "Steel", "Stone", "Flesh"):
                        problems.append(f"{file}: {kind} '{name}' visual.sound.material must be Wood, Steel, Stone or Flesh")
                    continue
                if slot == "impactSet":  # the family of impact cues a projectile uses (soundImpactCue)
                    if cue not in ("Impact", "Arrow", "Pila"):
                        problems.append(f"{file}: {kind} '{name}' visual.sound.impactSet must be Impact, Arrow or Pila")
                    continue
                if slot == "feet":  # what kind of foot it walks on (soundFeetCue): Step_<feet>, or its _Hard and _Soft
                    if cue != "None" and f"Step_{cue}" not in cues and not {f"Step_{cue}_Hard", f"Step_{cue}_Soft"} <= set(cues):
                        problems.append(f"{file}: {kind} '{name}' visual.sound.feet has no Step_{cue} cue")
                    used.update({f"Step_{cue}", f"Step_{cue}_Hard", f"Step_{cue}_Soft"})
                    continue
                if cue == "":  # an empty slot clears what the parent gives (a bow throws no spent case)
                    continue
                if isinstance(cue, list):  # best first: the first that exists plays, so some may be missing
                    known = [c for c in cue if isinstance(c, str) and c in cues]
                    used.update(known)
                    if not all(isinstance(c, str) for c in cue) or not known and slot != "effort":
                        problems.append(f"{file}: {kind} '{name}' visual.sound.{slot} lists no SoundCues def that exists")
                    continue
                if not isinstance(cue, str) or cue not in cues:
                    problems.append(f"{file}: {kind} '{name}' visual.sound.{slot} names unknown SoundCues def '{cue}'")
                else:
                    used.add(cue)
    for name, (file, entry) in defs_by_kind.get("Letters", {}).items():  # a letter with a sound of its own (soundLetterCue)
        cue = entry.get("sound", "none")
        if cue != "none" and cue not in cues:
            problems.append(f"{file}: Letters '{name}' sound names unknown SoundCues def '{cue}'")
        used.add(cue)
    # A recipe's finishing sound (doneSound: the star port's machines, Sound.cpp RecipeDone).
    for name, (file, entry) in defs_by_kind.get("Recipes", {}).items():
        cue = entry.get("doneSound")
        if cue is None:
            continue
        if not isinstance(cue, str) or cue not in cues:
            problems.append(f"{file}: Recipes '{name}' doneSound names unknown SoundCues def '{cue}'")
        else:
            used.add(cue)
    # A talent move's sound (move.sound, Sound.cpp TalentMoveUsed).
    for name, (file, entry) in defs_by_kind.get("Talents", {}).items():
        cue = (entry.get("move") or entry.get("toggle") or {}).get("sound")
        if cue is None:
            continue
        if cue not in cues:
            problems.append(f"{file}: Talents '{name}' move.sound names unknown SoundCues def '{cue}'")
        else:
            used.add(cue)
    # What is used with a key has a slot of the action bar to start in, each its own (ActionBar.h kBarSlots).
    homes = {}
    for name, (file, entry) in defs_by_kind.get("Abilities", {}).items():
        if "cooldown" in entry and "cooldown" not in entry.get("source", ""):
            problems.append(f"{file}: ability '{name}' has a 'cooldown' its source doesn't name: without one it waits by its mana (AbilityRules dearFrom)")
    for kind in ("Talents", "Abilities"):
        for name, (file, entry) in defs_by_kind.get(kind, {}).items():
            home = entry.get("bar")
            if home is None:
                if kind == "Abilities" or "move" in entry or "toggle" in entry:
                    problems.append(f"{file}: {kind} '{name}' is used with a key and needs a 'bar' slot")
                continue
            if not isinstance(home, int) or not 1 <= home <= 36:
                problems.append(f"{file}: {kind} '{name}' bar must be a slot from 1 to 36")
            elif home in homes:
                problems.append(f"{file}: {kind} '{name}' has the bar slot of '{homes[home]}'")
            homes[home] = name
    # The living soundscape's layers and calls (docs/design/soundscape.md).
    for name, (file, entry) in defs_by_kind.get("Rules", {}).items():
        if name != "Soundscape":
            continue
        for rule in entry.get("layers", []) + entry.get("calls", []):
            if rule.get("cue") not in cues:
                problems.append(f"{file}: Soundscape '{rule.get('id')}' names unknown SoundCues def '{rule.get('cue')}'")
            else:
                used.add(rule["cue"])
    # The voices of the races (docs/design/voices.md, soundRaceCue): a Voices def has its lineage's name, and its cues follow
    # from both. The Guess's cues wait for the Guess (docs/design/party-line.md).
    lineages = defs_by_kind.get("Lineages", {})
    voices = defs_by_kind.get("Voices", {})
    variants = {v for _, entry in voices.values() for v in entry.get("variants", [])}
    for v in sorted(variants - set(voices)):
        problems.append(f"Voices: variants name unknown Voices def '{v}'")
    for name, (file, entry) in voices.items():
        if entry.get("abstract"):
            continue
        if name not in lineages and name not in variants:
            problems.append(f"{file}: Voices '{name}' is neither the name of a Lineages def nor a variant of one that is")
        used.update(cue for cue in cues if re.fullmatch(rf"Voice_{name}_[FM]_(Hurt|Pain|Death|Downed|Anger|Fear|Attack|Strong|Vicious|Block|Plead|Last|Strain|Relief)", cue))
    for name, (file, entry) in lineages.items():
        if entry.get("voice") is not None and entry["voice"] not in defs_by_kind.get("Voices", {}):
            problems.append(f"{file}: Lineages '{name}' voice names unknown Voices def '{entry['voice']}'")
    used.update(cue for cue in cues if cue.startswith("Guess_"))
    for name, (file, entry) in cues.items():
        far = entry.get("far")
        if far is not None:  # the distant layer a shot or a blast turns into (sound.md "Distance layers")
            if far not in cues:
                problems.append(f"{file}: SoundCues '{name}' far names unknown SoundCues def '{far}'")
            elif not isinstance(entry.get("farFrom"), (int, float)) or entry["farFrom"] <= 0:
                problems.append(f"{file}: SoundCues '{name}' with far needs farFrom (metres)")
            else:
                used.add(far)
        also = entry.get("alsoPlays")
        if also is not None:  # a second cue started with this one (a shot's outdoor tail)
            if also not in cues:
                problems.append(f"{file}: SoundCues '{name}' alsoPlays names unknown SoundCues def '{also}'")
            else:
                used.add(also)
        tone = entry.get("tone")
        if not isinstance(tone, dict) or tone.get("wave") not in ("sine", "square", "saw", "noise") or not tone.get("hz") or not tone.get("seconds"):
            problems.append(f"{file}: SoundCues '{name}' needs tone {{wave, hz, seconds}}")
        volume = entry.get("volume")
        if entry.get("loop") not in (True, False) or not isinstance(volume, (int, float)) or not 0 < volume <= 1 or entry.get("priority") not in (0, 1, 2, 3):
            problems.append(f"{file}: SoundCues '{name}' needs loop, volume (0 to 1) and priority (0 to 3)")
    return problems, used


def tunable_numbers(value, path=""):
    """Every number of a def with its dotted path, as Def::numbers gives them."""
    if isinstance(value, bool):
        return
    if isinstance(value, (int, float)):
        yield path
    elif isinstance(value, (dict, list)):
        for key, one in value.items() if isinstance(value, dict) else enumerate(value):
            yield from tunable_numbers(one, f"{path}.{key}" if path else str(key))


# What gives an ability in the sim its numbers: a Rules def asked for in one of these files belongs in the master menu.
SPELL_SOURCES = re.compile(r'idsOfKind\("(Abilities|Talents|Powers|Rifts)"\)|AbilityKind::|AbilityTuning\.h"|TunedDefs|sourceDef = defs_\.idOf\("Abilities"')
RULES_ASKED = re.compile(r'find\("Rules", "(\w+)"\)')


def check_ability_menu(defs_by_kind, sources=None):
    """The master menu (docs/design/ability-tuning.md) holds every number of every spell, move, power and talent, each with a name a player
    understands, and every Rules def their code reads. That each number also does something is AbilityMenuTests.cpp's to say."""
    file, menu = defs_by_kind.get("Rules", {}).get("AbilityTuning", (None, None))
    if menu is None:
        return []
    problems = []
    rules = defs_by_kind["Rules"]
    names = menu.get("names", {})
    listed = menu.get("rules", [])
    left_out = menu.get("notRules", {})
    for name in [*listed, *left_out]:
        if name not in rules:
            problems.append(f"{file}: the master menu names Rules '{name}', which doesn't exist")
    entries = [(kind, name) for kind in ("Abilities", "Talents", "Powers", "Rifts") for name in defs_by_kind.get(kind, {})]
    for kind, name in entries + [("Rules", name) for name in listed if name in rules]:
        its_file, entry = defs_by_kind[kind][name]
        for path in tunable_numbers(entry):
            parts = [p for p in path.split(".") if not p.isdigit()]
            if path in ("slot", "bar", "column", "row") or parts[0] == "requires":
                continue
            if parts[-1] in ("value", "min", "max") and len(parts) > 1:
                home = entry
                for p in parts[:-1]:
                    home = home.get(p, {}) if isinstance(home, dict) else {}
                if isinstance(home, dict) and home.get("name"):
                    continue
            if parts[-1] not in names and f"{name}/{parts[-1]}" not in names:
                problems.append(f"{its_file}: {kind} '{name}' has the number '{path}', which the master menu has no name for: add "
                                f"'{parts[-1]}' to names in data/defs/Rules/AbilityTuning.json")
    if sources is None:
        folder = Path(__file__).resolve().parents[1] / "game/Plugins/ColonySim/Source/ColonySim"
        sources = {f.name: f.read_text(encoding="utf-8") for f in sorted(folder.glob("Private/*.cpp"))}
    for source, text in sources.items():
        if source == "Sim.cpp" or not SPELL_SOURCES.search(text):  # Sim.cpp puts all of the game together
            continue
        for name in sorted(set(RULES_ASKED.findall(text))):
            if name in rules and name not in listed and name not in left_out and name != "AbilityTuning":
                problems.append(f"{source}: spells take numbers from Rules '{name}', which isn't in the master menu: add it to rules in "
                                "data/defs/Rules/AbilityTuning.json (or to notRules with the reason)")
    return problems


def check_hold_styles(defs_by_kind):
    """Hold styles (docs/design/weapon-hold.md): grip, hand and hands are known words, points are [x, y, z], a two-handed
    style has an off point, and attackStyle is a MeleeRules.styleAttacks list."""
    problems = []
    rules = defs_by_kind.get("Rules", {}).get("MeleeRules")
    attack_styles = set((rules[1].get("styleAttacks") or {}).keys()) if rules else set()
    point = lambda v: isinstance(v, list) and len(v) == 3 and all(isinstance(x, (int, float)) for x in v)
    place_keys = ("ready", "aim", "block", "fpReady", "fpAim", "fpBlock", "shieldReady", "shieldBlock", "rest")

    def check_places(where, places):
        # Where the weapon is held: {anchor, point, at, turn} per state (docs/design/weapon-hold.md).
        if not isinstance(places, dict):
            problems.append(f"{where} places must be an object")
            return
        for key, place in places.items():
            if key not in place_keys:
                problems.append(f"{where} places.{key} is not one of {', '.join(place_keys)}")
            elif not isinstance(place, dict) or not point(place.get("at")):
                problems.append(f"{where} places.{key} needs at: [x, y, z]")
            else:
                if place.get("anchor", "Chest") not in ("Chest", "Head", "View", "Shoulder", "Underarm"):
                    problems.append(f"{where} places.{key} anchor must be Chest, Head, View, Shoulder or Underarm")
                if "under" in place and (place.get("anchor") != "Underarm" or not point(place["under"])):
                    problems.append(f"{where} places.{key} under: [x, y, z] goes only with anchor Underarm")
                if place.get("point", "Main") not in ("Main", "Sight", "Stock"):
                    problems.append(f"{where} places.{key} point must be Main, Sight or Stock")
                if "turn" in place and not point(place["turn"]):
                    problems.append(f"{where} places.{key} turn must be [pitch, yaw, roll]")
                if key.startswith("fp") != (place.get("anchor", "Chest") == "View"):
                    problems.append(f"{where} places.{key}: first-person places use anchor View, third-person ones Chest or Head")

    for name, (file, entry) in defs_by_kind.get("HoldStyles", {}).items():
        if "places" in entry:
            check_places(f"{file}: HoldStyles '{name}'", entry["places"])
        for key in ("support", "offTurn"):
            if key in entry and not point(entry[key]):
                problems.append(f"{file}: HoldStyles '{name}' {key} must be [x, y, z]")
        if entry.get("grip", "Blade") not in ("None", "Blade", "Gun", "Bow", "Shield", "Pole"):
            problems.append(f"{file}: HoldStyles '{name}' grip must be None, Blade, Gun, Bow, Shield or Pole")
        if entry.get("hand", "Right") not in ("Right", "Left"):
            problems.append(f"{file}: HoldStyles '{name}' hand must be Right or Left")
        if entry.get("hands", 1) not in (0, 1, 2):
            problems.append(f"{file}: HoldStyles '{name}' hands must be 0, 1 or 2")
        for key in ("main", "off"):
            if key in entry and not point(entry[key]):
                problems.append(f"{file}: HoldStyles '{name}' {key} must be [x, y, z]")
        if entry.get("hands", 1) == 2 and entry.get("grip") != "Bow" and "off" not in entry:
            problems.append(f"{file}: HoldStyles '{name}' is two-handed and needs an off point")
        style = entry.get("attackStyle", "")
        if style and attack_styles and style not in attack_styles:
            problems.append(f"{file}: HoldStyles '{name}' attackStyle '{style}' is not a MeleeRules.styleAttacks list")
    for name, (file, entry) in defs_by_kind.get("Things", {}).items():
        hold = entry.get("hold")
        if hold is None:
            continue
        if not isinstance(hold, dict) or "style" not in hold:
            problems.append(f"{file}: Things '{name}' hold needs a style")
            continue
        for key in ("main", "off", "support", "offTurn"):
            if key in hold and not point(hold[key]):
                problems.append(f"{file}: Things '{name}' hold.{key} must be [x, y, z]")
        if "offRollFree" in hold and not (isinstance(hold["offRollFree"], (int, float)) and 0 <= hold["offRollFree"] <= 180):
            problems.append(f"{file}: Things '{name}' hold.offRollFree must be degrees, 0 to 180")
        if "places" in hold:
            check_places(f"{file}: Things '{name}' hold", hold["places"])
    return problems


def solids_resolved(kind_defs, name, field_path):
    """A field of a def, following its parents (a child's own value wins)."""
    seen = set()
    while name in kind_defs and name not in seen:
        seen.add(name)
        node = kind_defs[name][1]
        for step in field_path.split("."):
            node = node.get(step) if isinstance(node, dict) else None
        if node is not None:
            return node
        name = kind_defs[name][1].get("parent")
    return None


def check_solid_shapes(defs_by_kind):
    """docs/design/solids.md: every Solids def names a Things def and has sound hulls; every building with a model of its own
    has a Solids def (its measured shape), so a new model is never left with only a rough box for walkers."""
    things = defs_by_kind.get("Things", {})
    solids = defs_by_kind.get("Solids", {})
    problems = []
    for name, (file, entry) in solids.items():
        if name not in things:
            problems.append(f"{file}: Solids '{name}' names no Things def")
            continue
        source = entry.get("source", "mesh")
        if source not in ("mesh", "parts", "box", "none"):
            problems.append(f"{file}: Solids '{name}' source must be mesh, parts, box or none")
        hulls = entry.get("hulls", [])
        if source == "mesh" and (not isinstance(hulls, list) or not hulls):
            problems.append(f"{file}: Solids '{name}' from a mesh needs hulls")
            continue
        for i, hull in enumerate(hulls if isinstance(hulls, list) else []):
            if not isinstance(hull, list) or len(hull) < 12 or len(hull) % 3 or not all(isinstance(v, (int, float)) for v in hull):
                problems.append(f"{file}: Solids '{name}' hull {i} must be x, y, z corners (at least 4)")
    for name, (file, entry) in things.items():
        if entry.get("abstract") is True or name in solids:
            continue
        if solids_resolved(things, name, "category") != "Building" or not solids_resolved(things, name, "visual.mesh"):
            continue
        if solids_resolved(things, name, "thingClass") == "Building_Door" or solids_resolved(things, name, "visual.drawnBy"):
            continue
        if solids_resolved(things, name, "building.solid") is False or solids_resolved(things, name, "passability") == "Impassable":
            continue  # no shape for walkers (an Impassable thing blocks its whole cells already)
        if any(solids_resolved(things, name, f) for f in ("building.bridge", "building.climb", "building.fence", "trap", "building.floorPlan")):
            continue
        problems.append(f"{file}: Things '{name}' has a model but no Solids def: measure it on the PC with "
                        f"-run=SolidShapes -Only={name} -Out=<repo>/data/defs/Solids/Solids.json (docs/design/solids.md), "
                        f"or give it building.solid: false")
    return problems


# The Build menu has six rows of two buttons: Orders, Zone and ten categories (sneed 2026-12-25).
MENU_CATEGORIES = 10
# A Things file with at least this many pieces, most of them used by one blueprint, is a pre-made building's kit.
KIT_PIECES = 10


def inherited(kind_defs, name, field):
    """The field of a def, or of the nearest parent that has it."""
    seen = set()
    while name in kind_defs and name not in seen:
        seen.add(name)
        entry = kind_defs[name][1]
        if field in entry:
            return entry[field]
        name = entry.get("parent")
    return None


TALK_SHOTS = {"over", "close", "medium", "two", "wide", "listener"}
TALK_WHEN = {"last", "turn", "again", "peak", "question", "toyou"}
TALK_TECHNIQUE = {"name", "look", "use", "listener", "moods", "answers", "when", "voice", "shot", "tight", "push", "rise", "roll", "shake", "lead", "lens",
                  "lensMost", "fstop", "stretch", "seconds", "early", "hold", "gap", "most"}


def check_talks(defs_by_kind):
    """A talk (docs/design/scenes.md "Talks") names speakers, people, moods and shots that exist, and the player's character never speaks.

    The same as talkProblems() in TalkScene.cpp, so that whoever writes a talk hears of it without building the game."""
    problems = []
    rules_path, rules = defs_by_kind.get("Rules", {}).get("TalkScenes", (None, {}))
    moods = set(rules.get("moods", {}))
    techniques = rules.get("techniques", [])
    for technique in techniques:  # a word nobody knows would only mean that it is never used
        wrong = set(technique) - TALK_TECHNIQUE
        wrong |= (set(technique.get("moods", [])) | set(technique.get("answers", []))) - moods
        wrong |= set(technique.get("when", [])) - TALK_WHEN
        wrong |= {technique.get("shot", "over")} - (TALK_SHOTS - {"listener"})
        if not technique.get("name") or technique["name"] in TALK_SHOTS:
            wrong.add("its name")
        if wrong:
            problems.append(f"{rules_path}: camera technique '{technique.get('name')}' has what there isn't: {', '.join(sorted(wrong))}")
    for path, scene in defs_by_kind.get("Scenes", {}).values():
        talk = scene.get("talk")
        if talk is None:
            continue
        people = talk.get("people", [])
        shots = TALK_SHOTS | {t.get("name") for t in techniques} | {shot.get("name") for shot in scene.get("shots", [])}

        def tell(what, path=path, name=scene.get("defName")):
            problems.append(f"{path}: Scenes '{name}' {what}")

        if not people:
            tell("has a talk with no people")
        if not talk.get("lines"):
            tell("has a talk with no lines")
        for person in people:
            if person not in scene.get("speakers", {}):
                tell(f"has '{person}' in talk.people, who is not in speakers")
        for line in talk.get("lines", []):
            text = line.get("text", "")
            said = f'"{text[:24]}"'
            if line.get("who") not in scene.get("speakers", {}):
                tell(f"{said} is said by '{line.get('who')}', who is not in speakers")
            if people and line.get("who") == people[0]:
                tell(f"{said} is said by the player's character, who never speaks")
            if "to" in line and line["to"] not in people:
                tell(f"{said} is said to '{line['to']}', who is not in talk.people")
            for key in ("mood", "answer"):
                if key in line and line[key] not in moods:
                    tell(f"{said}: {key} '{line[key]}' is not one of Rules/TalkScenes moods")
            if "shot" in line and line["shot"] not in shots:
                tell(f"{said}: shot '{line['shot']}' is not one of {', '.join(sorted(TALK_SHOTS))}, a camera technique or the scene's own")
            if line.get("seconds", 0) > 0 and len(text) > line["seconds"] * 19:
                tell(f"{said} is too long to read in {line['seconds']} s")
    return problems


def check_drafts(defs_by_kind):
    """A chapter whose words are still drafts (`draft` on a log, "DRAFT:" in a line) stays `held`: nobody ever plays it."""
    logs = {d["defName"] for _, d in defs_by_kind.get("StoryLogs", {}).values() if d.get("draft")}
    persona = {}
    for _, d in defs_by_kind.get("Personas", {}).values():
        for q in d.get("guide", []):
            persona.setdefault(q.get("quest"), []).extend(q.get("steps", []))
    problems = []
    for _, quest in defs_by_kind.get("Quests", {}).values():
        used = {log for step in quest.get("steps", []) if isinstance(step, dict) for log in step.get("logs", [])} & logs
        said = [t for t in persona.get(quest["defName"], []) + [str(quest.get("text", "")), str(quest.get("doneText", ""))] if "DRAFT:" in t]
        if (used or said) and not quest.get("held"):
            problems.append(f"Quests '{quest['defName']}' is not held, but {len(used)} of its logs and {len(said)} of its lines are still drafts")
    return problems


def check_build_menu(defs_by_kind, blueprints):
    """Pieces of pre-made buildings are only in Blueprints, never in the Build menu (docs/design/build-menu.md).

    A category that isn't in ConstructionRules architectCategories hides its pieces from the menu, so such a piece must
    be in a blueprint (else nobody can build it), and a kit's file may not mix pieces of the menu with the blueprint's."""
    problems = []
    rules = next(((path, entry) for path, entry in defs_by_kind.get("Rules", {}).values() if "architectCategories" in entry), None)
    if rules is None:
        return problems
    path, entry = rules
    menu = entry["architectCategories"]
    if len(menu) > MENU_CATEGORIES:
        problems.append(f"{path}: {len(menu)} architectCategories, but the Build menu has room for {MENU_CATEGORIES} "
                        "(put the new things in a category there is)")
    used_in = {}
    for file in sorted(blueprints.glob("*.json")):
        for part in json.loads(file.read_text(encoding="utf-8")).get("parts", []):
            used_in.setdefault(part["def"], set()).add(file.name)
            finish_of = (defs_by_kind.get("Things", {}).get(part["def"]) or (None, {}))[1]
            if "finish" in finish_of.get("visual", {}):      # the same piece in other materials
                used_in.setdefault(finish_of["parent"], set()).add(file.name)
    for kind in ("Things", "Terrain"):
        kind_defs = defs_by_kind.get(kind, {})
        by_file = {}
        for name, (file, piece) in kind_defs.items():
            category = inherited(kind_defs, name, "designationCategory")
            if category and piece.get("abstract") is not True:
                by_file.setdefault(file, []).append((name, category))
        for file, pieces in by_file.items():
            for name, category in pieces:
                if category not in menu and name not in used_in:
                    problems.append(f"{file}: {kind} '{name}' can't be built: its category '{category}' isn't on the Build menu "
                                    "and no blueprint in data/blueprints uses it")
            for blueprint in sorted({b for name, _ in pieces for b in used_in.get(name, ())}):
                share = sum(blueprint in used_in.get(name, ()) for name, _ in pieces)
                if len(pieces) < KIT_PIECES or share * 2 <= len(pieces):
                    continue
                for name, category in pieces:
                    if category in menu:
                        problems.append(f"{file}: {kind} '{name}' is in the kit of {blueprint} but on the Build menu under "
                                        f"'{category}': give it the kit's own category, which is not in architectCategories")
    return problems


def check_shoulders(root):
    """No recorded move, old or new, leaves the shoulders hunched or sunk (sneed 2027-01-01): every clip of assets/animations.json has been
    through tools/mocap/shoulder_check.py --write, with the very numbers the game's rule has now."""
    path = root / "assets" / "shoulders_checked.json"
    header = root / "game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/ShoulderHang.h"
    if not path.is_file() or not header.is_file():
        return []
    checked = json.loads(path.read_text(encoding="utf-8"))
    now = {k: float(v) for k, v in re.findall(r"double (free|full|low|high|sunk|soft|kept) = (-?[0-9.]+);", header.read_text(encoding="utf-8"))}
    out = []
    if now != checked["rule"]:
        out.append(f"assets/shoulders_checked.json: the shoulder rule changed ({checked['rule']} is now {now}): same numbers in tools/melee/shoulders.py, then run tools/mocap/shoulder_check.py --write")
    for clip in json.loads((root / "assets" / "animations.json").read_text(encoding="utf-8"))["clips"]:
        name = clip["name"]
        if name in checked["onlyOnPc"]:
            continue
        if name not in checked["clips"]:
            out.append(f"assets/animations.json: nobody looked at the shoulders of '{name}': tools/mocap/pair/extract.py, then tools/mocap/shoulder_check.py {name} --write")
        elif not checked["clips"][name]["passed"]:
            out.append(f"assets/animations.json: '{name}' leaves a shoulder too high or too low (tools/mocap/shoulder_check.py {name})")
    return out


def main() -> int:
    problems = []
    defs_by_kind = {}
    for path in sorted(ROOT.rglob("*.json")):
        kind = path.relative_to(ROOT).parts[0]
        try:
            entries = json.loads(path.read_text(encoding="utf-8"))
        except json.JSONDecodeError as err:
            problems.append(f"{path}: invalid JSON: {err}")
            continue
        if not isinstance(entries, list):
            problems.append(f"{path}: must be a JSON array of defs")
            continue
        kind_defs = defs_by_kind.setdefault(kind, {})
        for i, entry in enumerate(entries):
            name = entry.get("defName") if isinstance(entry, dict) else None
            if not isinstance(name, str) or not name:
                problems.append(f"{path}: entry {i} has no defName")
                continue
            if name in kind_defs:
                problems.append(f"{path}: duplicate {kind} defName '{name}' (also in {kind_defs[name][0]})")
                continue
            kind_defs[name] = (path, entry)

    for kind, kind_defs in defs_by_kind.items():
        for name, (path, entry) in kind_defs.items():
            seen = {name}
            parent = entry.get("parent")
            while parent is not None:
                if parent not in kind_defs:
                    problems.append(f"{path}: {kind} '{name}' has unknown parent '{parent}'")
                    break
                if parent in seen:
                    problems.append(f"{path}: {kind} '{name}' has a parent cycle through '{parent}'")
                    break
                seen.add(parent)
                parent = kind_defs[parent][1].get("parent")

    for kind, path, target in REFERENCES:
        if not CHECK_REFERENCES or kind not in defs_by_kind or target not in defs_by_kind:
            continue
        targets = defs_by_kind[target]
        for name, (file, entry) in defs_by_kind[kind].items():
            for value in walk(entry, path.split(".")):
                if not isinstance(value, str) or value not in targets:
                    problems.append(f"{file}: {kind} '{name}' {path} names unknown {target} def '{value}'")
                elif targets[value][1].get("abstract") is True:
                    problems.append(f"{file}: {kind} '{name}' {path} names abstract {target} def '{value}'")

    if CHECK_REFERENCES and "Research" in defs_by_kind:
        problems.extend(check_research_unlocks(defs_by_kind))

    if CHECK_REFERENCES and "TraderKinds" in defs_by_kind:  # the whole game's content, not a test's few defs
        problems.extend(check_sources.dead_ends(defs_by_kind))
        problems.extend(check_recipes.problems(defs_by_kind))

    if CHECK_REFERENCES and "HoldStyles" in defs_by_kind:
        problems.extend(check_hold_styles(defs_by_kind))
        problems.extend(check_first_person(defs_by_kind))
        problems.extend(check_city_races(defs_by_kind))
        problems.extend(check_garment_cuts(defs_by_kind))

    if CHECK_REFERENCES and "Solids" in defs_by_kind:
        problems.extend(check_solid_shapes(defs_by_kind))

    if CHECK_REFERENCES and "Rules" in defs_by_kind:
        problems.extend(check_drafts(defs_by_kind))
        problems.extend(check_build_menu(defs_by_kind, ROOT.parent / "blueprints"))
        problems.extend(check_ability_menu(defs_by_kind))
        problems.extend(check_talks(defs_by_kind))

    if CHECK_REFERENCES and "SoundCues" in defs_by_kind:
        sound_problems, used = check_sound_cues(defs_by_kind)
        problems.extend(sound_problems)
        used = used | mech_sound_cues()  # the war machines' clip and state sounds (Unreal plays them)
        reload_problems, reload_cues = check_gun_reloads(defs_by_kind)
        problems.extend(reload_problems)
        used = used | reload_cues
        for _, scene in defs_by_kind.get("Scenes", {}).values():  # filmed scenes (docs/design/scenes.md)
            for path in ("sounds[].cue", "shots[].cues[].sound", "shots[].lines[].voice", "talk.lines[].voice"):
                used = used | set(walk(scene, path.split(".")))
        for _, rule in defs_by_kind.get("Rules", {}).values():  # executions: each moment's sounds (docs/design/executions.md)
            for moment, cues in (rule.get("sounds") if isinstance(rule.get("sounds"), dict) else {}).items():
                if not isinstance(cues, list):
                    continue
                used = used | set(cues)
                problems.extend(f"rule '{rule.get('defName')}': sounds.{moment} names unknown SoundCues def '{c}'" for c in cues if c not in defs_by_kind["SoundCues"])
        for name in sorted(set(defs_by_kind["SoundCues"]) - used - EVENT_CUES):
            problems.append(f"{defs_by_kind['SoundCues'][name][0]}: SoundCues '{name}' is used by no def and no event")

    if CHECK_REFERENCES and "Motions" in defs_by_kind:
        problems.extend(check_shoulders(ROOT.parent.parent))

    for problem in problems:
        print(problem)
    count = sum(len(d) for d in defs_by_kind.values())
    print(f"{count} defs checked, {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
