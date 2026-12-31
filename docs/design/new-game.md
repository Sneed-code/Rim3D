# Title screen and new game

Since 2026-12-23 a new game starts on the fixed home tile (`docs/design/start-location.md`): the scenario page goes straight to the people. Under *Map size and
world* the player can tick a random world (then "Choose landing site" is back) and pick a 500, 750 or 1000 m map (1000 by default).

sneed (2026-11-21): a title screen with saves and scenarios, nicer than RimWorld's. One scenario for now, **Crash
landed**; character creation with the 3D person; humans only (other races shown, locked); one difficulty, "standard",
not shown; world generation with a landing site (tropical only for now). Later the same day: creation in **two parts**
(You, cosmetic only; then the two companions with a trait-point pool), you are an **amnesiac**, everyone lands
**naked** with cotton clothes in the cargo pack, no backstories, and our own UI style instead of the ChatGPT concepts.

Code: sim `Private/Scenario.cpp` (`editColonist`, `startingColonistSlots`), `Sim::applyPregameCommands`; Unreal
`ColonyHudNewGame.cpp` (pages), `ColonyHudScreens.cpp` (`StartNewColony`, `DrawMainMenu`), `WorldScreenSubsystem`
(new-game mode), `CreatorPeople.h` / `SmokeTestCreator.cpp` (`CreatorPeople::FLook`), `PawnSubsystem.cpp` and
`PawnActor.cpp` (`ApplyCreatorLook`). Tests: `Tests/NewGameTests.cpp`, smoke test `newgame`. Data: `Scenarios`
`CrashLanded`.

## The scenario

`CrashLanded` (`"menu": true`; only defs with `menu` are offered, by `menuOrder`): the protagonist, an amnesiac, and 2
human strangers aged 18 (`colonistAge`; baseline, no relations), all naked, with 50 survival meals, 200 silver, 50 steel,
30 components, one bolt-action rifle, and 3 cotton (`Cloth`) t-shirts and 3 trousers lying beside them (a
`startingThings` entry may name a `stuff`; the cargo pack itself comes later). `traitPoints` 10: no backstories, traits
from a point pool ([traits.md](traits.md) "Trait points"); you have none. Biome `TropicalRainforest`; `siteBiomes`
(rainforest and tropical swamp) are the world tiles it may land on. All of this is ours (sneed's list). The old
`Crashlanded`, `CrashlandedRainforest` and `PerfColony` stay for tests and smoke tests, with backstories.

**Landing in a clearing** (sneed 2026-11-25: "make sure that you land in a cleared area, not in the trees"; ours).
`landingClearRadiusM` 9 and `landingSearchM` 24 (`Sim::clearLandingSite`): the landing moves from the dry spot nearest
the map's middle to the dry spot within 24 m of it with the fewest trees and tall plants within 9 m (a tree counts three
times a bush; a little nearer the middle wins a tie). Then every tree and every plant that slows walking (tall grass,
bushes, brambles, cacti: `pathCost` above 0) within 9 m is removed, and a 3 m ring beyond it is thinned (from all at
its inner edge to none at its outer one, by its own random stream), so the clearing's edge is ragged. Short grass,
dandelions and moss stay. The people and the cargo are then put down round the new landing as before. Test:
`NewGameTests.cpp` "Crash Landed lands in a clearing".

## The steps

