# Races

sneed's races (2026-11-19). Each race is a lineage ([genes.md](genes.md)) whose genes carry sneed's numbers; the sim
reads them through `GeneEffects` (`ColonySim/Genes.h`). Data: `data/defs/Lineages/Lineages.json`,
`data/defs/Genes/RaceGenes.json`, `Rules/GeneRules.json`. Tests: `Tests/RacesTests.cpp`, `Tests/GenesTests.cpp`,
`Tests/ClimbTests.cpp`.

| Race | Lineage | Good | Bad |
| --- | --- | --- | --- |
| Baseline human | `Baseline` | learns skills 20% faster | |
| Impid | `Emberkin` (label "Impid") | heat, cold and fire do 10% of the harm; no heat injury or heat discomfort until 100 C past a human's; walks 5% faster | takes 5% more damage |
| Orcoid | `Orcoid` | melee blows +10%; hit points and blood pool +10% (every blood-loss stage comes 10% later) | learns 10% slower, works 10% slower |
| Drow | `Drow` | shots +10% damage; dark vision (no slower working or walking in the dark); works 10% faster in the dark (light under 0.3); never feels cooped up indoors (like an undergrounder); nocturnal schedule by default | sunlight sensitivity: outdoors while the sun is up, aim and work 10% worse |
| Harpy | `Harpy` | wings, bird shins and talons, long swept ears ([harpies.md](harpies.md)), and flies ([flight.md](flight.md)); women only (`womenOnly`: a man who would be one is a Baseline human) | none yet |
| Panther-kin, wolf-kin, fox-kin, lizard-kin | `PantherKin`, `WolfKin`, `FoxKin`, `LizardKin` | an animal's head, paws or claws, coat or scales and tail (look only for now, [kin.md](kin.md)); women and men | none yet |
| Serpentrix | `Serpentrix` | a great snake's head, scales, tail, scaled leather wings, ordinary feet ([serpentrix.md](serpentrix.md)); flies; women and men | sees in the dark, poison does half the harm; feels cold 10 C sooner, 10% fewer hit points; nothing on the back |
| Buteos | `Buteos` | a buzzard's feathered wings on an ordinary woman ([buteos.md](buteos.md)); flies; women only | aims 10% better; 10% slower in the dark, 10% fewer hit points; nothing on the back |
| Cat-strain (beast-strain) | `CatStrain` | jumps twice as high; climbs walls twice as fast ([climbing.md](climbing.md)); 20% less fall and collapse damage | every penalty a third worse (below) |

## How each is read

| Gene stat | Where |
| --- | --- |
| `learningRate` | skill experience (`GatherJobs.cpp`, with the learner traits) |
| `workSpeed`, `darkWorkSpeed`, `sunWorkSpeed` | `JobSystem::workFactor` through `geneWorkFactor` (every work speed: building, crafting, plants, mining, research, doctoring, hunting) |
| `darknessSlowdown` 0 (dark vision) | the light's work and walk slowdown is skipped (`geneLightFactor`) |
| `moveSpeedFactor` | `MovementSystem` |
| `meleeDamage` | `CombatSystem::traitMeleeDamage` (every melee blow); also reads the wiki genes' Strong/Weak melee now |
| `rangedDamage` | `CombatSystem::fire`, the shot's damage factor |
| `shootingAccuracy`, `sunShootingAccuracy` | the aim factor Sim gives Combat (`setAimFactor`); also reads Nearsighted now |
| `healthScale` | `Health::lineageHp`: part and zone hit points, and blood lost a day divided by it |
| `thermalDamage` | hypothermia and heatstroke build-up (`TemperatureSystem::exposePawns`) and burn damage (`Fire` pawn hurt) |
| `comfyTemperatureMax` +100 | the Impid's heat comfort and heat injury start 100 C higher |
| `environmentDamage` | roof collapse and falling-floor damage (`RoofCollapse`) |
| `debuffFactor` | `geneWorsen`: pain, lost capacities, limb slows (health v2), bad mood thoughts, and tiredness and hunger penalties (`NeedsSystem::performanceFactor`) |
| `jumpHeight` | the snapshot's `jumpHeight`, Unreal's jump (higher and a little longer) |
| `climbSpeed` | wall climbs only (`Mover::climbFactor`) |
| `noOutdoorsNeed` | the "cooped up" thought never comes |
| `nocturnal` | `Sim::giveNocturnalSchedule`: the standard schedule turned round by 12 hours when the pawn joins |

