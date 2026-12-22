# The skyhull: a base that flies

RimWorld's gravship (Odyssey). A base built on **lift deck** round a **lift engine** flies to another world tile with its
rooms, people, items and stores. Sim: `Skyhull.h/.cpp` (one map's hulls), `SkyhullFlights.cpp` (the flights, run by the
colony's sim), `HullCargo.h` (moving the hull, written in `Save.cpp`). Numbers: `data/defs/Rules/SkyhullRules.json`, ours
listed there. Tests: `SkyhullTests.cpp`. Screen: `SkyhullSubsystem.cpp`.

## What flies

- The deck joined edge to edge to the engine, inside its field: 500 cells, +250 for each lift field extender (six at most).
  Other floors may lie on the deck. Deck outside the field stays behind and the panel says so.
- It needs a pilot console, at least one working thruster with five clear cells behind it, 50 chemfuel in tanks on the deck,
  a cooled engine, nobody hostile aboard and no building half off the deck. Each missing thing is a line in the panel.
- Range is the lower of thrust (10 or 16 tiles a thruster) and fuel (10 a tile). Coming near a hostile settlement needs a
  signal jammer.

## A flight

| Stage | Real time at 1x | What happens |
|---|---|---|
| Boarding | up to 90 s | Free colonists are called aboard, the pilot to the console. "Leave without the rest" skips the wait |
| Spooling | 8 s | The engine winds up. Still can be called off |
| Cruising | 10 s or more | Off every map. 20 sim steps a tile |
| Hovering | up to 60 s | Over the place; the player may move the landing spot and turn the hull in quarter turns. Lands by itself after that |
| Descending | 8 s | Then the hull is put down |
| Gone | | Left the world: the story's ending |

- Launch quality (pilot, crew) sets how long the engine cools afterwards (2 days down to half a day) and the chance of a rough
  landing: some damage, a broken thruster, or double cooling.
- Without a lift anchor on the map the land round the hull is torn up at both ends.
- With no room to land it keeps looking, and flies home if there is none.

## Moving it

`packHull` writes everything on the hull with the save format's own code and takes it off the map; `unpackHull` reads it
into the other map with new ids, shifted and turned (`HullPlacement`), every tie put right (owners, bills, beds, zones, wires, roofs, heat, crops, aircraft,
people inside caskets). So a new kind of thing that saves correctly also flies. The bytes are the hull while it is in the air,
and the save simply stores them: a game saved in any stage goes on the same.

**Turning.** The load stays as it was packed; the flight keeps `turns` (0 to 3, order "turn") and its deck cells turned, and
finds the nearest place it fits round the middle it had. A quarter turn is the one buildings are drawn with, (x, y) to (-y, x).
Most buildings then face one step on (`Rot4` + 1). Those whose facing means a side of the map go the other way round (- 1):
benches with a work spot, stairs and ladders, coolers and their outdoor units, slanted roofs (`hullTurnsByFront`), because in
those rules North is +y and East is +x. A new kind of facing rule has to be added there. Such a building's model may turn half
round when the hull is turned an odd number of quarters: that is how the game draws one placed that way by hand.

Two maps means two ids for a person: aboard, their `AwayPawn` placeholder in the colony's sim has tile
`kSkyhullAwayTile - flight id`.

**No stalls.** The biggest hull (2,000 cells, 1,057 things) takes about 20 ms to lift off and 7 ms to set down in the cloud.
The map it flies to is made on a thread of its own during the crossing, from the settings alone, so it comes out the same
whenever it is done. The longest step on the way is about 3 ms. A game that gets there first waits for it.

## The way off the world (for the story)

`Sim::openSkyhullWayOut()` opens it; until then the order is refused with "nobody knows a way off this world yet". Once open,
the panel shows **Leave this world** (tile `kSkyhullOffWorld`). The flight ends in stage `Gone` with a `SkyhullStageChanged`
event, everyone aboard is gone for good, and the colony left behind plays on. The story quest should call it, and hang its
closing scene on that event.

## On screen

- Click the console, engine, a tank or thruster: how the hull is doing, the pilot, **Choose where to fly**. The world map's side
  panel then has **Fly here**, and a line and marker follow the flight.
- A window at the top follows each flight, with the landing spot and **Turn left** / **Turn right** while it hovers.
- In the air the hull is a stand-in of the same models (`Sim::skyhullLook`), at the exact places of the real ones, so nothing
  jumps when they change over. It is worked out from the load only when it is drawn, so taking off costs nothing more.
- **Roofs:** flat ones as scanned boards, slanted ones as `UPitchedRoofSubsystem` builds them. On the ground they follow the
  view's roofs switch; from 3 m up they always show. Glass houses fly without their glass roofs.
- **People:** the bodies already on screen go along (`USimPawnSubsystem::KeepWhenGone`, `ASimPawnActor::Ride`), so lift-off makes
  none. After a load, or if another map was being looked at, new bodies are made one a frame from the load, read on another
  thread (`hullPeople`). They stand and idle; what they hold isn't drawn. Downed people, the dead and animals aren't drawn.
- Materials laid over the world (`M_Surface`) have a `Shift` so the pattern goes along with the hull instead of sliding over it. Jets, dust and flattened grass are the shuttles' (`UShuttleSubsystem::HoldJet`,
  `HoldDownwash`); smoke, touchdown and sounds come from the `SkyhullSettles` def in `Landings`, as for the crash pods.
- Smoke test `skyhull`: ground, climb (roofs and people on it), hover (turned a quarter), down.

## Not done

- Dirt, allowed areas and animal zones on the deck don't come along. Hunger and rest stand still aboard.
- The narrator sends nothing to other maps (true of every map but the colony's).
- No vacuum, no orbit. A settlement's map is still partly made in one go when the hull arrives, as for a caravan.
