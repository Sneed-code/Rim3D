# Naming: our names for RimWorld's

_Started 2026-10-25. The setting is in [lore.md](lore.md)._

Rim3D plays like RimWorld but has its own setting, so RimWorld's **proper names and made-up words**
get our own names. **Plain words stay as they are**: steel, wood, silver, component, medicine, wall,
door, bed, rifle, sniper rifle, revolver, flak vest, cut, gunshot, shooting, mining, traits like
tough or night owl, and pirates. RimWorld's mechanics and numbers are not affected.

**Where names live.** Names the player sees live in data files (`label` in `data/defs/`), so a
rename is a data change. `defName`s use our names too, so code and data read the same way.
This page is also read by machines: the RimWorld importer (`tools/rimworld_import.py`, via
`tools/naming.py`) reads every table row under "Applied" that has a RimWorld defName and our defName,
and renames those defs (and every reference to them) in what it writes, so imported data comes out
with our names. Keep the four-column table shape; `tools/tests/test_naming.py` checks it parses.

**Adding a name.** Pick a name that fits [lore.md](lore.md), add a row here, then use it in data and
code. Old decision records in `docs/decisions/` keep the
names they were written with.

## Applied: the setting's names

These are the names of the story: peoples, enemies, factions, places, narrators and the words for
RimWorld's lore systems. `RimWorld defName` is the name in RimWorld's files where there is one.

### Peoples (RimWorld's xenotypes, here "lineages")

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| xenotype | | lineage | |
| baseliner | `Baseliner` | baseline | `Baseline` |
| Impid | `Impid` | Emberkin | `Emberkin` |
| Sanguophage | `Sanguophage` | Vesper | `Vesper` |
| Hussar | `Hussar` | Warbred | `Warbred` |
| Yttakin | `Yttakin` | Frostkin | `Frostkin` |
| Waster | `Waster` | Ashborn | `Ashborn` |
| Dirtmole | `Dirtmole` | Delver | `Delver` |
| Genie | `Genie` | Savant | `Savant` |
| Highmate | `Highmate` | Charmer | `Charmer` |
| Pigskin | `Pigskin` | Boarkin | `Boarkin` |
| Neanderthal | `Neanderthal` | Neanderthal (a real word, kept) | `Neanderthal` |
| xenogerm | `Xenogerm` | lineage graft | `LineageGraft` |

### Enemies and creatures of the setting

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| mechanoids, mechs | `Mechanoid` (faction) | the Remnant, remnants | `Remnant` |
| Scyther | `Mech_Scyther` | remnant reaper | `Remnant_Reaper` |
| Lancer | `Mech_Lancer` | remnant striker | `Remnant_Striker` |
| Pikeman | `Mech_Pikeman` | remnant dragoon (sneed 2026-12-01) | `Remnant_Dragoon` |
| Centipede | `Mech_Centipede` | centroid (sneed 2026-11-29; was remnant crawler) | `Remnant_Centroid` |
| Militor | `Mech_Militor` | remnant trooper | `Remnant_Trooper` |
| Termite | `Mech_Termite` | remnant borer | `Remnant_Borer` |
| Tunneler | `Mech_Tunneler` | remnant breacher (2026-12-02) | `Remnant_Breacher` |
| Legionary | `Mech_Legionary` | remnant sentinel (2026-12-10) | `Remnant_Sentinel` |
| Centurion | `Mech_Centurion` | remnant bastion (2026-12-10) | `Remnant_Bastion` |
| (ours, no RimWorld mech) | `Mech_Juggernaut` | remnant juggernaut (2026-12-10) | `Remnant_Juggernaut` |
| Tesseron | `Mech_Searer` | remnant searer (2026-12-23) | `Remnant_Searer` |
| Cyclops | `Mech_Gazer` | remnant gazer (2026-12-23) | `Remnant_Gazer` |
| Diabolus | `Mech_Furnace` | remnant furnace (2026-12-23) | `Remnant_Furnace` |
| War queen | `Mech_Matriarch` | remnant matriarch (2026-12-23) | `Remnant_Matriarch` |
| War urchin | `Mech_Spiker` | remnant spiker (2026-12-23) | `Remnant_Spiker` |
| Apocriton | `Mech_Regent` | remnant regent (2026-12-23) | `Remnant_Regent` |
| hellsphere cannon | | sunfall cannon | `Gun_SunfallCannon` |
| beam graser, beam repeater | | searer beam, gazer beam | `Gun_SearerBeam`, `Gun_GazerBeam` |
| mechanitor | | binder | |
| mechlink | `MechlinkImplant` | binder link | `BinderLink` |
| lifter, constructoid, agrihand, cleansweeper | `Mech_Lifter`... | hauler, builder, farmhand, sweeper | `Machine_Hauler`, `Machine_Builder`, `Machine_Farmhand`, `Machine_Sweeper` |
| insectoids | `Insect` (faction) | chitinids | `Chitinid` |
| Megascarab | `Megascarab` | chitinid drone | `Chitinid_Drone` |
| Spelopede | `Spelopede` | chitinid stalker | `Chitinid_Stalker` |
| Megaspider | `Megaspider` | chitinid warrior | `Chitinid_Warrior` |
| insect hive | `Hive` | brood mound | `BroodMound` |
| void monolith, Anomaly entities | `VoidMonolith` | the Black Spire | `BlackSpire` |