"Sunlit" is under open sky (`Lights::underOpenSky`) while the sun's glow is over `GeneRules.sunAboveGlow` (0.3); outdoors
at night a drow gets the dark bonus instead. The "in the dark" mood thought is not switched on for anyone yet (the
Dark thought's `lightBelow` condition has no code); when it is, dark vision should skip it.

## Who is which race

The player's colonist and the starting colonists are always baseline humans (sneed). Joiners (wanderers, refugees) and
raiders roll their race from `GeneRules.joinerLineageWeights` (baseline 60, Impid 10, Orcoid 10, drow 10, cat-strain 10;
ours), with a random stream of their own from their seed so nothing else in the game changes. Traders stay baseline, unless their faction
is a people of one race (`lineage`, [race-towns.md](race-towns.md)): then everybody of theirs is.
`CrashlandedMixed` (a test scenario) still rolls RimWorld's lineages for its starting colonists.

## Drow at night (sneed's question)

A night skip doesn't jump the clock: the sim runs fast, so everyone awake keeps working. It waits only for colonists on a
Sleep hour who are tired, so drow on their night shift never hold it up and work through it as on any night. The
night owl trait is mood only (+8 awake at night, -5 awake by day); the drow default changes only the schedule, so a drow
night owl gets both.

## The looks

sneed, 2026-12-23: "they actually need different looking features on bodies etc as they are different races"; the cat demihumans are "pretty
much fine". Before this the drow, orcoid and impid were the human body with a tint, tube horns, tusks and a tail, and pawns met in the
world did not even get those.

**A race is the pawn's own body, then a race.** Same skeleton, so motions, clothes, gear, builds, eyes and faces carry over by the rules
every pawn has. No race has a mesh, a clip or a garment of its own.

| Race | What is its own |
| --- | --- |
| Orcoid | a head, body and hide of their own, fitted to sneed's pictures: see "A race fitted to pictures" |
| Impid | tieflings, fitted to sneed's pictures: horns, long ears, arrow-tipped tail, red to blue skin, from human-like to fiendish, one in four with wings: [tieflings.md](tieflings.md) |
| Drow | tall, slim; high cheekbones, slanted eyes, very long ears; long fingers; dark purple-grey skin, **red irises, platinum hair** (sneed's, always) |
| Delver | short and very broad; heavy brow, big nose; shovel hands with digging nails; pale skin with grey calluses, colourless eyes |
| Ashborn | gaunt; sunken cheeks and eyes; dry grey skin that cracks and flakes |
| Warbred | the closest to human: square jaw, thick neck, heavy brow, pale old skin tears over the muscles |
| Frostkin | big and broad, short broad nose, thick fur on shoulders, back, arms and shins, bushy tail |
| Cat-strain | unchanged: ears and tail on the human body |

| Piece | Made by |
| --- | --- |
| Shapes `Race<Race>Head/Body/Hands/Feet/Ears` | `tools/makehuman/mh_races.py`: rules on MakeHuman's own targets and landmarks (never an AI-made head); written to `assets/mh_races/*.target.gz` and `tools/makehuman/creator.json` (`python3 tools/makehuman/mh_races.py`) |
| Long arms, big hands and feet, long fingers | the skeleton (`config.races` in creator.json, `FRaceReach`, `BodyPose::finger`): `races_carry` takes them out of the shapes, so a fist closes at its own knuckles |
| Skin | `tools/races/skin.py` paints one sheet a race over the pawn's scanned skin: dark, blood, pale and relief (`T_Race<Race>`); `RaceMaterials.h` lays it on. One test for everybody else |
| Horns, tusks, claws, tails, fur | `tools/races/parts.py` and `fur.py` say where, `build_parts.py` grows them on the finished body (art step `race-parts`); each takes the weights and shapes of the skin it stands on |
| Colours, sizes, builds | `game/Source/Rim3D/RaceArt.h`; everyone's are a little different, by their seed |

Files are changed together: `tools/tests/test_races.py` compares the tools' numbers with the game's.

**Which pawn is which:** `"visual": {"race": "Orc"}` on the lineage. Cats: the gene's `visual.catParts`. A look can also say it itself
(`race=2`, `cat=1` in the look text); the player picks it under Race on the character screen, and every slider still works on top.

**Feelings on the face** come with the shared body, for every race now and later ([looks-between-people.md](looks-between-people.md), "Every race"). A race with a body of its own
needs the same `Face_AK_` shapes; `test_feelings_faces.py` and smoke `gaze` say when one lacks them.

**Different people:** faces, brows, lips and makeup go by the rules for people ([photoreal-people.md](photoreal-people.md) "The other races").

**Old or new:** the tick box "New race looks" (Settings, Graphics; also under Race on the character screen and in the creator), console
variable `Pawns.RaceLooks`. Off draws the old tint, tubes and tail, and the four races that had no look as people.

**Cover:** a closed helmet hides head parts and presses the ears flat, a hat hides horns and lays long ears back, gloves and shoes hide
hands' and feet's own shapes with their claws (`UpdateRaceCover`).

Not in it: voices, and face expressions of their own (they use the human ones on their own faces). Hit boxes, reach and eye height follow the drawn
size (`visual.size` of the lineage, [race-towns.md](race-towns.md)). Cloth for these bodies is fitted by the same `Build`/`Race` shapes; tails come out over trousers, not through a hole in them.

## The head step

A race's or a kin's head, face, eye and ear shapes move the head and the neck it stands on, never the body: below 26 cm under the eyes, and from
18 cm beside the middle under the jaw, every point stays exactly the original (sneed 2027-01-01: nothing of the body changes unasked). The rule is
`tools/makehuman/head_only.py`. `tools/tests/test_head_only.py` fails on any shape file that breaks it, and the body build stops if an animal head
does (`mh_kin.body_moved`). An animal's thicker neck is meant and stays whole, out to 16 cm beside the middle. A body that should differ is a shape of its own (`..._body`), asked for and written down.

## A race fitted to pictures (the orc, sneed 2026-12-29)

sneed: "they're really just humans with green skin and weird tusks", "a full on different race", "different face types too". Nine headshots
and two body pictures (his) were the goal. The orc is still MakeHuman's own body, point for point, bone for bone, so clips, expressions,
gore, clothes and armour work on it; no head is AI-made. `mh_races.py` calls such a race `"fitted"` and leaves its files alone.

| Piece | Where |
| --- | --- |
| The fit (points measured on the pictures, a solver, folds and planes by rule) | `tools/races/orc/`, in the order its README gives |
| Shapes: `RaceOrcHead/Body/Hands/Feet/Ears`, `RaceOrcFace0..` (men 4, women 5) | `assets/mh_races/{m,f}_orc_*.target.gz` |
| Lids that close on a changed eye: `RaceOrcBlink0..`, worked by the usual blink curve | `UpdateRaceBlink`, `PawnRace.cpp` |
| Hide: masks and a relief picture for men and women apart | `tools/races/orc/bake.py`; `T_RaceOrc{F,M}`, `T_RaceOrc{F,M}Relief` |
| Tusks: one mesh, each man's own seat (`Face<n>`), longer or shorter by side, sometimes broken | `tools/races/orc/tuskfit.py`, `tools/races/orc_tusks.json`, `parts.py` |
| Hair: seven styles grown strand by strand | [hair-physics.md](hair-physics.md) "Styles of our own" |
| Who looks how: blend of the faces, skins, hair and its colours, kinds of body, uneven sides, broken tusks | the Orc row of `data/defs/Rules/RaceFaces.json`; `RaceFaces.cpp`, every choice by the person's seed |

- **Nobody is symmetrical.** Seven shapes (`UnevenBrow` .. `UnevenEar`, `tools/makehuman/mh_uneven.py`) move one side against the other,
  by `"uneven"` in the race's row. Any race can have it with one number; orcs and impids do now.
- **Kinds of body** (usual, lean, stocky, fat, giant) are the normal body sliders added to the race's own build.
- **Clothes** (`mh_build_keys.lift_off_skin`): the race's `"wear"` in `mh_races.py` names the builds that cloth must suit. On the usual one
  the cloth's move is evened out, so a shirt spans the fold under the chest and doesn't shrink-wrap it; on all of them it is lifted off the skin.
- **Suits** take `RaceOrcBody` and `RaceOrcHead` like any build. Without them 72 % of a breastplate sank into the usual orc, with them 3 %.
- **Weapons on the back and hips** lie further out by `RaceBulkCm` (`RaceArt.h`), measured off the bodies.
- **Scars, tattoos and jewellery** are never given by chance ([skin-rules.md](skin-rules.md)), so orcs have none unless the player adds them.

Another race the same way: fit it with the scripts in `tools/races/orc`, write its target files, give it `"fitted"` and `"wear"` in
`mh_races.py`, its row in `RaceArt.h` and in `RaceFaces.json`, and add it to `RaceHasHide` if it has a hide of its own.

Not there yet: the braided beard, topknot wrap and copper clasps of the pictures; vests and helmets that are single meshes keep one shape.
