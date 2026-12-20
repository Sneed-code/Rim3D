# Landings from the sky

sneed 2026-12-10: "set up a system for similar landings in the future (jump pods etc) so we can re-use the assets." The
crash landing's pods are the first landing; jump pods, drop pods and cargo pods are more of the same kind.

## Data: `data/defs/Landings/*.json`

One def per kind of landing. The sim reads the top part, Unreal the rest.

| Field | Who | What |
| --- | --- | --- |
| `vehicle` | sim | the Things building that comes down (CrashPods: `DamagedPod`) |
| `debris` | Unreal | a Things def that streaks in ahead as burning meteors (the ship chunks); empty for none |
| `scatter.radiusM`, `gapCells`, `anyTurn` | sim | vehicles land at random within the radius of the landing spot (the first, the protagonist's, near the middle), at least `gapCells` open cells apart, each facing a random way |
| `film.*` | Unreal | the descent: high shot (`highSeconds`, `highTopKm`, `highEndKm`, `highSlant`, `highSpread`, `highSpeedMps`: the shot's real world speed, slow so the live plasma grid can stream; 0 plays the true plunge), the dip, low shot (`lowHeightM`, `fallSeconds`, `debrisHeightM`), touchdowns `staggerSeconds` [min, max] apart with yours `mineShare` through the order, then `watchSeconds` watching and a `blendSeconds` glide into the overseer view |
| `entry.*` | Unreal | the re-entry look: `rules` (true: drawn by the entry heating rules on each vehicle's own hull, docs/design/entry-fx.md, with `speedMps` [top, end] the true speed through the high shot, `debrisSpeedMps` and `debrisHullK` for the burning chunks; the rest below is then only the fallback without its art), `plasmaSystem` (a Niagara system path, the live plasma sheath on each heat shield), `plasmaResolution`, `plasmaBoxM`, `shieldGlow`, `smokeTrail` (a BlastFx trail kind), `sparks`, `haze` |
| `burn.*` | Unreal | braking jets: from `from` of the low fall, `jets` of them, their `trail` kind |
| `impact.*`, `sounds.*` | Unreal | touchdown dirt and dust sizes, shake, the sound cues |

A scenario picks one with `landing` (Crash Landed: `CrashPods`). The older `landingPod` (a Things def) still works with
the default scatter.

## Sim

- `colony::SkyLanding` (`Landings.h`) reads the def; `scatterLanding` places the footprints: random tries in the radius
  (each footprint and the ring round it open, walkable ground with nothing on it, not on cells already claimed), then the
  nearest place that fits. Its own random stream (the scenario's pod stream).
- Rotations follow how Unreal draws buildings (a quarter turn a step, (x, y) -> (-y, x)): `footprintPoint`,
  `footprintLocal` and `footprintCell` in `Grid.h` turn a point or cell in a building's own frame (as placed facing North,
  front +y) onto the map and back. A North pod's hatch faces +y, East -x, South -y, West +x.
- Walk-on buildings: a def's `walkOn.cells` (own cells, as placed facing North) stay open to walk though the building is
  `Impassable`; `walkOn.floor` [height, ramp top, ramp foot] is how high a pawn stands there (`walkLiftAt`; the snapshot's
  `podLift`, for any pawn). The pod: its inside and ramp (rows 1 to 3) open, the back row solid, the 0.13 m floor up to
  1.9 m from the back, down the ramp to the ground at 3.6 m.

## Unreal

`UCrashIntroSubsystem` films a landing from the `FLandingFilm` it reads off the def (`FLandingFilm::Read`). Stand-ins of
the vehicles and debris fall while the real ones are hidden (`UBuildingSubsystem::SetHiddenThings`); at each touchdown the
real one is shown in the same place (the stand-in is the same model turned the same way and goes 0.12 s later), so
nothing vanishes. The camera rides your vehicle, at its touchdown rises to watch the rest come down round it, and after the
last one glides into the overseer view (`SetViewTargetWithBlend`) as the clock starts.

- Entry: `entry.plasmaSystem` spawned on each heat shield (the NiagaraFluids moving-grid fire for now, user parameters
  `DrawBounds` off, `ResolutionMaxAxis`, `WorldSpaceSize` from the box; every user parameter is logged once), the shield's
  own glow (`M_ReentryPlasma` dome) and light, burning flakes shed off the rim (`SparkShower` streaks). Without the system
  the old shaded wake shells draw it. `Intro.Niagara 0` forces the shells, `Intro.PlasmaScale` sizes the live one.
- The ground under the low shot is made before it: `UHorizonSubsystem::SetFocus` builds the horizon's tiles round the low
  shot's camera (blocking, at the start), handed back to the camera when the low shot begins; textures stream for the
  low shot and the landing site (`IStreamingManager::AddViewLocation`). The map's edge line is hidden while a film plays.
- Smoke test `newgame`: `newgame_intro` (high shot), `newgame_intro_low`, `newgame_intro_down` (pictures; no edge line),
  `newgame_landed` (touchdowns at least 0.5 s apart, logged).

To add a landing: a Things def for the vehicle (model, `visual.moving` parts, `walkOn` if people walk in), a Landings def,
and a caller: a scenario's `landing`, or later an incident that spawns vehicles and asks the film to play over them.
