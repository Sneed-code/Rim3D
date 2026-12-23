# The colony's own starship (2026-12-23)

sneed asked for one ready-made ship as the late game's big goal: costly, needing a whole industry, with guns, to be flown by hand; going to
orbit and on to another star is the end. Built in the cloud by Claude on top of `mks6fz-empire`. Design and numbers: `docs/design/starship.md`.

- **Sim:** `Starship.h`, `StarshipFlight.cpp`: seven sections built at a dock, raids after each, 15 days of siege, flying, seven guns, orbit,
  landing anywhere there is room, the jump. Tests in `StarshipTests.cpp`.
- **Data:** `*/Starship.json` in Ships, ShipGuns, Things, Recipes, Research; `Rules/StarshipRules.json`; blueprint `StarshipDock`.
  RimWorld's six ship parts are out of the build menu (old saves keep theirs).
- **Art:** `tools/starship/`, all scripts. **Before the PC test unpack the kit from project files `epkn8q/kit/` into `Rim3D_Codex\Starship`**;
  art step `starship-art`.
- **Second detail pass (sneed):** bent glass on the bridge, 4K sheets on the big hull plates, small parts and marks everywhere, inside too.
- **Unreal:** smoke `starship` and Debug scene "Your starship", `UStarshipSubsystem`, pilot view and aim, "to orbit" key U, Ship window, alerts. **Never compiled or seen in Unreal**; `uecheck.py` is clean.
- **Inside:** ten rooms on three heights, a map of its own (`ShipDeck.h`, `StarshipDeckRules`, commands Board and Leave, `data/ships/starship_deck.json`).
  The furniture works (sleep, eat, cook, paste, medical beds, caskets, research), stores go in and out over the ramp, and the bridge windows show the
  map, clouds or the planet.
- **Shot at:** raiders shoot at it; guns, engines and masts come off, fall, and are mended at the crane (an engine also in the field).
- **Not done:** legs of the half-built ship in the dock aren't solid; fights inside.
- **Smokes:** `starship` (also breaks parts and checks the map it stands on (`starship_window_ground`), clouds and orbit behind the windows), `aboard` and `imperial` (shared deck and part code), `newgame` (the title stage was split up).
- **PC files:** kit `epkn8q/kit/starship_kit.tar.xz` (packed again 12-23 evening: new masts, torn metal, real lamps, rooms), then art step `starship-art` (two new materials).
- **Lamps** are modelled here already (`parts.headlamp`, `parts.tube_lamp`); the shared lamp kit of branch 23sno8 is not needed for it.
- **Merge note:** `ShipDraw.h` holds helpers moved out of `ImperialShipSubsystem.cpp`; `ImperialArtCommandlet` takes `-ship= -folder= -first= -wear=`.
