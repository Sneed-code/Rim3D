# The great temple (main story, chapter six)

sneed, 2026-12-27: "interior of a huge ancient temple with detail like big column pantheon style ... proc gen it with a layout ... its like
a dungeon, for a quest thats done like an instance where you raid it", and "do a big one for a main quest, at the end theres a spacer room".

A place of its own on the world, like the Concord cruiser (`ShipDeck.h`): one walks into the old temple near home, uses the bronze door
and stands in a building that is far too big for it. Its layout is drawn from the world's seed, so every world has another one.

## The way through
1. **Porch and great hall** (36 x 54 m, two rows of columns), three to six chapels along it.
2. **The round hall**: 46 m across, a coffered dome with an open eye 9 m wide over a pool and a garden.
3. **Two wings** with three vestries each. In each wing a **bronze seal**; both together open the **great stone gate** (11 m high).
4. **The descent**, 7 m down, and the **tombs**: eleven to thirteen vaulted rooms joined differently each time, with traps. The third
   seal is here; it opens the **bronze gate**.
5. **The hall of the open eye**, 10 m down. The guardian is the old Onlooker. The white door opens when it is dead.
6. A passage whose stone skin has come off, then two metres of smooth white ribs and the **white room**: what the round hall was copied
   from. One shaft of light falls through a nearly shut eye in its dome, the niches glow low down, the rest is dark. Its walls are tall
   staves covered in signs. In the middle the **cradle**, both halves of a mould for one person. A latch opens the
   short way back to the great hall. It must stay older and stranger than the temple: no gold, no colour, no lamps, nothing broken by hand.

## How it ends (sneed 2027-01-01)
Her hand in the mould lights it up, and the ground opens in three places round her (rift `HiveBreach`, amber light): insectoids climb out. When
they are dead Tamsin says the mould's telemetry can be downloaded. Hand in again (`use.again` of the thing): the quest item `MouldTelemetry`. Then
the picture fades, and everybody is home, the hurt and the dead too ([fast-travel.md](fast-travel.md) "The way home"). The quest is done there.
**There is no loot in the temple**: `bare` on its places. Checkpoints: before the bronze door and before the mould ([saves.md](saves.md) "Checkpoints").

Which rooms there are, what is in them, where seals, traps and records lie, the shape of the tombs and which side things are on: by
the seed. `templeplan <seed> [--json | --count n]` draws a plan or proves n of them finishable (walks each one, opening only what its keys
allow); ctest runs 1500.

## Where it is
| What | Where |
|---|---|
| The plan | `TempleGen.cpp`: `templePlanText(seed)`, the same JSON a ship's plan is. `templePlanSound` proves it |
| The map | `ShipDeck.cpp` with the rules `TempleDeckRules` (`data/defs/Rules`), tile `templeDeckTile` |
| Guards, records | five `PlaceKinds` (TempleHall, -Wings, -Tombs, -Eye, -White), one Site each; the later ones stand behind a gate (`behind`) and nobody of them is there before it opens |
| Seals, gates, cradle, doors | `data/defs/Things/Sites.json`; `SiteUse`, `SiteGate` in `Sites.h`; event `SiteGateOpened` |
| Story | `Story_OpenEye` in `data/defs/Quests/Story.json` (nine steps), five `StoryLogs`, Tamsin's lines in `Personas.json` |
| Drawn by | `UGreatTempleSubsystem`: instanced pieces, 10 to 36 real lights by quality (0 to 5 with shadows), flames of the nearest 12 bowls through `UFireSubsystem`, gates on their way |
| Models | `tools/temple` (see below), `assets/temple_kit.json`, art steps `temple-kit-models` and `temple-kit-art` |
| Looking at it | Debug, travel: "Go into the great temple". Smoke test `temple` |

A gate's def says how it moves: `gate.seconds`, `gate.sound`, `gate.swing` (degrees, then it stays standing open; without it, it goes up
into the wall). Seen from above, roofs and vaults (`kind: over` in the plan) aren't drawn but keep the sun out.

## The models
92 pieces made by rule, no model bought or drawn by hand: `order.py` (the round hall, columns, beams, dome), `halls.py` (chapels, tombs,
stairs, passages), `relics.py` (coffins, jars, basin, gates, seals), `white.py`, `small.py`, `statues.py` (figures and ferns are Poly Haven
scans, CC0). They share 33 sheets of 4 x 4 m at 512 pixels a metre from ambientCG and Poly Haven scans (`sheets.py` tones them into one
family of stone). `make_kit.py` makes everything on the PC in Blender from `assets/raw/temple` (project files `fkwbfi/temple_raw.zip`).

- **Mirror.** Unreal's import turns Blender's -Y into +Y. The `GT_` pieces stand where the plan says in the map's metres, so `make_kit.py`
  sends them out mirrored; what is a thing of the game stands with its front to -Y like every building.
- **Pictures without Unreal:** `scene.py` draws any place of a plan with the real pieces; `look.py` draws pieces side by side, `--check`
  paints the back of every face red (the game doesn't draw backs).
- `Kit.mesh()` moves faces that lie in one another apart (`apart.py`), so `check_doubles.py` stays quiet. `check_edges.py` calls the gold
  frames on the gates stairs: they are rectangles, not paint.

## First look on the PC
Not yet compiled or seen in Unreal (cloud only). To judge there: how bright the bowls (`GreatTempleLumens`) and the white joints
(`emissiveStrength` in `temple_kit.json`, one number for all) are against the camera's exposure, whether the sun comes in by the eye, and
the frame rate in the round hall.