### Factions

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| Outlander Union (civil outlanders) | `OutlanderCivil` | Fray Compact | `FrayCompact` |
| rough outlanders | `OutlanderRough` | free hold | `FreeHold` |
| gentle tribe | `TribeCivil` | gentle clan | `ClanGentle` |
| fierce tribe | `TribeRough` | fierce clan | `ClanFierce` |
| savage tribe | `TribeSavage` | savage clan | `ClanSavage` |
| the Empire | `Empire` | the Concord | `Concord` |
| ancients (cryptosleep survivors) | `Ancients` | old crews | `OldCrews` |
| pirates | `Pirate` | pirates (kept) | `Pirate` |

Our own, without a RimWorld model: Vale Wardens, Black Banner (medieval), the Seven Shores and the Breakaway (modern), the Red Ledger (mercenaries), the Gorewired
(cyberpsychotic cannibals), the Party Line (cultists, with the Guess and the Cradle), survivors. Alone in the dark: the Porch Light, the Undertow and the Onlooker (never by its name in the other game). Who they are: [factions.md](factions.md). The races' own peoples: the Third Shift (drow), the Ninth Dock
(orcoids), the Stokehold (impids), the Ropewalk (cat-strain), the Gamekeepers (panther-kin), the Overland Post (wolf-kin), the Sixpenny Fair (fox-kin), the Sluice Board
(lizard-kin): [race-towns.md](race-towns.md); in the air the Pantiles (Serpentrix) and the Weather Office (Buteos): [sky-towns.md](sky-towns.md).

