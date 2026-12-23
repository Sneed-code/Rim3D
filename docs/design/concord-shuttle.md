# The Concord's shuttles

sneed, 2026-12-23: "we need an imperial shuttle etc for arrivals quests etc." One small craft in three versions, built from the same pieces
and flown by the game's one landing system (`landing.md`). There is no special case for the Concord: any faction can be given craft.

## The craft

15.5 m long, 8.3 m wide, armoured, four lift jets in the sponsons and two swinging engines, a ramp under the tail. It fits the cruiser's
hangar. Two more people fly it.

| Def | For | Inside and on the shoulders |
|---|---|---|
| `Shuttle_ConcordLander` | raids, allies, deserters | 16 folding seats; rocket boxes, twin gun under the nose |
| `Shuttle_ConcordEnvoy` | visitors | cabin with upholstered seats; gold trim |
| `Shuttle_ConcordCargo` | trade caravans, supply flights | lashed crates with a lane between; tanks |

All three are 9 x 16 cells. The `walkOn` cells are the ramp and the lane in the hold, so people really walk out of it. They can only be
walked while it stands: in the air they are shut, and whoever is still inside at lift-off is put out at the ramp.

## Giving a faction its own craft

- A Things def with `shuttle.lands: true`, `shuttle.door` (the cell in front of the ramp) and `shuttle.hold` (a cell inside), both from its
  lower left corner facing north. Without `hold` people appear round the door, as with the common shuttle.
- `landers` in the Factions def: a craft for `visit`, `trade` and `raid`, each with its own chance.
- To draw it: a line in `crafts` in `assets/shuttle.json`, which names the pieces' file in `data/ships/` and the fittings.

## Who comes in it

- **Raids and called allies** (`Raids.cpp`, `sendLanders`): full landers at spots `raidRadiusM` from what they go for, `raidMaxLanders` at most;
  the rest walk in from the edge. The squad counts who is still `aboard`, so it neither ends nor flees before it is down. Shoot a
  lander down and its people are lost with it; they count as losses. The landers leave after `raidStayS`.
- **Visitors and traders** (`Trade.cpp`): as `landing.md`, but out of the hold and back into it.
- **Quests** (`Quests.cpp`): `shuttle: {craft, faction}` in a quest def brings its people or goods; `raidByLander` sends the hunters the
  same way; `needsRelation` says how the faction must stand to the colony. Two quests use it: `ConcordDeserters`, `ConcordRelief`.
- **By hand**: the events window (L) has "Troops land", "An envoy visits" and "Traders land".

## How it is made and drawn

- Model: `tools/imperial/shuttle.py`, a script with the cruiser's kit (`islib.py`). `strew()` puts small fittings on empty plates by rule,
  `soot()` blackens what the jets reach. Preview: `shuttle_scene.py`.
- Paint: `CS_White`, `CS_Grey`, `CS_Dark` are 4096 px sheets, 4 m a repeat (about 1,000 px a metre). Gold, steel and the rest are the
  cruiser's 2048 px sheets at 2.3 m. The emblem is the shared orbit star (`imperial-style.md`).
- Glass: slot `IS_GlassClear`, real panes with thickness and a slight dome, one dust sheet laid once over each (UV 0 to 1).
- `python3 tools/imperial/export_shuttle.py <kit>/models` writes the pieces and `data/ships/concord_shuttle.json`.
- In the game: art step `concord-shuttle-art`, then `UShuttleSubsystem` poses ramp, engines, steering slats, legs and the nose gun from
  the same flight as every shuttle. The fire is the ships' simulated fire. Its roof hides with the other roofs.
- Smoke `landers`; Debug scene "Concord landers".

## Gun and wreck

- **Nose gun.** `shuttle.guns` in the shuttle's def names a `Ships` def (`ConcordLander`), and `LandingSystem::stepGuns` runs it with the
  ships' own rules (`ShipBattery`, `ShipGuns.h`): turning, warm-up, burst, cooldown and range are those of RimWorld's autocannon turret.
  It shoots only while it stands on the ground and brought fighters (`squad`), at enemies it can see; envoys and traders carry none.
  Its state is saved (section `landing` 3). The rocket boxes stay quiet: their blast would hit its own troops.
- **Wreck.** A def with `shuttle.wreck` leaves that building behind. Hit in the air it falls for `crashSteps` (phase Crashing), hit on
  the ground it goes up at once; both end in `shuttle.crashBlast`, a few fires, and `Wreck_ConcordShuttle` on the same cells (phase
  Wreck), which gives part of its steel, plasteel and components back when taken apart. If somebody built there meanwhile, nothing stays.
  Anyone still aboard is lost. The common shuttle names no wreck and is gone as before.
- **Looks.** `wreck()` in `tools/imperial/shuttle.py` says where every piece comes to lie; the export writes it to
  `data/ships/concord_shuttle.json` and `UShuttleSubsystem::BurnCraft` lays them out. The burnt paint is the scalar `Burnt` in the
  ships' surface material, so it needs no textures of its own. Preview: `shuttle_scene.py ... --wreck --view wreck`.
