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
- **Aboard:** the rooms are joined into one deck to walk and fight through, a map of its own on the water tile by the city (`ShipDeck.h`,
  `UImperialDeckSubsystem`, `data/ships/imperial_deck.json`, smoke `aboard`, developer travel "Go aboard the Concord cruiser"). Built on the
  packed branch mks6fz-empire, because it needs the places, the city and developer travel. New GLBs are in the kit: unpack it again.
- **Not done:** solid shapes (measured on the PC), placing it over Thalassa (needs dhl24z merged), the climb to orbit as a scene.
  **Nothing compiled or seen in Unreal.** Only Unreal can prove: the materials' brightness, lamp strength, frame rate, sounds in place.
- **Merge note:** the janissary branch v4wpke also has a `tools/imperial/` folder; no file has the same name.
- **New emblem (2026-12-23, sneed: "ornate, detailed, ancient, consistent everywhere"):** one rule-made emblem (`tools/imperial/emblem.py`) replaces the plain
  star on the ship, its rooms and banners, janissary chests, shoulders, belts, helmets and cloth, weapons, the tower shield and the Warden; the sun
  marks on shoulders and belts became the same emblem. The three faction icons no longer show crowns or purple. Models in project files `v4wpke/`
  (same names, fresh checksums), ship kit packed again, ready pieces for other places in `bhmdtz/emblem/`. Not seen in Unreal: the Nanite pieces grew by
  up to 115,000 triangles a room, the far ship did not.
- `ShipPart` in ShipGuns.h is now `ShipHullPart` (it clashed with the enum in Ship.h in Unreal's joined files; same name as on mks6fz-empire).
- **Real material on every small part, clean cloth (2026-12-23, sneed: "these lugs are clearly just simple grey", cloth "can and should be clean ... with great
  detail"):** close-up sheets over every ship and suit material, new bolts, sewn banners, clean crimson on the suits; rules in `imperial-style.md`, "Close up".
  Kit packed again (rooms and `tex/`), `v4wpke/` has a new folder `micro/`, new sums: **copy both packs to the PC again.** Weapons and the Warden get the same
  through `M_GunPBR` (branch g39irc). Not compiled or seen in Unreal; the suit material now reads 10 pictures instead of 7.
- **Sashes (2026-12-23):** waist and shoulder sashes of guard, gunner and breaker had blocks and teeth; now even dye and soft shading (`smooth_sash.py`). Three torsos and
  their skinned suits changed in `v4wpke/`, sums rewritten.
