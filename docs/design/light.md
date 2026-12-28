# Light and darkness

Code: `ColonySim/Lights.h`, `Private/Lights.cpp`; the effects are in `Private/MovementSystem.cpp`
(walking) and `JobSystem::workFactor` (work). Defs: `LightRules` in `data/defs/Rules/Rules.json`,
`glower` on buildings (D11's `TorchLamp`, `StandingLamp`, `SunLamp`, `Campfire` in `BuildingsPowerClimate.json`). Tests:
`Tests/LightTests.cpp`. Picture: `simrun --size 128 --days 0 --light light.png --hour 22`. Task E3.
Builds on [rooms](rooms.md) (the roof).

## What it is

Every cell has a light level, 0 (pitch dark) to 1 (full light): the larger of the sun's light and
the lamps' light. `sim.lights().lightAt(cell)` is the one call others use.

- **Sun.** `skyGlow()` follows the hour of the day: 0 until 05:00, up to 1 at 07:00, 1 until 17:00,
  down to 0 at 19:00 (`LightRules.skyGlowByHour`, our shape), times the weather's `skyGlow` since E1 (a
  thunderstorm lets 45% through, fog 85%; [weather.md](weather.md)). It lights only cells with no roof, thin or thick (`underOpenSky`), so a built room and a mined
  tunnel are dark inside whatever the hour.
- **Lamps.** A building def with `glower: { radius, glow }` lights the cells round its
  position: `glow` at the source, falling in a straight line to 0 at `radius` metres. Something at
  least `blockingHeightDm` tall (1.5 m: walls and rock; sandbags are lower) between the lamp and the cell casts a shadow
  (a straight line of cells from the lamp; doors don't block). Blueprints and frames give no light.
  The brightest lamp wins in a cell; they don't add up.
- **Windows.** A window in a wall lets the sky's light into the roofed room behind it, and lamps shine through it
  ([windows.md](windows.md)): `windowShareAt(cell)` times the sky's glow now.
- **Rebuilt, not saved.** The lamp layer is worked out again when a building, a roof or the regions
  change (or after `markDirty()`), so it is neither in the save nor in the state hash. Loading a
  save and stepping once gives the same light. Cost: a rebuild is a few hundred cells per lamp.

## Darkness slows pawns

A pawn's speed follows the light in its cell (`LightRules`):

| Light | Work speed | Walking speed |
| --- | --- | --- |
| 0 | 70% | 85% |
| 0.3 | 80% | 95% |
| 0.6 and up | 100% | 100% |

Work speed multiplies mining, plant work, building and deconstructing and bill work (cooking);
eating, sleeping, hauling and fighting are not slowed. The numbers are ours (`unverified`, the
shape is RimWorld's: work is slower in the dark, the colonist panel will say "dark" under 30%).
**Without a `LightRules` def there is no night and no slowing**, which is what the unit tests with
their own small defs see. The sim starts at midnight, so a test with the real defs that counts work
steps puts a lamp beside the worker.

## For later tasks

- **C11 fuel (done):** a lamp whose building has a `Fuel` part with nothing in it is left out of
  the source scan, and `FuelSystem` calls `lights().markDirty()` when fuel runs out or comes back.
- **E5 power:** a lamp that is off should not shine. Add a power check next to the fuel one in
  `Lights::rebuild` and call `lights().markDirty()` when power changes.
- **E4 fire, U14:** `lights().sources()` lists the lamps (building, cell, radius, glow); fire can add
  its own. U14 draws a real light for each ([fire-draw.md](fire-draw.md)); a glower def may also say `lift` (metres
  above the ground the light sits) and its `visual.flame` (`lift`, `size`) puts flames on it.
- **D9 thoughts:** "dark" and "in the light" can read `lightAt(pawn cell)`.
- **E5 solar:** use `skyGlow()` for the sun's output.

## Dark sight (Unreal, sneed 2026-12-09)

"in pitch black rooms i want some light (lets have that as a setting i can toggle so im not blind)". `UDarkSightSubsystem`:
a shadowless cool-grey point light (90 cd, 11 m reach) 2.3 m over the pawn you play, faded in over 0.8 s while it stands
in a roofed cell whose `lightAt` is under 0.25 (full at 0). Settings > Graphics "Light in pitch-black rooms"
(`Look.DarkSight`, on by default). Cosmetic only: the sim's light (work speed, mood) is unchanged.

**Dark vision (the talent, sneed 2026-12-23)**: the same light, brighter and further, also outdoors at night and whatever that setting
says; the sim no longer slows her in the dark. Its key on the action bar (] at first) turns **night vision** on and off: a second post-process
volume over the sky's (3.2 stops brighter in the dark, 0.8 by day, nearly one colour, green, some grain), faded over a third of a
second. It goes off when the talent does and rests in the overseer view. The strengths are a first guess, never seen in Unreal.
## Glass, skylights and ceiling lamps of the premade buildings (sneed 2026-12-25)

"its pitch black inside with no lighting.. in the workshop". The premade halls had glass, skylights and roof lamps that were
only looks: the sim counted their rooms as dark and Unreal gave them no light.

- `building.daylight` (0 to 1) on a wall or a roof tile: the share of the sky's light its glass lets in (0.8 a window or
  skylight, 0.35 louvres). `Lights::daylight()` lists every pane with the open sky outside it, on any storey, with the way in
  and the storey whose floor it lights; on the ground floor it fills the same share as a window (`windowShareAt`), reaching
  2 m further for every storey it stands higher. Glass houses keep their own rule (`setSkyThrough`).
- `glower` on a floor style (`WS_F_RoofLamp`, `RF_R_S2_Lamp`): lamps built into a ceiling. Tiles side by side (up to 4 x 4) are
  one `LightSource` with no building (`building` is `kNoEntity`, `def` says which). They need no wire: the hall's own roof
  panels feed them. **Anything that reads `lights().sources()` must allow for a source without a building.**
- The star port and the glass houses have standing lamps as parts of their blueprints (they need power like any lamp).
- What the kits' generators add by name is in `tools/presets/light_door.py`.

## What lights the game, and why a room was black by day

The game uses **Lumen**, Unreal's global illumination: sun and sky light bounce off ground and walls into rooms, with ray
tracing on RTX cards. It runs at quality High and Epic (Low and Medium have none). Settings > Graphics "Bounced light, global
illumination" turns it off (`Gfx.BouncedLight`: `r.DynamicGlobalIlluminationMethod` and `r.ReflectionMethod`).

It was on, and rooms were still black, for three reasons, all changed:

1. **The eye.** Outdoors the camera may open up 0.75 stops only. The allowance for rooms counted only with the camera itself
   under the roof, and was 5 stops; now also when the pawn you play is under one, and in high halls, and it is 8 stops
   (never more than 5 under the night's). `USkySubsystem::GetIndoorMinEV`.
2. **The lamps.** 40 candelas is right at night and 7 stops too weak for an eye used to noon. A lamp under a roof now shines up to
   about 170 times brighter by day (`GetLampBoost`, 1 at night), and dark sight's glow follows the day a little.
3. **The daylight** through glass and doors, above. Unreal gives the nearest 24 openings a light (`UWindowLightSubsystem`): panes
   side by side share one, a skylight's faces down, a door standing open to the day gets one as wide as the door. Only those
   within 30 m cast shadows, 8 at most.

"Light in pitch-black rooms" (on by default) also softens the darkest corners under a roof: more sky light seeps in
(`SkyIndoorLeaking`) and shadows are less hard (`SkyIndoorShadows`). Off: true darkness where no light gets in.
None of this has been looked at in the game yet; the numbers to turn are named above.
