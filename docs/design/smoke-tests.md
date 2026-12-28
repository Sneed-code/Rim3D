# Smoke tests

Every Unreal-side task (the U and A rows in the Stage 1 plan) proves itself with a smoke test:
the game starts, does something visible, saves screenshots and timings, and quits by itself.

## Attack motion in the duel recorder (2026-12-14)

Run `duel` with `-DuelClips` and separately with `-DuelLunges`, both with `-BENCHMARK -FPS=30`.
The recorder enables the normally disabled off hand for its dual set and restores the flag afterwards.
The third light input waits for the second blow, since the sim only buffers one press. The lunge run
also tries the spear and bare hands. The normal PopGuard remains active.

In `Saved/Smoke/duel/rec/frames.csv`, `plant_l_cm` and `plant_r_cm` measure world drift from the start
of a low, level plant on the driver. A negative value means no sustained contact. The ankle and ball
must both stay low and within 1.5 cm of their starting heights for 0.12 s. Count the smaller horizontal
displacement so a shoe pivoting about one end can stay planted. Review the worst frame and its neighbours
in the JPEGs. A slide of 18 cm, no measurable plants or no dual attack fails either run. The clips run
also requires a third light blow. This measures the final movement through a step or a blend, including
travel beyond the capture. A low moving foot can still be a scuff, so inspect the recording too.

## Run one (sneed's PC, only while it is free)

```
powershell -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test load
```

The script refuses to run if Unreal is already open or the graphics card is busy (override with
`-Force`). It then builds `Rim3DEditor` at below-normal priority with 6 compiler jobs, runs the
test at below-normal priority and prints a table. By default the game draws offscreen (no window
appears, so it is safe while sneed uses the PC) at a small default size; add `-Visible` (with
`-Resolution 2560x1440`) for performance numbers, since offscreen ignores the resolution.
`-NoBuild` skips the build, `-BuildOnly` only compiles. `-Packaged` runs the packaged game that
`tools\package.ps1` makes (Development, below-normal priority on 6 cores, into `Rim3D-packaged` next to
the repo; its results land in `Rim3D-packaged\Windows\Rim3D\Saved\Smoke`). Exit code: 0 pass, 1 test failed, 2 build failed or PC busy,
3 crashed or timed out.

## Output

- `game/Saved/Smoke/<test>.json`: `status` (pass or fail), `errors`, `notes`, and per phase the
  average fps, median game thread, render thread and GPU milliseconds, and the screenshot path.
- `game/Saved/Smoke/<test>/<phase>.png`: one screenshot per phase.

A test fails if: its level does not load, a phase produces no frames, a required asset or
subsystem is missing, it runs past `-SmokeTimeout` (default 300 s), or the game crashes (no JSON).

## Tests

