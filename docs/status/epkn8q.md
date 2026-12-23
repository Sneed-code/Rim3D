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
  Its furniture is scenery so far.
- **Not done:** raiders shooting at it; its guns shot off; solid legs.
- **Merge note:** `ShipDraw.h` holds helpers moved out of `ImperialShipSubsystem.cpp`; `ImperialArtCommandlet` takes `-ship= -folder= -first= -wear=`.
