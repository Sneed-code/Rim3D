# Imperial ship (2026-12-22)

sneed asked for the ship in his picture, floating over Thalassa, with working guns and sounds, later to be fought through.
Built in the cloud by Claude; design in `docs/design/imperial-ship.md`, style for all imperial things in `docs/design/imperial-style.md`.

- **Sim:** `ShipBattery` (`ShipGuns.h`): 38 guns that turn, aim and fire by RimWorld's gun numbers; 51 parts that spark and break off. 9 tests.
- **Data:** new def kinds `ShipGuns` and `Ships`, sound cues `IS_*`.
- **Unreal, editor only:** `FireSim.h` gained `Scene::Jet` for engine fire. Existing scenes unchanged.
- **Art:** `tools/imperial/`, all scripts. Outside, hangar, corridor, bridge, engine room, crew quarters, mess, armoury.
- **Models:** 69 GLB files and the sheets in project files `bhmdtz/kit/`. **Before the PC test unpack them into
  `Rim3D_Codex\ImperialShip`** (`models/`, `tex/`); art step `imperial-art`.
- **Unreal:** `ImperialArtCommandlet`, `UImperialShipSubsystem`, smoke `imperial`, Debug scene "Imperial ship".
- **Not done:** solid shapes (measured on the PC), placing it over Thalassa (needs dhl24z merged), the climb to orbit as a scene.
  **Nothing compiled or seen in Unreal.** Only Unreal can prove: the materials' brightness, lamp strength, frame rate, sounds in place.
- **Merge note:** the janissary branch v4wpke also has a `tools/imperial/` folder; no file has the same name.
