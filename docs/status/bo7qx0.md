# Attacking settlements and cities (branch claude/project-thread-bo7qx0)

Sim side of the colony attacking a settlement (docs/design/assault.md). No PR yet: waits for the coordinator's word that
the PC test line is clear.

- New `Assault.h` / `Assault.cpp`: the defenders' commander (three lines: wall, inner ring, keep; posts facing the
  attackers; fall back when a line is thinned or breached; rout and leave at the edge), reinforcements from the faction's
  other settlements within 8 world tiles, allied military aid (`AssaultCommand` "allies", 31 goodwill), outcome taken /
  repelled / withdrawn, taken settlements razed on the world map (`Sim::razedSettlements`).
- `AssaultCommand {map, action, faction}`: "attack" (a settlement at peace turns hostile), "allies".
- `FighterSystem::setAllies` / `sideOf` / `alliedWithPlayer`: allies fight on the player's side (fighter AI, stealth,
  the colony alarm, allied raid squads go for the player's enemies).
- Events `AssaultStarted`, `AssaultLineFell`, `AssaultArrived`, `AssaultEnded`; `OtherMapView` assault fields; save
  section `assault` 1; rules `data/defs/Rules/AssaultRules.json`; tests `Tests/AssaultTests.cpp`.
- Seams for the town AI (branch claude/project-thread-gonx4a): `Sim::addAssaultHoldPoint`, `Sim::addAssaultDefenders`.

- Unreal (not compiled yet, needs the PC; uecheck passes): assault strip on a settlement's map (Attack with a confirm,
  fight status, military aid buttons), aid button in the Factions window, razed settlements as crossed grey markers on
  the world map. `AssaultCommand` is colony-wide in `USimSubsystem::Submit`.

Not yet: banners/sounds for lines falling, a PC smoke test, city districts as extra lines, gates/doors/turrets,
occupying a taken settlement.