| Name | What it checks |
| --- | --- |
| `load` | Default level opens, `USimSubsystem` started, frames render, a screenshot is taken (about 10 s). |
| `crowd` | 10 MetaHumans close up, then 100 MetaHumans, 100 and 200 mannequins running (Stage 0 test). |
| `terrain` | The sim's 1 km height map as a runtime mesh from three cameras (Stage 0 test). |
| `sim` | The bridge (U2): defs load from `data/`; commands (one bad) give the right events and show in the snapshot; at 3x game time runs at triple speed and hauling pawns move on screen every frame (snapshot blending); Space pauses, `.` steps once, F7 saves a replay that plays back to the same hash in a fresh sim. About 40 s. |
| `overseer` | The overseer (U6): clicks on screen pick the right pawn, wall, item and ground cell; camera pan, turn, tilt and zoom with limits; selecting a pawn and a cell; the ImGui panels draw. Screenshots show the inspect panel. About 20 s. |
| `pawns` | Pawns (U5): 100 hauling pawns get an actor each that follows the sim; the 20 nearest the camera are motion matched, the rest play loops at 20 or 8 updates a second; pick-ups and put-downs play an action animation; then the same as MetaHumans with strand hair only up close. Overseer view and close-up screenshots. About 70 s. |
| `saves` | Saves in the game (U12): with the autosave interval cut to 120 game seconds, autosaves appear; F5 writes the quicksave at a paused moment; the game runs on, F9 puts it back with the same state hash and the same things in the snapshot; 300 steps on after the load equal 300 steps of a second sim loaded from the same file; a damaged and a missing save are refused without touching the game; the pawn actors match the sim's pawns; F8 writes a bug report whose replay plays back to the same hash. About 20 s. |
| `protagonist` | Direct control (U9, [protagonist.md](protagonist.md)): Tab into direct mode on the protagonist; aim at another colonist and take it over with T, then take the protagonist back; walk 5 s in third person (speed, sim and local position agree, full motion matching); walk into a wall and slide along it; first person (camera at the head, body hidden); paused body stays still and 3 clamps to 1x; a save made in direct mode loads back into direct mode; Tab back to the overseer view and the session replays to the same hash. Needs a wall def, so it copies `data/` to `Saved/Smoke/protagonist-data` and adds one. About 30 s. |
| `hurt` | Body health part E ([body-health.md](body-health.md)): a colonist is hit once on each of its six zones (each must wobble and settle while the animation underneath plays on), walks 14 m on a bruised leg (the body must lean over it), patches a cut (bent over the wound) is downed by the torso (it crawls, never a ragdoll) and is then killed by a blow that takes the head and four limbs off (the body shows them gone, 5 pieces are thrown and come to rest). About 50 s. |
| `looks` | Seeded pawn looks (A3, [looks.md](looks.md)): the Crashlanded colonists and 14 more as MetaHumans, some Emberkin; every frame each pawn's height, body shape morphs on body and clothes, skin material and colour, and horns match its sim looks; the looks vary; screenshots close up and from the overseer camera with horn and head sizes in pixels; lineages changed back and forth; 100 walking pawns for the cost. Needs the generated looks assets. About 40 s. |
| `faces` | Seeded faces, hair and skin marks (V2, V3, [looks.md](looks.md)): twelve pawns in a row as MetaHumans at a summer morning; every frame each one's shaped face and its morph weights, eye colour material, hair, beard, moustache and brow grooms, materials marked for morph targets, and (at full detail) one decal per tattoo and scar plus body hair match its sim looks; no two of the twelve look alike; close-ups, four 1080p portraits with a lamp, marks on a bare pawn and on a clothed colonist (only skin shows them); 100 pawns for the cost. V2b: every frame a woman's face skin is a female Creator skin and a man's a male one or Kellan's, at least four different face skins in the row, and the bare skin's colour is the pawn's; close shots of the first woman and of the darkest-skinned pawn show face, neck, hands and bare skin together; every frame a pawn away from full detail shows its hair style's cards (and one at full detail none), and with `Pawns.FullDetail 0` the row from 5 m shows them. Needs the PawnLooks, ClothesArt and PawnFaces assets. About 70 s. |
| `bodies` | The real body (character creator step 1, [looks.md](looks.md)): four women and four men on the corners and middle of the 3 x 3 body type grid, bare and then in a T-shirt and trousers, and a showcase woman (pale, petite, long black hair) from the front, side, back and close up, at 1080p on a cleared patch of a flat map in the morning sun. Every frame: the whole body is on (no skin layer), Kellan's top and trousers are hidden, and the body's and the garments' morph weights equal `MorphWeights`. `-BodiesAllFaceSkins` adds her face in each women's face skin. Needs the PawnLooks, ClothesArt and PawnFaces assets made again. About 45 s. |