### Places, powers and lore words

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| rimworld (a frontier planet) | | fray world | |
| glitterworld | | lumen world | |
| urbworld | | sprawl world | |
| midworld, medieval world, animal world | | fallen world | |
| archotechs | | Sleepers | |
| AI persona core | `AIPersonaCore` | Sleeper shard | `SleeperShard` |
| glitterworld medicine | `MedicineUltratech` | lumen medicine | `MedicineLumen` |
| psycasts, psychic powers | | resonance | |
| psylink, psycaster | `PsychicAmplifier` | attunement, attuned | `Attunement` |
| psychic drone, psychic soothe | `PsychicDrone`, `PsychicSoothe` | resonance drone, resonance calm | `ResonanceDrone`, `ResonanceCalm` |
| psycast (one power) | | resonance power, power | |
| neural heat | | strain | |
| psyfocus | | focus | |
| psychic sensitivity | `PsychicSensitivity` | resonance sensitivity | `ResonanceSensitivity` |
| Painblock (psycast) | `Painblock` | numb | `Numb` |
| Skip (psycast) | `Skip` | jump | `Jump` |
| Waterskip, Chaos skip, Mass chaos skip (psycasts) | `Waterskip`, `ChaosSkip`, `MassChaosSkip` | douse, scatter, mass scatter | `Douse`, `Scatter`, `MassScatter` |
| Berserk, Berserk pulse (psycasts) | `Berserk`, `BerserkPulse` | frenzy, frenzy pulse | `Frenzy`, `FrenzyPulse` |
| psylink neuroformer | `PsychicAmplifier` | resonant seed | `ResonantSeed` |
| psytrainer | `Psytrainer_*` | primer | `Primer_*` |
| ideoligion | | creed | |
| gravship | | skyhull | |
| grav (gravtech, grav engine, ...) | | lift (lift tech, lift engine, ...) | |
| grav engine | | lift engine | `LiftEngine` |
| grav field extender | | lift field extender | `LiftFieldExtender` |
| grav anchor | | lift anchor | `LiftAnchor` |
| gravlite panel | | lift panels | `LiftPanel` |
| gravcore | | lift core | `LiftCore` |
| vacstone blocks | | voidstone blocks | `BlocksVoidstone` |
| vacstone chunk | | voidstone chunk | `ChunkVoidstone` |
| (none: the world's big city, a Concord vassal city) | | Thalassa | `Thalassa` |
| (none: the seven vassal cities of this world's coast) | | the Seven Shores | |
| (none: the other six vassal cities) | | Basileia (the exarch's seat), Kyrene, Myra, Sardis, Tarsa, Phocaea | |
| (none: a governor's seat over a city's Sleeper core) | | the Palatine | |
| (none: the lessons played to frozen sleepers; sneed's "Ordo") | | the Cold Primer | |
| Ordo Historia (sneed's word 2026-12-24) | | the Ordo Historia, a history of the known worlds, read on data pads | `Pad_OrdoHistoria_1..3` |
| persona core | | persona (the mind), core (the casting it lives in) | `Personas` defs |
| (ours) | | Tamsin, the persona of the Long Mercy, a she (sneed 2026-12-25; first called Dunnage) | `ShipPersona` (its label) |
| (none: the Concord's secret order that hunts what the Sleepers touch) | | the Vigil | `Vigil` |
| (none: where the Vigil studies such people) | | the Still House | |
| (none: the ship the player fell from, a false hospital ship) | | the *Long Mercy* | |
| (none: the lizard-kin village of main quest three, and its leader) | | Bask, Marl "Longnoon" (sneed 2026-12-25 gave the story, the names are ours) | `LowWater`, `StoryChief` |
| (none: Thalassa's lord and the people of main quest seven) | | Count Thekla Drummond; Registrar Hobday, Sergeant Malpas, Ossie Tench, Wren Kessock; the Regency (rival offshoot of the old empire) and Regency House; the old Count, Ambrose Leith | `cast` of `Story_Signature` |
| (none: the steamer that takes the crates on) | | the *Courtesy* | |
| (none: the voice on the radio, never named, never a he or a she) | | the unknown station, the stranger | |
| stellarch (title) | | exarch | |
| royal tribute collector | | tithe collector | |
| tribute (to the Empire) | | tithe | |
| Basic gravtech | | basic lift tech | `LiftTechBasic` |
| Standard gravtech | | standard lift tech | `LiftTechStandard` |
| Advanced gravtech | | advanced lift tech | `LiftTechAdvanced` |

### Narrators (RimWorld's storytellers)

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| storyteller | | narrator | |
| Cassandra Classic | `Cassandra` | Orrin (steady build-up) | `Orrin` |
| Phoebe Chillax | `Phoebe` | Maren (long quiet spells) | `Maren` |
| Randy Random | `Randy` | Jinx (anything goes) | `Jinx` |

## Proposed: made-up item and creature words

Not applied yet. These are RimWorld's invented words for items, drugs, fabrics and animals. They stay
as RimWorld has them until sneed decides; the importer ignores this section.

| RimWorld | RimWorld defName | Ours | Our defName |
| --- | --- | --- | --- |
| crashlanded (start) | `Crashlanded` | pods down | `PodsDown` |
| plasteel | `Plasteel` | vantium | `Vantium` |
| packaged survival meal | `MealSurvivalPack` | ration pack | `MealRationPack` |
| nutrient paste meal | `MealNutrientPaste` | protein paste | `MealProteinPaste` |
| luciferium | `Luciferium` | lazarine | `Lazarine` |
| go-juice | `GoJuice` | rush | `Rush` |
| yayo | `Yayo` | dust | `Dust` |
| smokeleaf | `SmokeleafLeaves` | dreamleaf | `DreamleafLeaves` |
| psychite | `PsychoidLeaves` | hazeroot | `HazerootLeaves` |
| devilstrand | `DevilstrandCloth` | ironsilk | `IronsilkCloth` |
| hyperweave | `Hyperweave` | lumenweave | `Lumenweave` |
| muffalo | `Muffalo` | shagback | `Shagback` |
| boomalope | `Boomalope` | blastbuck | `Blastbuck` |
| boomrat | `Boomrat` | popper rat | `PopperRat` |
| thrumbo | `Thrumbo` | vellhorn | `Vellhorn` |
| alphabeaver | `Alphabeaver` | gnawer | `Gnawer` |
| mechanoid cluster | | remnant cluster | `RemnantCluster` |
| toxic spewer, defoliator | | toxic spewer, defoliator | `ToxicSpewer`, `Defoliator` |
| psychic suppressor | `PsychicSuppressor` | resonance suppressor | `ResonanceSuppressor` |
| climate adjuster | | climate adjuster | `ClimateAdjuster` |
| mechanoid capsule, mech drop beacon, mech node | | remnant capsule, remnant drop beacon, remnant node | `RemnantCapsule`, `RemnantBeacon`, `RemnantNode` |
| proximity activator, countdown activator | | remnant proximity sensor, remnant countdown timer | `RemnantProximitySensor`, `RemnantCountdown` |
| mech low-shield, mech high-shield | | remnant low shield, remnant high shield | `RemnantLowShield`, `RemnantHighShield` |
| centipede blaster, burner, gunner | | one centroid with three guns (`race.weapons`) | `Mech_Centipede` |
| (ours) | | loftiron, loftiron ore (2026-12-23) | `Loftiron`, `Ore_Loftiron` |

## Mana

What spells and powers of the mind cost is called **mana**, everywhere: bars, tooltips, icon labels, data, code and docs (sneed,
2026-12-26: "change psy to mana as a rule for the game to keep it simple"). The word "psy" is left only as the name of one of the four
talent trees, and as the key in old save files.

## Words to stay away from in game text

sneed, 2026-12-23: "dont use claude brain or generic terms". Not in names, letters or descriptions, whatever the subject:
vesper, whisper, veil, hollow, ember, echo, void, shroud, pale, ancient, shadow, silence, silent, abyss, tapestry, testament, crimson, obsidian, eternal, beneath, hush, choir, dread, tendril, eldritch, chosen, ascend, vessel, harvest, bloom, hum, thrum, shimmer, forgotten, nameless, relic, sigil, weave, woven. (The Hush is a name in the setting and stays.)
Also no "not X but Y", no lists of three for the rhythm, no one-line prophecies. Write what somebody does with their hands, and with which object.
