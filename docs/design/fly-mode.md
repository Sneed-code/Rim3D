# Fly mode

sneed, 2026-12-23: "add a flight mode that lets me just move in 3d no clip as extreme speeds to see stuff and explore." A
looking-round tool, ours; it needs no god mode.

## For the player

**F4** (Settings, Controls can change it), or F10, Developer options, Fly anywhere. Works from the walking and the overseer view.

- W A S D fly where you look, E (or Z) up, Q (or X) down. Nothing stops you: ground, walls, rock and roofs are flown through.
- The mouse wheel sets the speed, half as fast again per notch: from 5 km/h to 36,000 km/h. Holding sprint is ten times that.
  The speed is kept for the next flight.
- Space or F2 pauses the world, Esc opens the menu, F4 again is back with your colonist exactly where you left it.
- Your colonist stands still meanwhile and can be hurt: a red line says so. "Can't be hurt" is on the same menu page. Going down
  or dying ends the flight.
- As far as 175 km out from the map (all the land the game knows) and 100 km up. Other towns are maps of their own: "Travel
  anywhere" while flying puts you there, and you fly on.

## In Unreal

Only a camera; the sim isn't told. `UFlyModeSubsystem` possesses an `AFlyModePawn` (a bare camera), so the colonist's own camera
pawn has no controller and reads no keys, while `UProtagonistSubsystem` goes on holding the colonist (`HasBodyInHand`).

- `UProtagonistSubsystem::IsDirectMode`, `UOverseerSubsystem::IsOverseerActive` and `IsOverseerCamera` are false while flying, so
  everything that goes by them rests: weapons, hands, panels, order tools, the floor cutaway. `Rim3DKeys::SetFlying` blocks every
  action but FlyMode; the flight reads the keys itself. **New code with raw keys should ask one of these.**
- If anything else takes the view (a load, going down), the flight ends by itself.

## The land at speed

The map is always drawn whole. Past it `UHorizonSubsystem` makes tiles round the camera; at 10 km/s about 320 new ones every fifth
of a second, more than can be made. So while flying over 100 m/s the land is drawn as from higher up (`SpeedLift`: the way
flown in 0.2 s, at most 10 km), which needs about 110, and sharpens as you slow. Plants past the map go coarser and then away above
about 7.6 km/s. Tiles and plants left behind are dropped while new ones are still being made. Nothing changes for other cameras.

Smoke test `flymode`. Console: `Fly.Toggle`, `Fly.Speed`.
