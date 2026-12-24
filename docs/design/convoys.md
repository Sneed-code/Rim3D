# Goods on the road

The loads the towns send each other ([economy.md](economy.md)) are only numbers, until somebody of the player's stands on a map they
pass through. Then they are there: a wagon master and guards, wagons, pack animals, trucks or a goods train, with the real goods. sneed
2026-12-24. RimWorld has nothing like it, so every number is ours. Code: `ColonySim/Convoys.h`, `Private/Convoys.cpp`; numbers and
sentences: `Rules/ConvoyRules.json`; Unreal: `ConvoySubsystem`; tests: `Tests/ConvoyTests.cpp`.

## What the player sees

- **World map:** small carts between towns within 20 tiles of the colony (grey: by train, gold: guarded by the colony). A tile's box says
  what is on it. Travel to a road tile ahead of one and it comes through.
- **At home:** loads whose road crosses the colony's tile come through. Those that pass next door turn in to trade, at most every 30 hours.
- **The panel** (click them from above, or F beside them on foot): goods, worth, who, where to; and
  - *Wave them down / Let them go on*: they stop for an hour. A train is held for up to 8.
  - *Trade*: like a caravan. What the colony buys doesn't reach the town that waits.
  - *Guard it*: 30 silver and 5% of its worth, 10% more if robbers were beaten off. Somebody must be within 45 m half the time, or no pay.
  - *Tell them to hand it over*: they do when they are outnumbered two to one in strength, else they fight.
  - *Attack*, and *Unload* each wagon once nobody defends it. The goods land on the ground beside it.
- **Robbers** of a hostile faction come for some of them (more for rich ones). Left alone with the goods they need four minutes, then they run
  off with three quarters. The convoy's people fight beside the colony against them. There are never more of them than an ordinary raid would
  bring at that moment (two at least), so an early colony isn't overrun by a gang that came for somebody else's goods.

## How it works

- Each `EconomyFreight` has an id and a place on its route (`Economy::route`, `placeOf`), along the roads or the railway. Each map's
  `ConvoySystem` looks once a minute for loads that are on its tile now. It **holds** the load, which stops it from arriving by the calendar, makes it
  a visit (`TradeSystem::startConvoy`), and **lets go** at the edge of the map with what is left. A map that is dropped lets go too.
- Away from the player nothing exists but the numbers, so it costs nothing.
- **A colony far from every road** (the fixed start tile is 11 tiles from the nearest way): a load whose way passes within `detourTiles` comes round
  to it when nobody has called for `detourEveryHours`. It is a call like any other, and it goes on from where it left its way.
- **Sides that are rock**: it comes in at the nearest open ground round the rim. Wheels keep to the road's own cells, whatever grows beside it.
- **Kind by the sender's tech** (`wayByTech`): pack animals for clans, wagons for the middle, trucks for the modern. No way wide enough for wheels: pack animals.
- **The column:** the leader walks or drives a path over the map; each animal follows its trail so many metres behind (`Led`, moved in `follow`
  after everybody else); a wagon rolls 3.6 m behind the animal that draws it. Wagons and big animals are in people's way like machines.
- **Trains:** a train on the timetable carries the first load that goes its way (`loadFor`). Its two middle cars are the goods cars. At a stop its crew
  gets down beside them. Something on the line, or robbers, stop it anywhere on the map (`TrainSystem::hold`, `stopShort`); after `standsHours` it goes back.
- **Consequences:** goods taken are gone (`Economy::rob`): the town that waited runs short, its price climbs with "robbed on the road" as the reason, and
  it is news. The owner loses 12 goodwill for a robbery, 15 for a hold-up, besides what killing its people costs; the town that waited 5.
- Every trade goes through `TradeSystem::quote` and `trade()`. Robbers ask `Sim::homeBusy` first, so they don't add to a raid.
- Saved in section `convoys` and in `economy`; the same seed and commands give the same game.
- **Developer options > Spawn an event > Goods wagons** (`road:goods`) calls one onto any map.

## Models

`tools/wagon/`: `make_textures.py` (sackcloth, canvas, leather from Poly Haven scans, muddy wood and iron over the boats' and the robotics
facility's sheets), `wagon.py` (all shapes but what animals wear), `look.py` (previews), `export_wagon.py`, `wire.py`.

- `TradeWagon` with four turning wheels; `Cargo_Sacks, _Crates, _Barrels, _Bales, _Timber, _Metal`, two to a wagon, chosen by what is
  aboard (`cargo` in the rules);
  `GoodsCar`, 24 m, the two open cars in every train, 32 places for loads.
- Origins and hubs are written at the top of `wagon.py` and `ConvoySubsystem.cpp`; change both.
- A truck is the technical as it is; its bed holds the gun, so it tows its goods on `TruckTrailer` with the same cargo pieces. The axle follows the
  hook round corners, the wheels stand on the ground, the eye stays on the hook; it can't bend past 50 degrees. Only a picture: the sim knows the truck.
- The hook is found on the truck's own model as it is drawn (`UAircraftSubsystem::GetTowHook`: the rearmost thing low down in its middle), and written
  to the log once ("a trailer hangs ..."). 2.60 m behind its middle is only for a model that can't be read.
- **What animals wear is fitted to each one's own body by one rule.** `tools/wagon/worn.py` has the shapes (`PackLoad`, `Harness`), all placed by
  measures of the body: where the legs begin, how long the trunk is, how far the skin or coat reaches at every angle. `fit_packs.py -- <Model> <WG_Textures>`
  measures the model, lays the pieces on it, gives soft parts the skin's own movement and stiff parts the back's, walks the animal through its clips
  (idle, walk, trot, gallop) and says how deep anything goes in; over 15 mm it prints `PACKS WARNING`.
- A new pack animal needs one thing: `"packs": ["PackLoad"]` in its line of `assets/animal_art.json`, and a line in the art step `convoy-packs`. In the
  game the piece is drawn on the animal's own pose, like a saddle (`ASimAnimalActor::SetGoods`). Muffalo and yak share the buffalo's model.

## Limits

Maps under 256 m have no world roads, so everything comes with pack animals there. At most two at once on a map. Boats carry no goods between towns yet. Camel, buffalo and elephant packs were tried in the cloud on
stand-in bodies only (their models are on the PC); the art step fits them to the real ones. A trailer goes when its truck leaves the convoy. A goods train is only met where the map has a stop, or
when something stops it. Guards don't mount up; everybody goes at the animals' pace.