| `world` | Terrain and plants (U3, [terrain.md](terrain.md)): a 256 m map from seed 42 is drawn as 8 x 8 chunks and every sim plant has an instance; low and overview shots; colonists mine a rock cell placed on open ground and the `CellMined` event rebuilds that chunk (fewer vertices, rough stone floor); a tree placed by a dev tool is picked up by the plant scan within a second, then colonists fell it and the `PlantRemoved` event redraws the chunk; a four-cell tunnel in the mountain gets its thick roof, drawn with `Terrain.Roofs 1` and hidden with `0`; then a 1 km map (32 x 32 chunks, about 510,000 plants) with its full build time. To keep a test quick the colonists work all 24 hours and the test runs extra sim steps. About 110 s. |
| `buildings` | Buildings and items (U4, [building-draw.md](building-draw.md)): every item of the Crashlanded start is drawn (36 things, as piles); a stack of 1 steel and a stack of 75 add 1 and 6 instances; a room of 17 steel walls, a door, a wooden bed and table and a stove is planned (21 blueprints drawn as blue ghosts) and the colonists build it, frames rising inside their ghosts, until all 21 stand; what is drawn matches the snapshot kind by kind at every step; the room is shown from above with the roof off and from the side roofed; a stockpile is made inside and a colonist hauls steel to it, so the door slides fully open and shuts again; a new sim wipes the picture. Needs the ghost material the `BuildingMaterials` commandlet makes (below). About 145 s. |
| `orders` | Orders (U7, [orders.md](orders.md)): the architect menu offers the eight buildings and refuses anything else; a line of six walls dragged out shows six green ghosts and plans six blueprints; a bed turned east is two cells by one; a ghost on a plan is red and plans nothing; door, table and stove are planned; four rock cells are marked by a real press and release at their screen positions, a tree is chopped, a bush harvested and a stockpile dragged out, and the overlay has one instance for each mark and each zone cell; a wall is marked for deconstruction and Cancel takes off plans, that mark and the mine marks; R drafts a colonist, a right click on the ground is a move order, a right click on a pawn of another side an attack order, the alarm drafts everyone and stands them down again; the sim refused no command. Needs the ghost material (below). About 20 s. |
| `panels` | Colony panels (U8, [panels.md](panels.md)): the work tab's clicks step a priority forward and back and refuse work a colonist can never do; the schedule tab's clicks change an hour and undo it; a wound shows in the colonist panel's health report and the message log; a stove takes three bills (times, until have, forever), one is paused, one changed, one removed, each agreed by the sim; a refused order reaches the log; every panel drew. About 20 s. |
| `hud` | The overseer screen layout ([ui-layout.md](ui-layout.md)): a Crashlanded colony in the overseer view; the bottom bar draws; each of the 11 tabs opens in turn and draws its window; Build > Structure with Wall in hand shows the tiles (Level earth among them, pictures made from the meshes) and the strip; Build > Production with the pictures lit (`hud_build_lit`); the info window of a colonist; the Outfits, Areas (one area made and painted 12 x 8, 96 cells), Medical and Prisoners windows; Factions with the Fray Compact made an ally (its caravan call greyed, no console); the learning helper with nothing learned (`hud_lessons`, its first lesson shows; off in the other pictures); the main menu; Settings > Controls with the key list. A screenshot of each. About 45 s. |
| `screens` | The trip window and the Defence window ([travel-screen.md](travel-screen.md), [defence-screen.md](defence-screen.md)), clock at speed 0 and the sim stepped by hand: two people with silver and food are sent on foot to the nearest trading town, drawn on the road, go in, are looked at there and come home; then on a flat map a shelter, a role and a post are set in the Defence window, and a mortar is manned, refuses a mark too close, shows its circles and drops one shell inside its miss circle |
| `newgame` | The title screen and new game ([new-game.md](new-game.md)): the title (the starship stage: fails without the character, her body and clothes, the planet or the galaxy; `NEWGAME title stage`), the scenario page, "Land somewhere random" with Crash Landed on seed 42 into the people page (three colonists, each with a creator look on its MakeHuman body, the game still at step 0; `NEWGAME person` lines), the Looks tab after a reroll of slot 2 (`NEWGAME reroll`), then Start (the game runs, looks kept). A screenshot of each, UI included. About 20 s. |
| `handson` | Hands-on work (U10, [handson.md](handson.md)): a colonist of ours on a flat map, taken over in first person; holding F on a rock (most of it already mined) digs it out in place with the prompt and progress bar on screen, on a tree fells it and drops wood, on a stack of steel picks it up, on a building plan puts the steel in (the rest is put down) and then builds the wall; B takes the build ghost, aimed by the crosshair, which is drawn and plans a wall on a click; X puts a stack down; Tab gives the colonist back. About 90 s. |
| `fights` | Fights on screen (U11, [fights.md](fights.md)). The scene stands still: no trees, six drafted targets in a row 12 m east, one 12 m west, the colonists drafted beside the range. The protagonist comes out of the crash with a rifle; E picks up another one, C crouches and stands up; the crosshair finds a pawn's chest; the trigger is held on the row: every shot has a muzzle flash and a tracer, one hits, the pawn flinches and bleeds, the player sees a hit marker, the shot store refills, every hit lies within 5 cm of the pawn, and at each shot the drawn body faces the pawn it shoots at; aimed at the head, the hits are on the head; a shot at the pawn behind (noted only until it has passed once on the PC); a shot frozen in the air with its flash held and a hit frozen with blood in the air (screenshots); the hitbox view against the drawn body; a pawn with 400 damage falls limp near where it stood; a firefight of four colonists against four raiders. The dead and those out cold are limp, crawlers and those on their feet are not (wrong for more than 1.5 s is a fail). Needs the decal material the `FightMaterials` commandlet makes (below). About 100 s. |
| `perf` | Performance check (G3, [perf-check.md](perf-check.md)), meant for `-Packaged`: the `simrun --perf` colony on a 1 km map (30 colonists, 300 tame and about 280 wild animals) run ahead to 07:00, then at 3x from the overseer camera at 2560 x 1440 (offscreen, set by `r.SetRes`): the usual view, close up, zoomed right out, a grass fire, rain, about 40 pirates walking in, and the fight against the armed colonists. Each phase adds p99 and worst frame, frames over 33 ms, the sim's ms a step and a frame, its dearest systems and the frames that ran the hourly plant pass; a frame profile goes to `Saved/Profiling/CSV`. Fails if the fire or the raid does not happen. Screenshots are taken in the warm-up (a 1440p one costs a 400 ms frame). About 5 minutes. |
| `levels` | Upper floors on screen (U17, [levels-draw.md](levels-draw.md)): a flat Crashlanded map run on to 10:00; a walled house with a door and stairs north of the protagonist, then an upper floor and landing (86 cells: none over the stairs, which poke a hole in the ceiling), a wall, wood, a ladder and a colonist upstairs; the floor mesh's top at the sim's floor height, the level 1 instances, the ladder's link; the overseer looking at level 1 (a click lands on the floor's cell) and, after Page Down, at the ground (level 1's floor, buildings and colonist hidden, the click lands on the ground); direct mode: the protagonist walks to the foot of the stairs and into them, is paused halfway (drawn 60 to 270 cm up), arrives at the head on level 1, climbs back down, and a view of the ceiling from inside. About 45 s. |
| `melee` | Melee and weapon switching on screen (U22, [melee-draw.md](melee-draw.md)): a rifle, revolver and gladius given to the protagonist are drawn (rifle in the hands, the others holstered on the back and the hips); Q switches weapons and both weapons move on the way (one of them stopped at three quarters); the swing key does nothing with a gun in the hands and the fire button nothing with a blade; an enemy one metre ahead is picked as the swing's target, the game stopped near the top of the wind-up (blade raised, body leaning back) and just after the hit moment (blade low, body leaning forward, blood and a flinch, neither pawn frozen); nine seconds of swings land every blow on the picture within 2.5 steps of the sim's hit moment; the right mouse button holds the blade across the chest; two Melee 20 fighters duel at 3x speed with sidesteps and blocks played on screen. About 70 s. |

| `firstperson` | The view from the eyes ([first-person.md](first-person.md)): with one gun of each kind of hold in hand (rifle, bolt action, pistol, shotgun, machine gun, minigun, launcher, bow) the gun is held before the eyes, both hands reach it (3 cm), it is in the picture, comes up to the eye when aimed, fires and reloads; a sword keeps the body drawn; back to third person puts the camera behind it. Look at the `_hip`, `_aim` and `_reload` pictures. About 2 minutes. |
| `gunflash` | Muzzle flashes and their light ([gun-flash.md](gun-flash.md)): a colonist fires a rifle at midnight, every shot must have a flash, a picture and a light drawn in at least two frames; then six kinds of gun flash side by side, held still, at midnight and at noon (`gunflash_night`, `gunflash_noon`: look at them), six lights lit and brighter at noon. About 40 s. |
| `water` | The water surface (W1, [water.md](water.md)): a seed-42 512 m rainforest map at 10:30, the camera low on the bank of a wide river reach with low banks (plants on the line of sight cleared), then at a lake (the river when the map has none) and from above; each with `Water.Enable 0` (the old flat colour) and 1 for the frame cost; the water subsystem must have built chunks and triangles, and none with `Water.Enable 0`. Then `shallows` (looking down at the bank, the bed must show) and `river_ripples3`; W2: two colonists walk to the river at 3x, one wades back and forth between cells 1 m deep and the other (controlled) swims circles in 3 m; both must be seen wading and swimming, bodies must push the wave simulation and its height field must be non-zero when read back; then `Water.Ripples 0` and `Water.Enable 0` for the cost. Needs `M_Water` and `M_WaterWaveStep` from the WaterArt commandlet. About 105 s. |

`water` needs `game/Content/Rim3D/Generated/Water/M_Water` (not in Git): make it once on each machine (after TerrainMaterials) with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=WaterArt -unattended -nosplash -AllowCommandletRendering`.

`fights` needs `game/Content/Rim3D/Generated/Fights/M_WoundDecal` (not in Git): make it once on each machine with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=FightMaterials -unattended -nosplash -nullrhi`. Without it the game still runs and draws no wound decals, and the test says so.

The full blood ([blood.md](blood.md)) needs `game/Content/Rim3D/Generated/Blood` (not in Git): make it once on each machine with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=BloodArt -unattended -nosplash -nullrhi`. With it `fights` checks the blood's hits, wound marks and drops instead of the old decals; without it the old simple blood is drawn.

The realistic blasts ([blast-draw.md](blast-draw.md)) need `game/Content/Rim3D/Generated/Blast` (not in Git): make it once on each machine with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=BlastArt -unattended -nosplash -nullrhi`. With it `feel` checks and pictures them (`blast_*` phases); without it the old simple blast is drawn.

The wet look on buildings, plants, rocks and clothes ([wetness.md](wetness.md)) needs `game/Content/Rim3D/Generated/Weather` and changes
the generated materials: run it once on each machine, and again after any commandlet that remakes materials, with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=WetLook -unattended -nosplash -nullrhi`. `sky_rain` checks the surfaces and people soak and
that the roof cover is written; without the assets only people get wet, and the test says so. The same commandlet
adds the damage look (cracks) that `buildings_wreck` pictures ([destruction.md](destruction.md)).

`buildings` and `orders` need `game/Content/Rim3D/Generated/Buildings/M_BuildingGhost` (not in Git): make it once on each machine with
`UnrealEditor-Cmd.exe game\Rim3D.uproject -run=BuildingMaterials -unattended -nosplash -nullrhi`. Without it the game still runs and draws plans solid.

`load` also fails if the sim loaded no defs from `data/`. A test phase can have a `Verify` function
(runs when the phase ends, calls `Fail`) and an `OnFrame` function (runs every frame).

## Add a test

In `game/Source/Rim3D/SmokeTest.cpp` write a `Build<Name>Phases()` that adds phases (a name, a
setup function that spawns things and places the camera, a warm-up and a measuring time), add a
branch in `OnWorldBeginPlay`, and report problems with `Fail("...")`. Add a row above. The
harness handles screenshots, timings, the JSON, the timeout and the exit code.



## Reaction and slide checks (2026-12-14)

The hurt, fights, duel, motion, melee and handson runs also measure reacting bodies, including opponents.
The same no-pop limit applies through contact and the next 0.6 s. The foot check follows each forefoot in
world space while the ankle and ball stay low, with little vertical travel. It never rejects a sample for
moving fast sideways. A contact of 0.10?0.20 s that drifts over 7 cm at over 45 cm/s fails. The JSON records
reactionFrames, reactionPopShare, plantedSamples, plantedPeakCmPerSec and fastPlantDriftCm.
The wobble, fire_at_pawn and swing_follow phases require a measurable plant. Run melee from the beginning.
After swing_blow, swing_follow resumes that hit with no new input and checks the drawn attack for a rewind,
a freeze or an early end. Motion covers all four stagger and knockdown directions, plus the existing wake check.
