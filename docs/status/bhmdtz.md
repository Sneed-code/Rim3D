# Imperial ship (2026-12-22)

sneed asked for the ship in his picture, floating over Thalassa, with working guns and sounds, later to be fought through.
Built in the cloud by Claude; design in `docs/design/imperial-ship.md`, style for all imperial things in `docs/design/imperial-style.md`.

- **Sim:** `ShipBattery` (`ShipGuns.h`): 38 guns that turn, aim and fire by RimWorld's gun numbers; 51 parts that spark and break off. 8 tests.
- **Data:** new def kinds `ShipGuns` and `Ships`, sound cues `IS_*`.
- **Unreal, editor only:** `FireSim.h` gained `Scene::Jet` for engine fire. Existing scenes unchanged.
- **Art:** `tools/imperial/`, all scripts. Outside, hangar, corridor and bridge.
- **Models:** 63 GLB sets and sheets in project files `bhmdtz/kit/`, made by `tools/imperial/export_models.py`.
- **Not done:** solid shapes (measured on the PC), the actor that draws the ship and plays guns, sparks and falling parts,
  the jet texture and material. **Nothing compiled or seen in Unreal.**
- **Merge note:** the janissary branch v4wpke also has a `tools/imperial/` folder; no file has the same name.
