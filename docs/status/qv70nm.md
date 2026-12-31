# Twisters and cyclones (branch qv70nm, 2026-12-26)

On top of mks6fz-arcana (all spells, void rift, focus). sneed asked for it on 2026-12-26. How it works: [cyclone.md](../design/cyclone.md).

- Done: wind and breaking rules, people and animals slowed, thrown and hit by boards, two events with warning and shelter, developer sliders, the twister spell, 3D look, flying pieces,
  bending plants, loose things, sounds, smoke test `cyclone`.
- **Never compiled or seen in Unreal.** Look at first: the funnel's cost up close (`stat gpu`; `Cyclone.Steps` lowers it), whether a cyclone reads as a
  storm from inside, strength of the camera shake, whether the roar covers voices.
- Shared files changed: `Rooms`, `Thrown`, `Combat.h`, `Commands.h`, `Replay`, `Bridge`, `Save` (new section `cyclones`), `Sim`, `Disasters`, `Jobs`, `NeedJobs`, `JobSystem`,
  `Snapshot.h`, `DevEvents.cpp`, `Loose`, `Abilities`, `Spells`, `SpellsMore`, `SimSpells`, `WindSubsystem`, `LooseSubsystem`, `SpellSubsystem`, `SpellArtCommandlet`,
  `FoliageMaterialsCommandlet`, `ColonyHudDevEvents`, `KeyBindings`, `ActionBar` (15 slots now, the new one on /), `check_defs.py`.
- 2026-12-26: all 3,711 unit tests that run and the 49 other tests pass in the cloud, check_defs, uecheck, shader check. After the last small fix (a new storm beside one just cleared) the 155 tests it touches again.
- On the PC: art steps `cyclone-art` (new) and `foliage-materials` (changed). Smokes: `cyclone`, `spells`, `devevents`. No files to copy by hand.
- Stand-in: the icon `ability_twister` is drawn by a script; a painted one can come with the next sheet of icons.