1. **Title** (`MainMenuPage` 0): shown at launch without `-SimScenario` (not in smoke tests; `-NoMenu` skips it) and
   from Menu > Main menu. Continue (the newest save), New colony, Load a game (newest first, with the save's date),
   Settings, Debug, Quit. "Back to the game" while one runs.
   **Its own scene** (sneed 2026-11-22: not the engine's sample level, not the gun range): a plain launch starts the
   `TitleBackdrop` scenario (a wild tropical rainforest tile, 256 m, no people or cargo, animals on, 7:00) off the sample
   level (`-SimOriginX` 300000), flagged `FSimStartOptions::bTitle` so it never counts as a game (no "Back to the game";
   New colony or a load replaces it; `-SimNoTitleScene` keeps the old empty start). What the title shows is the
   **starship stage** below; `Title.Stage 0` brings back the old camera circling the rainforest glade (the open spot
   with the fewest trees, trunks on its circle hidden, the sky held at a calm morning hour).
   **Layout**: no box. The name in big, widely spaced capitals with a jade bar and the setting line under it, then the
   menu as big plain words (the hovered one brightens, steps in and gets the jade bar; Continue or New colony in jade),
   fading and sliding in one by one; a deep shade on the left fading out by the middle, darker top and bottom edges; the
   land's name bottom right. The load page uses the Canopy panel too.
2. **Scenario** (1): the menu scenarios on the left; the picked one's description, people and kit on the right, the
   narrator, and a folded "World seed and map size". Difficulty is `StriveToSurvive`, never shown. **Choose landing
   site** or **Land somewhere random** (the world's own pick in the scenario's biome).
3. **Landing site**: the world screen in new-game mode (`SetNewGame(biomes)`): tiles outside `siteBiomes` are dimmed
   and say "Only tropical land can be settled for now"; the button reads **Land here**; **Pick a random site**; Back or
   Esc returns to step 2. Landing starts the sim (paused) and opens step 4.
4. **You** (page 3): the colony is made and waits at game second 0 (speed 0). Left, "Who you are": the amnesia, your
   name (first, nick, last; sent when the field is left) with **Random name**, and a note that there is nothing to
   choose about what you can do. Right, **Your looks** (below). You start as the creator's untouched default woman
   (`seed=-1`, the gun range's), so every hair and body update reaches you while you leave her be; **Default look**
   goes back to her. **Next: your companions**.
5. **Your companions** (page 4): the races on top (Human open; Impid, Orcoid, drow and cat-strain locked); left, a card
   per stranger (mugshot, name, age 18, traits) with **Reroll** and **Reroll both**, and the picked one's name (a click
   anywhere on a card picks that stranger; only the picked one stands on the spot, sneed 2026-11-25); right,
   **Traits and skills** (points left in large figures; the chosen traits as chips, click to take back; the shop of
   strengths with their cost and drawbacks with the points they give, greyed with the reason when they don't fit;
   **Random traits** spends all points, **Clear**; skills with bars to 20, skill-trait levels in jade past them, and
   passions) or **Looks**. **Land and start** lands them: the game runs at speed 1 in the overseer view.

**Looks** (both screens): woman or man, height, thin to heavy, soft to muscular, breasts, more masculine or feminine,
older (companions only a little), skin, hair style (the styles the body has) and colour, eyes, body hair below, Random
looks. Changes show at once on the body and go to the sim when a slider is let go. **Skin** is one slider from fair to
dark (sneed 2026-11-25), blending the old seven swatches, saved as the colour (`skinR/G/B`, what body and game draw)
and the slider's place (`skinTone`); the skin material shifts the 4K skin texture's own average to any colour, so every
point works. Beside it the **clothes on** tick (the cargo pack's cotton shirt and trousers on everyone, drawn through the
real clothes path, `USimPawnSubsystem::SetApparelPreview`, nothing in the sim).

Only the one being shaped stands on the spot: the other starting colonists are hidden while the screen is open
(`ASimPawnActor::SetBodyHidden`, shown again on leaving). Under the body on both screens the turntable: dragging with the
left button spins the body itself (`ASimPawnActor::SetPreviewSpin`), so soft tissue and hair swing; it eases to a stop,
up and down tilt; holding the right button orbits the camera round the still body (all the way round, tilt -50 to +15
degrees, the eye kept over the feet); the wheel and the - + buttons zoom. The stage is cosmetic too: the sky is held at mid-morning while the screen is open
(`USkySubsystem::SetHourOverride`; the sim's clock is untouched; the hour nearest 10:30, earlier, whose exposure stays
under 12.25 EV, because higher the engine prints a clipping warning), plants within 3.5 m of each person on show are not
drawn (`UTerrainSubsystem::SetPlantClearings`), a soft key light stands by the camera (24000 cd: at 60000 the lit side of dark skin washed out to
white, because skin lit that far over the exposure overflows the subsurface scattering; `NewGame.PreviewLamp*` cvars
tune it, and the newgame smoke test's `newgame_you_dark` shot checks it on the Melanesian preset), and for each
pawn the camera picks the direction nearest its front with no tree trunk or other person in the way, turning the body to
face it. The mannequin a MakeHuman body is retargeted from is hidden even without a MetaHuman (it showed through).

**Canopy**, the screens' own look (sneed: no reference UIs; he judges, may change it): dark green-black glass panels with
square corners and a short jade bar on top, bone text, jade for what is chosen and ember for costs, three text sizes
(titles 2.2x, headings 1.25x, body), one pad (24) and one gap (10). Title and scenario pages use it too.

## Editing before the start

`EditColonistCommand{slot, firstName, nickName, lastName, female, setCreator, creator}` changes a starting colonist in
place before the first step: empty names keep theirs; `female` 0 or 1 sets the gender and makes the seeded looks again
for it (seed from the game seed, slot and gender; lineage and creator look kept); `setCreator` stores the creator look
text. Names over 24 letters, a bad slot, or any step after the first fail. It goes through saves and replays.

`SetColonistTraitsCommand{slot, traits, randomize, roll}` gives a starting companion traits from the scenario's pool
("Def:degree;..." or random from the game seed, slot and roll); it fails for the protagonist, after the first step, or
for a set `traitSetFits` refuses. Skills keep their base and take the new traits' gains; work follows the traits.

`Sim::applyPregameCommands()` applies the queued commands without stepping while `time().steps` is 0, logged at step
0; a replay applies them in its first step before anything runs, so it comes out the same (tested). The people page
calls it every frame through `USimSubsystem::ApplyPregameCommands`, which also refreshes the snapshot.

## The 3D people (the live pipeline)

`PawnLooks::creator` (save section `looks` 4, snapshot `PawnLooksView::creator`, in `stateHash`) holds the creator's
look as text: `seed=123;female=1;height=1.02;hairStyle=3;skinR=0.9;...`. Only Unreal reads it. `CreatorPeople::FLook`
decodes it: the creator's random person for the seed (`CreatorRandomize`) with the named values on top. A pawn with a
creator look is drawn as that MakeHuman person: `LooksFor` (base, skin, hair) and `ASimPawnActor::ApplyCreatorLook`,
which runs the creator's own `CreatorApply` on the body once it is on (again when the text changes or the body is
remade). So the people page, the game and the creator share one path: hair, strand hair, clothes and body updates
show everywhere. Each starting colonist gets a look on the people page the first time it is seen (seeded by game,
slot and rerolls). Pawns without one (joiners, raiders) are still the MetaHumans until colony pawns move to MakeHuman.

"Clothes on" draws the cotton shirt and trousers as MakeHuman garments (#425). The scenario's `startHour` (Crash Landed:
7, ours) sets the calendar's first hour so the landing is by daylight; steps still start at 0.

**Chosen cosmetics (sneed 2026-11-25).** The Looks panel also has the old creator's genital size and how much darker
the nipples and genitals are, up to four tattoos or marks (design, body area, size, turn, strength, ink colour) and
the jewellery (each piece on or off, in its metal). They travel in the look text (`genital`, `pigment`, `jewel<j>` =
metal + 1, `mark<m>Design/Area/Size/Angle/Opacity/R/G/B`; `CreatorPeople.h`) and are drawn by `CreatorApply` in game too.
Only what the player picks: nobody is given marks or jewellery by chance.

**The screen's layout and camera (sneed 2026-11-25).** The side panels and the bottom bar sit flush on the screen's
edges and on each other (no gaps round the open middle), a little wider than before; the hint strip fills the middle
on the bar. Holding the right button orbits the camera all the way round and from nearly straight above to under the
feet (the ground is one-sided, so the body shows from below); the button and the mouse's move are read from the player
controller too, since the engine holds the cursor during a right-button drag and ImGui alone never heard the orbit.

## The starship stage (title backdrop)

sneed (2026-11-23): "on title screen I'd prefer it's from a space ship window in orbit with the current character in
some glitterworld wear looking at the viewer with a world at her back and the galaxy background. Rizz up her attire."

`ATitleStage` (`TitleStage.cpp`), all cosmetic, built by `UColonyHudSubsystem::UpdateTitleStage` 30 km over the title
map's corner, where nothing else is drawn. The TitleBackdrop sim still runs underneath (the menus work as before);
leaving the title (New colony's landing, a load, a debug scene, the people pages) destroys the stage in
`EndTitleCamera`, and the sky comes back.

- **Cabin**: run-time meshes (`UProceduralMeshComponent`) of `M_GunPBR` instances: a dark glossy floor, the window's
  sill, header and mullions in gunmetal, thin glowing cyan strips on the sill and mullions and a gold one under the
  header. Without `M_GunPBR` the plain vertex-colour material, no glow.
- **Her**: the player's character. Her creator look text (`PawnLooks::creator`) is remembered in
  `game/Saved/TitleArt/Character.txt` whenever a game is saved or loaded (the protagonist's) and when "You" is edited
  on the character screen; with nothing remembered yet, the newest save is read once; with no save, the creator's
  default woman with long hair. A stand-alone `ASimPawnActor` (no sim pawn) with the creator look and strand hair,
  standing idle (the animation's standing idle: breathing, weight shifts), facing the camera, framed from mid-thigh up
  on the right third so the menu has the left. Smoke tests never write the file.
- **Her clothes** (lumen-world wear): the lace-up `Blouse` in pearl satin over tight glossy black `JeansClassic`
  (first imported of `Blouse, Tank, UniformJacket, TeeTucked` and `JeansClassic, Trousers, JeansStraight`; the
  padded jacket looked bulky in the first PC picture):
  the garments' tint (custom primitive data), no wear, and a lower `Roughness` on their own material instances. The
  garment material has no emissive, so the glowing accents are the cabin's.
- **Through the window** (sneed 2026-11-25: "stars high res ... the world far more detailed"): a planet 2 km across
  seen 35 degrees wide, its limb just under the middle of the picture, turning slowly: an 8K surface (clouds with storm
  spirals and their shadows, mountain ranges with snowy crests, rivers, shelves and lagoons, ice caps) with mip levels
  and anisotropic filtering (it is seen edge-on at the limb), a relief map that catches the low sun along the
  terminator (the sphere's tangents run east, so the map's y is north), a roughness map so the sea glints and land and
  cloud stay matte, and city lights glowing orange on the night side (dimmed under cloud, faint by day). A rim of air
  in front of it (rings of `M_BuildingGhost`, only the arc the camera sees, finely cut): a haze thickening to the limb,
  a bright edge, blue on the sun's side, orange-red where the limb crosses the terminator, dim at night. Behind, the
  galaxy, a 9 km sphere seen from inside with the galaxy map as glow, on its own light channel so the sun leaves it
  black; in front of the sphere a flat picture of just the piece of sky the window shows (`sky_view.png`, square to
  the camera 7.6 km out, wider than the view), about one texel per screen pixel at 4K, so the stars are crisp round
  dots of many brightnesses and colours over the Milky Way's star clouds and dust lanes instead of the sphere's blurry
  blocks.
- **Light**: the stage's own sun from screen right and a little behind her (a rim on her, the planet half lit), a soft
  key up left of the camera, a cyan glow from the sill and a warm light over her hair. The exposure is held at 9 EV
  (no auto exposure); the sky's lights, atmosphere, fog, clouds, stars and exposure are put away
  (`USkySubsystem::SetStageMode`).
- **Camera**: 45 degrees wide, 1.38 m up, drifting a few centimetres and a fraction of a degree.
- **Maps**: `tools/title_art.py` (art step `title-art`, run through Blender's Python for numpy, a few minutes) paints
  into `game/Saved/TitleArt/` (seeded): `planet_color.r3tx` (8192 x 4096 BC1 with every mip, 21 MB),
  `planet_normal.r3tx` (4096 x 2048), `planet_rough.r3tx` (2048 x 1024), `planet_lights.r3tx` (4096 x 2048 BC1),
  `sky_view.png` (4096 x 2240) and `galaxy.png` (2048 x 1024). `.r3tx` is our own tiny file of ready mip levels (layout
  in the script), copied straight into textures (`TsLoadR3tx`), so the 8K planet loads in a blink and costs little
  video memory. Without the `.r3tx` files the older `planet_color.png` + `planet_clouds.png` are used; without any, the
  planet is plain blue and space plain dark.

### Crashlanded: the ship's lounge (sneed, 2026-11-29)

sneed: the game is now called **Crashlanded**; "the title should feature the actual interior of a ship with a slightly
smaller window over the world ... floating detailed distance wreckage of a broken ship ... the interior should be
creative, glitterworld with proper ship features, interface etc, fantastic detail, lighting"; the planet "ultra
realistic, detailed"; a relaxed idle instead of the nervous one; drag to turn her, the wheel to zoom; ship sounds
instead of the cicadas, an insect setting; no "early build", "high orbit", "a colony ... 6650" or grey notes; a title
better than plain text.

- **Name**: the painted logo `assets/ui/icons/title_logo.png` (`tools/title_logo.py`, Orbitron Black: brushed titanium
  capitals with a lit bevel, cracked through the A with the right half knocked down and the crack glowing like hot
  metal) drawn 40% of the screen wide over the menu's left edge, a jade bar under it. Nothing else on the screen but
  the menu words: no subtitle, no foot lines, no note beside Continue. The window title is Crashlanded
  (`DefaultGame.ini`).
- **The lounge**: the Codex model `TitleShipInterior` (`tools/codex_assets/TitleShipInterior.md`: a sealed glitterworld
  observation lounge, ribs and panels, consoles with layered screens, a pilot seat, cove lights, a 4.2 x 1.9 m viewport
  with a deep armoured reveal), imported like the other Codex buildings with `"keepOrigin"` so its brief's frame holds:
  the stage camera at its brief's camera spot (offset `TsLoungeOffset`), 55 degrees wide, her at its character spot.
  Its Empties `Lamp_<warm|cool|cyan>_<n>` (sockets in `assets/raw/codex/TitleShipInterior/TitleShipInterior_info.json`)
  become point lights; its emissive surfaces glow at `TsLoungeGlow`. Without the model the old built cabin stands.
- **Through the viewport**: the planet smaller and higher (22 degrees radius, centre 16.5 degrees down), its limb across
  the opening; three Codex wrecks of a broken ship (`TitleWreckHull`, `TitleWreckEngine`, `TitleWreckDebris`) at 85 to
  320 m, tumbling and drifting slowly (`TsWrecks`).
- **The planet**: `tools/title_planet.py` (art step `title-planet`, after `title-art`, system Python, downloads about
  520 MB once into `game/Saved/TitleArt/src/`) makes the same four planet maps from NASA's public-domain Blue Marble
  Next Generation (surface, with sea-floor shading), Blue Marble clouds (43200 x 21600, from the Internet Archive's copy
  of the old NASA links; NASA's own site moved to assets.science.nasa.gov), GEBCO heights (relief) and Black Marble 2016 (city lights), mirrored
  east to west so it is real ground but not Earth; the surface is 16384 x 8192 BC1 (twice the painted 8K's detail).
- **Her**: one relaxed standing idle on the whole body (Mixamo Longbow "unarmed idle 01", already imported: measured on
  the PC, feet still, head turning under 3 degrees, chest rising 0.4 cm) instead of the colonists' four (the axe idle
  breathes hard, its two "looking" idles turn the head up to 82 degrees). Dragging with the left button
  off the menu turns her; the wheel brings the camera in to 1.5 m in front of her (36 degrees) and back.
- **Sound**: on the title no jungle bed, birds or weather, but `Amb_ShipInterior` (a quiet starship hum) and
  `Mus_TitleSpace` (very soft space music, in the Music group). The sound settings have **Insect sounds**
  (`Sound.Insects`, saved): off, a biome's bed uses its `dayNoInsects` / `nightNoInsects` slot (`Amb_WindLeaves`).

## Smoke test `newgame`

Title (the starship stage: fails if she, her body, her clothes, the planet or the galaxy is missing, or the sky's
sun still shines there; `NEWGAME title stage` names where her look came from and her outfit), scenario page, "Land somewhere random" on seed 42 (You: three colonists, each with a creator look on its
MakeHuman body, you the default woman with no traits, game still at step 0, `NEWGAME person` lines), clothes on and
spinning (`NEWGAME clothes on`: shirt and trousers drawn as garments, nothing worn in the sim), the companions after random traits (`NEWGAME companion`: 18,
10 of 10 points), their Looks tab after a reroll of slot 2 (`NEWGAME reroll`) and the Short hair style on the first
stranger only (`NEWGAME hair style`: nobody else's look changes), and Start (the game runs, looks kept, nobody left
hidden). On every page only the one being shaped stands on the spot (`NEWGAME <page>: slot N shown/hidden`); the clothes
page also turns the camera 35 degrees round with the orbit. One 1080p screenshot each with the UI.

## Test scenes

**No longer on the title** (sneed 2026-12-29: "simplify the game", keep the core game and spawn things from the developer
options). What they were for is in any real game now: F10, Developer options, **Any weapon, with ammo**
([god-mode.md](god-mode.md)), **Spawn an event** > still targets and two sides that fight ([dev-events.md](dev-events.md)),
and **Travel anywhere** for the towns ([dev-travel.md](dev-travel.md)).

The scenes themselves stay (`DebugScenes.h`), started only from the command line, because the automatic checks are made of
them: `-SmokeTest=gunrange`, `battle`, `duel`, `melee` and so on, and `-DebugSceneHop`, which loads one inside the running game.

`DebugScenes::Launch` loads a scene inside the running game (sneed 2026-11-22: the window closing and reopening felt like a
separate program): the scene's arguments (exactly what its old `.bat` passed) go on the game's command line and the level
loads again, so every world system starts fresh and reads them as in a fresh copy. The console settings a scene changes
(graphics, the sky's hour, the overseer UI, the near clip plane, screen messages) are remembered when it starts and put
back when it ends. The command line carries `-DebugScene=<id>`: **F10**, or the scene ending, loads the title screen
again (the command line without any scene's arguments, `DebugScenes::StripSceneArgs`) instead of quitting.
The old launch files still work and run the same scenes in the same copy of the game.

## Landing flow changes (2026-11-25, sneed)

The scenario page no longer has "Land somewhere random": the way on is "Choose landing site". The landing map opens with a random valid site already picked (not landed; click elsewhere or press "Pick a random site"). **Enter** presses the main button on every new-colony page: "Choose landing site", "Land here" (when the picked tile is allowed), "Next: your companions" and "Land and start". It never works while a name field is being typed in, and one press only ever acts on one page. The world is made with the tropics two tiles wider on each side of the equator, and a colony cannot land on a tile next to a settlement (two tiles away is fine; the map says "Too close to <name>").

## Back from "Who you are", expressions, eyes (sneed, 2026-11-30)

- **Back from "Who you are"** goes to the landing map again (opaque, never the bare level behind it), showing the
  colony's own world with its tile picked (`UWorldScreenSubsystem::ReopenNewGame`). Landing on **the same tile keeps the
  colony and its people as edited** (no new start, so no wait and no reload of the people); another tile starts a new
  colony. Back from the map goes to the scenario page with the creator's glade still behind it.
- **No insects or weather on the new-colony pages**: the title sim's own flag (`USimSubsystem::IsTitleBackdrop`) now
  follows the sim that is running, not the options waiting for the next start (that mix-up played the colony's cicada
  bed over the map); while the colony made for the creator waits (`IsPregameColony`) only the title music plays.
  Smoke `newgame` fails if a sound bed plays on the people page.
- **Expressions** (Looks tab): a tick box and a drop-down of every facial expression we have (the 13 made ones and the 8
  captured actor emotions). The mouse wheel over the closed drop-down steps through them quickly and turns the loop on.
  While ticked the chosen face plays in full (eases in, holds with a blink; a captured one plays its next take), eases
  back to neutral, rests a second and repeats (`FPawnFacePreview`). Smoke phase `newgame_expressions`.
- **Any eye colour**: a rainbow swatch after the preset eye colours opens a colour wheel.
- **Shadow under the lower lip** (face slider, `chinShadow`, default 0): see `scanned-skin.md`.
- **New skin detail** (tick box under METAHUMAN MESH, also in Settings): the skin rules on or off for everybody, live (`skin-rules.md`).
- **Freckles, moles, veins, rosy skin, arm and leg hair** (face sliders `freckles`, `moles`, `veins`, `rosy`, `bodyHair`): random people come with
  some; see `skin-rules.md`.
- The CRASHLANDED title sits higher (7.5% from the top) and the menu below it.

## Not done yet

sneed's verdict on the Canopy look; the cargo pack as a thing to unpack; save pictures and day/wealth
on the load list; age; face and expression sliders; a 3D globe for the landing site.

## One format (2026-12-03)

sneed: "the ui is very basic, take a snapshot of it, give it to ChatGPT and find a consistent format that matches the
style we have in the game itself". We gave GPT 6.2 Sol (Codex) the creator screenshots and the in-game HUD screenshots
from the smoke tests. Its proposal: the creator takes the HUD's look.

- Colours (`NgStyle`, as RGBA from 0 to 1):
  - panel glass 0.035/0.055/0.047/0.94
  - edge and rules 0.106/0.212/0.173/0.92
  - header bars 0.055/0.082/0.071
  - control 0.055/0.082/0.071
  - hover 0.078/0.153/0.125
  - chosen 0.078/0.235/0.188
  - jade 0.369/0.831/0.659 (0.451/0.878/0.722 on hover)
  - bone text 0.91/0.89/0.84
  - labels 0.647/0.698/0.667
  - greyed 0.447/0.506/0.475
  - ember 0.976/0.573/0.373
  - text on jade 0.024/0.047/0.039
- Shapes:
  - Corners are 2 px.
  - Each panel has a 32 x 2 jade mark in its top left corner.
  - Buttons are at least 36 px high, with 12 px sides and a jade outline on hover.
  - The primary action is solid jade.
- Text:
  - Sentence case, no more capitals.
  - Title 1.6x, with a thin rule under it.
  - Headings 1.1x, in jade.
  - Labels 0.9x, in the label grey.
- Steps: Scenario, Landing site, You and Companions are a strip of tabs in the middle of the footer. The current step is chosen and has a jade lower edge.
- Item tiles (`ItemIconTile`):
  - The thing's picture on control glass, with a 1 px edge.
  - The count sits in a recessed badge in the top right corner.
  - A jade edge shows on hover.
  - The scenario's cargo pack shows 80 px tiles with names under them.
  - The character screen has a "Landing with" row of 46 px tiles.
